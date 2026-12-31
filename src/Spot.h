#pragma once

#include <cstdint>
#include <functional>
#include <optional>

// Where a leak lands, and whether a pool of oil may lie there. No game headers:
// test/main.cpp runs it. Everything is in game units, z up.

namespace LeakyBarrels
{
	struct Point
	{
		float x{ 0.0f };
		float y{ 0.0f };
		float z{ 0.0f };
	};

	struct Found
	{
		Point point;
		float up{ 0.0f };     // the z of the surface's normal: 1 a level floor, 0 a wall
		bool  fixed{ true };  // false for clutter and bodies, which a pool does not lie on
		std::uint8_t layer{ 0 };  // the game's collision layer of what was hit, as Layers.h names them
	};

	// What is in the way from one point to another. The second argument: only fixed things.
	using Cast = std::function<std::optional<Found>(const Point&, const Point&, bool)>;

	inline constexpr float kPoolRadius = 90.0f;  // of the game's oil pool, Traps\OilTrapPuddle01

	// The floor under the place where a stream comes down. Speed in game units a second.
	std::optional<Point> Landing(const Point& a_mouth, const Point& a_direction, float a_speed, const Cast& a_cast);

	// True if the floor is level all around: nowhere more than a_uneven higher or lower, no
	// edge, no slope. Behind a wall it does not matter, but most of the pool has to show.
	bool IsLevel(const Point& a_centre, float a_uneven, const Cast& a_cast);
}
