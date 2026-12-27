#pragma once

namespace LeakyBarrels
{
	struct Barrel
	{
		std::string model;   // lower case, backslashes, without "meshes\"
		std::string liquid;  // a PourFX liquid
		float       volume{ 6000.0f };  // ml in a full one
		float       bottom{ 0.0f };     // part of the mesh's height the liquid starts at; legs are below
		float       tap{ 0.35f };       // part of the height from there up; liquid below it cannot be bottled
		float       flow{ 250.0f };     // ml a second from a hole at the bottom of a full one
	};

	struct Settings
	{
		bool                enabled{ true };
		bool                debugLog{ false };
		std::vector<Barrel> barrels;

		[[nodiscard]] const Barrel* Find(std::string_view a_model) const;

		static void                            Load();
		static std::shared_ptr<const Settings> Get();
	};

	// The spelling Barrel::model is kept in.
	std::string ModelKey(std::string_view a_path);
}
