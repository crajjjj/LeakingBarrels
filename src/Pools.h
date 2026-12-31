#pragma once

#include "Spot.h"

// The oil pools of the game's own traps, laid under leaking oil barrels. The game's script on
// them does the burning; this places them and takes them away again.

namespace LeakyBarrels::Pools
{
	// Lays one on the floor. a_on, what the floor is, is for the log. False if the game has none to give.
	bool Lay(const RE::TESObjectREFR& a_barrel, RE::TESObjectCELL& a_cell, const Point& a_point, std::string_view a_on);

	// True while a pool of that barrel lies there.
	bool Has(RE::FormID a_barrel);

	// Removes what burnt out, was left behind or lay there long enough. The seconds since the
	// last call; false once there is nothing left to look after.
	bool Tick(float a_delta);

	// Pools outlive a save and a load, so the plugin's part of the save lists them: none is
	// left behind for good.
	void Register(const SKSE::SerializationInterface& a_saves);
}
