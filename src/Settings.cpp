#include "Settings.h"

#include <toml++/toml.hpp>

namespace LeakyBarrels
{
	namespace
	{
		std::mutex                      g_lock;
		std::shared_ptr<const Settings> g_settings = std::make_shared<Settings>();

		float Number(const toml::table& a_table, const char* a_key, float a_default, float a_least, float a_most)
		{
			const float value = a_table[a_key].value_or(a_default);
			return std::isfinite(value) ? std::clamp(value, a_least, a_most) : a_default;
		}

		// One text or a list of them, in lower case.
		std::vector<std::string> Texts(const toml::table& a_table, const char* a_key)
		{
			std::vector<std::string> texts;
			const auto               add = [&](const toml::node& a_node) {
				if (const auto text = a_node.value<std::string_view>(); text && !text->empty()) {
					texts.push_back(Lower(*text));
				}
			};
			if (const auto* node = a_table.get(a_key)) {
				if (const auto* list = node->as_array()) {
					std::ranges::for_each(*list, add);
				} else {
					add(*node);
				}
			}
			return texts;
		}
	}

	std::string ModelKey(std::string_view a_path)
	{
		std::string key(a_path);
		std::ranges::transform(key, key.begin(), [](unsigned char a_c) { return a_c == '/' ? '\\' : static_cast<char>(std::tolower(a_c)); });
		if (key.starts_with("meshes\\")) {
			key.erase(0, 7);
		}
		return key;
	}

	Settings::Found Settings::Find(std::string_view a_model, std::string_view a_name) const
	{
		if (const auto listed = std::ranges::find(barrels, ModelKey(a_model), &Barrel::model); listed != barrels.end()) {
			Found       found{ *listed, "a barrel" };
			const auto* kind = listed->byName && detection.enabled ? ByName(detection, a_name) : nullptr;
			if (kind && kind->liquid != listed->liquid) {
				found.barrel->liquid = kind->liquid;
				found.barrel->burns = kind->burns;
				found.why = std::format("a barrel, of {} by its name \"{}\"", kind->liquid, a_name);
			}
			return found;
		}
		auto verdict = Detect(detection, a_model, a_name);
		if (verdict.liquid.empty()) {
			return { std::nullopt, std::move(verdict.why) };
		}
		return { Barrel{ .liquid = std::move(verdict.liquid), .volume = 0.0f, .flow = 0.0f, .burns = verdict.burns }, std::move(verdict.why) };
	}

	float Settings::PoolLiftOn(std::uint8_t a_layer) const
	{
		return a_layer < poolLifts.size() ? poolLifts[a_layer].value_or(poolLift) : poolLift;
	}

	void Settings::Load(const char* a_file)
	{
		auto settings = std::make_shared<Settings>();
		try {
			const auto file = toml::parse_file(a_file);
			settings->enabled = file["general"]["enabled"].value_or(true);
			settings->debugLog = file["general"]["debug_log"].value_or(false);
			settings->maxStreams = static_cast<int>(std::clamp<std::int64_t>(file["general"]["max_streams"].value_or<std::int64_t>(settings->maxStreams), 1, 32));
			if (const auto* pool = file["pool"].as_table()) {
				settings->pools = (*pool)["enabled"].value_or(true);
				settings->poolAfter = Number(*pool, "after", settings->poolAfter, 0.0f, 1000000.0f);
				settings->poolLife = Number(*pool, "life", settings->poolLife, 10.0f, 86400.0f);
				settings->poolUneven = Number(*pool, "uneven", settings->poolUneven, 0.5f, 18.0f);
				settings->poolLift = Number(*pool, "lift", settings->poolLift, 0.0f, 10.0f);
				if (const auto* lifts = (*pool)["lifts"].as_table()) {
					for (const auto& [key, node] : *lifts) {
						const auto layer = LayerCalled(key.str());
						if (!layer) {
							logger::warn("{}: [pool.lifts] names no surface \"{}\" on line {}; ignored", a_file, key.str(), node.source().begin.line);
							continue;
						}
						const float lift = node.value_or(settings->poolLift);
						settings->poolLifts[*layer] = std::isfinite(lift) ? std::clamp(lift, 0.0f, 10.0f) : settings->poolLift;
					}
				}
			}
			if (const auto* detect = file["detect"].as_table()) {
				auto& detection = settings->detection;
				detection.enabled = (*detect)["enabled"].value_or(true);
				detection.plain = (*detect)["plain"].value_or(""s);
				detection.barrels = Texts(*detect, "barrels");
				detection.called = Texts(*detect, "called");
				detection.skip = Texts(*detect, "skip");
			}
			if (const auto* kinds = file["kind"].as_array()) {
				for (const auto& node : *kinds) {
					const auto* table = node.as_table();
					if (!table) {
						continue;
					}
					Kind kind{ Texts(*table, "mesh"), Texts(*table, "name"), (*table)["liquid"].value_or(""s), (*table)["burns"].value_or(false) };
					if (kind.liquid.empty() || (kind.meshes.empty() && kind.names.empty())) {
						logger::warn("{}: the [[kind]] on line {} needs a liquid and a mesh or a name; skipped", a_file, table->source().begin.line);
						continue;
					}
					settings->detection.kinds.push_back(std::move(kind));
				}
			}
			if (const auto* barrels = file["barrel"].as_array()) {
				for (const auto& node : *barrels) {
					const auto* table = node.as_table();
					if (!table) {
						continue;
					}
					Barrel barrel;
					barrel.model = ModelKey((*table)["model"].value_or(""sv));
					barrel.liquid = (*table)["liquid"].value_or("ale"s);
					barrel.volume = Number(*table, "volume", barrel.volume, 10.0f, 1000000.0f);
					barrel.bottom = Number(*table, "bottom", barrel.bottom, 0.0f, 0.9f);
					barrel.tap = Number(*table, "tap", barrel.tap, 0.0f, 1.0f);
					barrel.flow = Number(*table, "flow", barrel.flow, 1.0f, 2000.0f);
					barrel.burns = (*table)["burns"].value_or(false);
					barrel.byName = (*table)["by_name"].value_or(false);
					if (barrel.model.empty()) {
						logger::warn("{}: the [[barrel]] on line {} has no model; skipped", a_file, table->source().begin.line);
						continue;
					}
					settings->barrels.push_back(std::move(barrel));
				}
			}
		} catch (const toml::parse_error& error) {
			logger::error("{}, line {}: {}. The settings before it stay", a_file, error.source().begin.line, error.description());
			return;
		}
		logger::info("settings: {}, {} streams at once, {} barrels listed; others by {} kinds of mesh and name: {}", settings->enabled ? "on" : "off",
			settings->maxStreams, settings->barrels.size(), settings->detection.kinds.size(), settings->detection.enabled ? "on" : "off");
		const std::scoped_lock lock(g_lock);
		g_settings = std::move(settings);
	}

	std::shared_ptr<const Settings> Settings::Get()
	{
		const std::scoped_lock lock(g_lock);
		return g_settings;
	}
}
