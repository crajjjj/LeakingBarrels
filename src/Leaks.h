#pragma once

namespace LeakyBarrels::Leaks
{
	// Looks PourFX up. Call it once every plugin is loaded.
	bool Connect();

	struct Hit
	{
		RE::ObjectRefHandle target;
		RE::NiPoint3        point;    // world, game units
		RE::NiPoint3        against;  // the surface normal, or the arrow's velocity reversed
	};

	// Every barrel is full again.
	void Reset();

	// Opens a leak if the target is a barrel with liquid above the hit. Not from inside the
	// physics update.
	void Open(const Hit& a_hit);

	// Lays an oil pool under every oil barrel that has leaked enough. False once none is
	// left to wait for.
	bool Tick();

	// True for a barrel that has leaked until the liquid stood below its tap.
	bool IsBelowTap(const RE::TESObjectREFR& a_target);
}
