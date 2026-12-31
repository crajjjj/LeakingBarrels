#pragma once

#include "Kinds.h"
#include "Layers.h"

namespace LeakyBarrels
{
	struct Barrel
	{
		std::string model;   // lower case, backslashes, without "meshes\"
		std::string liquid;  // a PourFX liquid
		float       volume{ 6000.0f };  // ml in a full one; 0: goes by its size, and the flow as well
		float       bottom{ 0.0f };     // part of the mesh's height the liquid starts at; legs are below
		float       tap{ 0.35f };       // part of the height from there up; liquid below it cannot be bottled
		float       flow{ 250.0f };     // ml a second from a hole at the bottom of a full one
		bool        burns{ false };     // leaves a pool of oil
		bool        byName{ false };    // a name that speaks of another liquid counts more
	};

	struct Settings
	{
		bool                enabled{ true };
		bool                debugLog{ false };
		int                 maxStreams{ 8 };  // holes running at once in all barrels, at most PourFX's max_pours
		bool                pools{ true };
		float               poolAfter{ 1000.0f };  // ml that ran out before there is one
		float               poolLife{ 300.0f };    // seconds it lies there unless it burns
		float               poolUneven{ 5.0f };    // game units the floor may rise or fall under it
		float               poolLift{ 0.0f };      // game units it lies above the floor
		std::vector<Barrel> barrels;
		Detection           detection;

		std::array<std::optional<float>, kLayers.size()> poolLifts;  // [pool.lifts], by the floor's collision layer

		struct Found
		{
			std::optional<Barrel> barrel;
			std::string           why;  // for the log
		};

		// The barrel as it is listed, or as its mesh and its name in the game tell.
		[[nodiscard]] Found Find(std::string_view a_model, std::string_view a_name) const;
		[[nodiscard]] float PoolLiftOn(std::uint8_t a_layer) const;  // its own lift, or poolLift

		static constexpr auto kFile = "Data/SKSE/Plugins/LeakyBarrels.toml";

		static void                            Load(const char* a_file = kFile);
		static std::shared_ptr<const Settings> Get();
	};

	// The spelling Barrel::model is kept in.
	std::string ModelKey(std::string_view a_path);
}
