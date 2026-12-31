#include "Level.h"

#include <algorithm>
#include <cmath>

namespace LeakyBarrels
{
	namespace
	{
		// The part of the barrel that came out of a hole since it got its share. Never less
		// than was counted: a pour may end between the two questions.
		float RanOut(const Hole& a_hole, float a_volume, const Level::IsPouring& a_isPouring, const Level::Poured& a_poured)
		{
			const float ran = a_isPouring(a_hole.pour) ? a_poured(a_hole.pour) / a_volume : a_hole.share;
			return std::max(std::min(ran, a_hole.share), a_hole.counted);
		}
	}

	float Level::Now(float a_volume, const IsPouring& a_isPouring, const Poured& a_poured) const
	{
		float level = _level;
		for (const auto& hole : _holes) {
			level -= RanOut(hole, a_volume, a_isPouring, a_poured) - hole.counted;
		}
		for (const auto& hole : _holes) {
			if (!a_isPouring(hole.pour)) {
				level = std::min(level, hole.height);
			}
		}
		return std::max(level, 0.0f);
	}

	void Level::Settle(float a_volume, const IsPouring& a_isPouring, const Poured& a_poured)
	{
		_level = Now(a_volume, a_isPouring, a_poured);
		for (auto& hole : _holes) {
			hole.counted = RanOut(hole, a_volume, a_isPouring, a_poured);
		}
		std::erase_if(_holes, [&](const Hole& a_hole) { return !a_isPouring(a_hole.pour); });
	}

	bool Level::Open(const Hole& a_hole, const Stop& a_stop)
	{
		if (_level - a_hole.height < kLeastHead) {
			return false;
		}
		if (_holes.size() >= kMostHoles) {
			const auto highest = std::ranges::max_element(_holes, {}, &Hole::height);
			a_stop(highest->pour);
			_holes.erase(highest);
		}
		_holes.push_back(a_hole);
		Divide();
		return true;
	}

	bool Level::CloseHighest(const Stop& a_stop, bool a_spareNewest)
	{
		const auto last = a_spareNewest && !_holes.empty() ? std::prev(_holes.end()) : _holes.end();
		const auto highest = std::max_element(_holes.begin(), last, [](const Hole& a, const Hole& b) { return a.height < b.height; });
		if (highest == last) {
			return false;
		}
		if (highest->pour) {
			a_stop(highest->pour);
		}
		_holes.erase(highest);
		Divide();
		return true;
	}

	std::size_t WhichCloses(const std::vector<std::size_t>& a_running, std::size_t a_hit)
	{
		std::size_t chosen = static_cast<std::size_t>(-1);
		for (std::size_t i = 0; i < a_running.size(); ++i) {
			const std::size_t closable = i == a_hit ? std::max<std::size_t>(a_running[i], 1) - 1 : a_running[i];
			if (closable == 0) {
				continue;
			}
			if (chosen == static_cast<std::size_t>(-1) || a_running[i] > a_running[chosen] || (a_running[i] == a_running[chosen] && i == a_hit)) {
				chosen = i;
			}
		}
		return chosen;
	}

	void Level::DropRefused()
	{
		std::erase_if(_holes, [](const Hole& a_hole) { return !a_hole.pour; });
	}

	// Lets the barrel run down in small steps. Every hole below the surface takes its part of
	// each, by Torricelli: the root of the height above it.
	void Level::Divide()
	{
		constexpr int kSteps = 256;
		float         lowest = _level;
		for (auto& hole : _holes) {
			hole.share = hole.counted = 0.0f;
			lowest = std::min(lowest, hole.height);
		}
		const float      step = (_level - lowest) / kSteps;
		const auto       pull = [](const Hole& a_hole, float a_level) { return std::sqrt(std::max(a_level - a_hole.height, 0.0f)); };
		for (int i = 0; i < kSteps; ++i) {
			const float level = _level - step * (static_cast<float>(i) + 0.5f);
			float       total = 0.0f;
			for (const auto& hole : _holes) {
				total += pull(hole, level);
			}
			for (auto& hole : _holes) {
				hole.share += total > 0.0f ? step * pull(hole, level) / total : 0.0f;
			}
		}
	}
}
