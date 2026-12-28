#include "Kinds.h"

#include <algorithm>
#include <cmath>

namespace LeakyBarrels
{
	namespace
	{
		constexpr float kSmall = 40.0f * 50.0f * 44.0f;  // the box around MeadBarrel01
		constexpr float kSmallVolume = 6000.0f;
		constexpr float kSmallFlow = 250.0f;
		constexpr float kFlat = 0.25f;  // of the wider side

		// A letter or a digit, or part of one outside ASCII
		bool IsLetter(char a_c)
		{
			const auto c = static_cast<unsigned char>(a_c);
			return c >= 0x80 || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
		}
	}

	std::string Lower(std::string_view a_text)
	{
		std::string text(a_text);
		std::ranges::transform(text, text.begin(), [](char a_c) { return a_c >= 'A' && a_c <= 'Z' ? static_cast<char>(a_c + 32) : a_c; });
		return text;
	}

	std::string FileOf(std::string_view a_model)
	{
		if (const auto slash = a_model.find_last_of("\\/"); slash != std::string_view::npos) {
			a_model.remove_prefix(slash + 1);
		}
		auto file = Lower(a_model);
		if (file.ends_with(".nif")) {
			file.resize(file.size() - 4);
		}
		return file;
	}

	bool Fits(std::string_view a_text, std::string_view a_pattern)
	{
		std::size_t text = 0;
		std::size_t pattern = 0;
		std::size_t star = std::string_view::npos;
		std::size_t tried = 0;
		while (text < a_text.size()) {
			if (pattern < a_pattern.size() && a_pattern[pattern] == '*') {
				star = pattern++;
				tried = text;
			} else if (pattern < a_pattern.size() && a_pattern[pattern] == a_text[text]) {
				++pattern;
				++text;
			} else if (star != std::string_view::npos) {
				pattern = star + 1;
				text = ++tried;
			} else {
				return false;
			}
		}
		while (pattern < a_pattern.size() && a_pattern[pattern] == '*') {
			++pattern;
		}
		return pattern == a_pattern.size();
	}

	bool HasWord(std::string_view a_text, std::string_view a_word)
	{
		if (a_word.empty()) {
			return false;
		}
		for (auto at = a_text.find(a_word); at != std::string_view::npos; at = a_text.find(a_word, at + 1)) {
			const auto end = at + a_word.size();
			if ((at == 0 || !IsLetter(a_text[at - 1])) && (end == a_text.size() || !IsLetter(a_text[end]))) {
				return true;
			}
		}
		return false;
	}

	const Kind* ByName(const Detection& a_detection, std::string_view a_name)
	{
		const auto name = Lower(a_name);
		for (const auto& kind : a_detection.kinds) {
			if (std::ranges::any_of(kind.names, [&](const auto& a_word) { return HasWord(name, a_word); })) {
				return &kind;
			}
		}
		return nullptr;
	}

	Verdict Detect(const Detection& a_detection, std::string_view a_model, std::string_view a_name)
	{
		if (!a_detection.enabled) {
			return { .why = "not listed" };
		}
		const auto file = FileOf(a_model);
		const auto name = Lower(a_name);
		const auto fits = [&](const std::string& a_pattern) { return Fits(file, a_pattern); };
		const bool looks = std::ranges::any_of(a_detection.barrels, fits);
		if (!looks && !std::ranges::any_of(a_detection.called, [&](const auto& a_word) { return HasWord(name, a_word); })) {
			return { .why = "not a barrel" };
		}
		for (const auto& part : a_detection.skip) {
			if (!part.empty() && file.contains(part)) {
				return { .why = "skipped, its mesh is called \"" + part + "\"" };
			}
		}
		if (const auto* kind = ByName(a_detection, name)) {
			return { kind->liquid, kind->burns, "a barrel by its name \"" + std::string(a_name) + "\"" };
		}
		for (const auto& kind : a_detection.kinds) {
			if (const auto found = std::ranges::find_if(kind.meshes, fits); found != kind.meshes.end()) {
				return { kind.liquid, kind.burns, "a barrel by its mesh, " + *found };
			}
		}
		if (looks && !a_detection.plain.empty()) {
			return { a_detection.plain, false, "a plain barrel" };
		}
		return { .why = "a plain barrel, dry" };
	}

	bool IsVessel(float a_width, float a_depth, float a_height)
	{
		return a_height > kFlat * std::max(a_width, a_depth);
	}

	float VolumeOf(float a_width, float a_depth, float a_height)
	{
		const float size = std::max(a_width * a_depth * a_height, 0.0f) / kSmall;
		return std::clamp(kSmallVolume * std::pow(size, 0.34f), 500.0f, 60000.0f);
	}

	float FlowOf(float a_volume)
	{
		return kSmallFlow * std::pow(a_volume / kSmallVolume, 0.63f);
	}
}
