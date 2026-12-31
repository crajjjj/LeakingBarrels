#pragma once

#include <array>
#include <cctype>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

// The game's collision layers by number, as [pool.lifts] names them: CommonLib's names in
// lower case, words joined by _ (PourFX's [puddle.lifts] takes the same). No game headers:
// the settings, and with them test/main.cpp, read it.

namespace LeakyBarrels
{
	inline constexpr std::array<std::string_view, 54> kLayers{
		"unidentified", "static", "anim_static", "transparent", "clutter", "weapon", "projectile", "spell",
		"biped", "trees", "props", "water", "trigger", "terrain", "trap", "non_collidable", "cloud_trap",
		"ground", "portal", "debris_small", "debris_large", "acoustic_space", "actor_zone",
		"projectile_zone", "gas_trap", "shell_casting", "transparent_small", "invisible_wall",
		"transparent_small_anim", "ward", "char_controller", "stair_helper", "dead_bip", "biped_no_c_c",
		"avoid_box", "collision_box", "camera_sphere", "door_detection", "cone_projectile", "camera_pick",
		"item_pick", "line_of_sight", "path_pick", "custom_pick1", "custom_pick2", "spell_explosion",
		"dropping_pick", "unused1", "unused2", "unused3", "unused4", "unused5", "unused6", "unused7"
	};

	inline std::string_view LayerName(std::uint8_t a_layer) { return a_layer < kLayers.size() ? kLayers[a_layer] : std::string_view{}; }

	inline std::optional<std::uint8_t> LayerCalled(std::string_view a_name)  // any case
	{
		std::string name(a_name);
		for (auto& c : name) {
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		}
		for (std::size_t i = 0; i < kLayers.size(); ++i) {
			if (kLayers[i] == name) {
				return static_cast<std::uint8_t>(i);
			}
		}
		return std::nullopt;
	}
}
