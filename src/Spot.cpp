#include "Spot.h"

#include <cmath>
#include <numbers>

namespace LeakyBarrels
{
	namespace
	{
		constexpr float kGravity = 9.81f * 70.0f;  // 70 game units are a metre
		constexpr float kLongestFall = 2.0f;       // seconds
		constexpr float kDeepest = 1000.0f;        // below whatever broke the stream
		constexpr float kFloor = 0.95f;            // the least a floor's normal points up
		constexpr float kOver = 20.0f;             // probes start and end this far off the floor
		constexpr int   kSpokes = 12;
		constexpr int   kMostHidden = kSpokes / 2 - 1;  // more than half of it shows
	}

	std::optional<Point> Landing(const Point& a_mouth, const Point& a_direction, float a_speed, const Cast& a_cast)
	{
		Point from = a_mouth;
		float time = 0.0f;
		for (float chord = 0.05f; time < kLongestFall; chord *= 1.25f) {
			time += chord;
			const Point to{ a_mouth.x + a_direction.x * a_speed * time, a_mouth.y + a_direction.y * a_speed * time,
				a_mouth.z + a_direction.z * a_speed * time - 0.5f * kGravity * time * time };
			if (const auto hit = a_cast(from, to, false)) {
				if (hit->fixed && hit->up >= kFloor) {
					return hit->point;
				}
				// broken by a wall, a crate or somebody: it runs down from there
				const float back = std::hypot(to.x - from.x, to.y - from.y);
				const float step = back > 0.0f ? 2.0f / back : 0.0f;
				const Point start{ hit->point.x - (to.x - from.x) * step, hit->point.y - (to.y - from.y) * step, hit->point.z + 1.0f };
				const auto  floor = a_cast(start, { start.x, start.y, start.z - kDeepest }, true);
				return floor && floor->up >= kFloor ? std::optional(floor->point) : std::nullopt;
			}
			from = to;
		}
		return std::nullopt;
	}

	bool IsLevel(const Point& a_centre, float a_uneven, const Cast& a_cast)
	{
		int hidden = 0;
		for (const float radius : { 0.5f * kPoolRadius, 0.95f * kPoolRadius }) {
			hidden = 0;  // the outer ring sees every wall the inner one does
			for (int i = 0; i < kSpokes; ++i) {
				const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / kSpokes;
				const float x = a_centre.x + radius * std::cos(angle);
				const float y = a_centre.y + radius * std::sin(angle);
				if (a_cast({ a_centre.x, a_centre.y, a_centre.z + kOver }, { x, y, a_centre.z + kOver }, true)) {
					++hidden;
					continue;
				}
				const auto floor = a_cast({ x, y, a_centre.z + kOver }, { x, y, a_centre.z - kOver }, true);
				if (!floor || floor->up < kFloor || std::abs(floor->point.z - a_centre.z) > a_uneven) {
					return false;
				}
			}
		}
		return hidden <= kMostHidden;
	}
}
