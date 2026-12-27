#include "Settings.h"

#include <toml++/toml.hpp>

namespace LeakyBarrels
{
	namespace
	{
		constexpr auto kFile = "Data/SKSE/Plugins/LeakyBarrels.toml";

		std::mutex                      g_lock;
		std::shared_ptr<const Settings> g_settings = std::make_shared<Settings>();

		float Number(const toml::table& a_table, const char* a_key, float a_default, float a_least, float a_most)
		{
			const float value = a_table[a_key].value_or(a_default);
			return std::isfinite(value) ? std::clamp(value, a_least, a_most) : a_default;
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

	const Barrel* Settings::Find(std::string_view a_model) const
	{
		const auto found = std::ranges::find(barrels, ModelKey(a_model), &Barrel::model);
		return found == barrels.end() ? nullptr : &*found;
	}

	void Settings::Load()
	{
		auto settings = std::make_shared<Settings>();
		try {
			const auto file = toml::parse_file(kFile);
			settings->enabled = file["general"]["enabled"].value_or(true);
			settings->debugLog = file["general"]["debug_log"].value_or(false);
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
					if (barrel.model.empty()) {
						logger::warn("{}: the [[barrel]] on line {} has no model; skipped", kFile, table->source().begin.line);
						continue;
					}
					settings->barrels.push_back(std::move(barrel));
				}
			}
		} catch (const toml::parse_error& error) {
			logger::error("{}, line {}: {}. The settings before it stay", kFile, error.source().begin.line, error.description());
			return;
		}
		logger::info("settings: {}, {} kinds of barrel", settings->enabled ? "on" : "off", settings->barrels.size());
		const std::scoped_lock lock(g_lock);
		g_settings = std::move(settings);
	}

	std::shared_ptr<const Settings> Settings::Get()
	{
		const std::scoped_lock lock(g_lock);
		return g_settings;
	}
}
