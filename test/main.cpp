// Runs src/Level against a stand-in for PourFX that drains the way its Schedule does.

#include "Level.h"

#include <cmath>
#include <cstdio>
#include <map>

using namespace LeakyBarrels;

namespace
{
	constexpr float kVolume = 6000.0f;
	constexpr float kFlow = 250.0f;

	int g_failed = 0;

	void Check(bool a_true, const char* a_what)
	{
		std::printf("%s  %s\n", a_true ? "ok  " : "FAIL", a_what);
		g_failed += !a_true;
	}

	bool Near(float a_a, float a_b, float a_by) { return std::abs(a_a - a_b) <= a_by; }

	struct Pour
	{
		float flow, volume, left;
	};

	struct Barrel
	{
		Level                         level;
		std::map<std::int32_t, Pour>  pours;
		std::int32_t                  last{ 0 };
		float                         total{ 0.0f };  // everything that came out

		void Run(float a_seconds)
		{
			for (float t = 0.0f; t < a_seconds; t += 1.0f / 60.0f) {
				std::erase_if(pours, [&](auto& a_pour) {
					auto&       pour = a_pour.second;
					const float flow = pour.flow * std::sqrt(std::max(pour.left / pour.volume, 0.0f));
					pour.left -= flow / 60.0f;
					total += flow / 60.0f;
					return flow < 0.05f * pour.flow;
				});
			}
		}

		void Settle()
		{
			level.Settle(
				kVolume, [&](std::int32_t a_pour) { return pours.contains(a_pour); },
				[&](std::int32_t a_pour) { return pours.contains(a_pour) ? pours[a_pour].volume - pours[a_pour].left : 0.0f; });
		}

		bool Shoot(float a_height)
		{
			Settle();
			const float left = level.Left();
			Hole        hole;
			hole.height = a_height;
			if (!level.Open(hole)) {
				return false;
			}
			for (auto& open : level.Holes()) {
				pours.erase(open.pour);
				open.pour = ++last;
				pours[last] = { kFlow * std::sqrt(std::max(left - open.height, 0.0f)), kVolume * open.share, kVolume * open.share };
			}
			return true;
		}
	};
}

int main()
{
	{
		Barrel barrel;
		Check(!barrel.Shoot(0.97f), "a hole at the very top of a full barrel does not leak");
		Check(barrel.Shoot(0.5f), "a hole half way up leaks");
		barrel.Run(200.0f);
		Check(Near(barrel.total, 3000.0f, 30.0f), "and lets out half the barrel");
		Check(!barrel.Shoot(0.5f) && !barrel.Shoot(0.8f), "then neither the same height nor a higher one leaks");
		Check(Near(barrel.level.Left(), 0.5f, 0.01f), "the liquid stands at the hole");
		Check(barrel.Shoot(0.2f), "a lower one does");
		barrel.Run(200.0f);
		Check(Near(barrel.total, 4800.0f, 50.0f), "and lets out what was between the two");
		Check(barrel.Shoot(0.0f), "the bottom one empties it");
		barrel.Run(200.0f);
		Check(Near(barrel.total, 6000.0f, 60.0f), "a full barrel's worth in all");
		Check(!barrel.Shoot(0.0f) && !barrel.Shoot(0.01f) && !barrel.Shoot(0.5f), "an empty barrel leaks nowhere");
	}
	{
		Barrel one, two;
		one.Shoot(0.0f);
		two.Shoot(0.0f);
		two.Run(5.0f);
		one.Run(5.0f);
		const float before = two.total;
		Check(two.Shoot(0.3f) && two.pours.size() == 2, "a second hole while the first runs: both run");
		two.Settle();
		Check(Near(two.level.Left(), 1.0f - before / kVolume, 0.01f), "opening it loses nothing");
		one.Run(10.0f);
		two.Run(10.0f);
		Check(two.total > one.total * 1.1f, "two holes run out sooner than one");
		two.Run(200.0f);
		Check(Near(two.total, 6000.0f, 60.0f), "and share one barrel's worth");
		Check(!two.Shoot(0.0f), "after which it is empty");
	}
	{
		Barrel barrel;
		barrel.Shoot(0.1f);
		for (int i = 0; i < 10; ++i) {
			barrel.Run(1.0f);
			barrel.Shoot(0.15f + 0.05f * static_cast<float>(i % 7));
		}
		Check(barrel.total + 0.1f * kVolume <= kVolume * 1.01f, "eleven arrows never pour more than there is");
		barrel.Run(200.0f);
		Check(Near(barrel.total, 0.9f * kVolume, 60.0f), "they drain it to the lowest hole, no farther");
	}
	{
		Barrel barrel;
		barrel.Shoot(0.4f);
		barrel.Run(2.0f);
		barrel.pours.clear();
		barrel.Settle();
		Check(Near(barrel.level.Now(kVolume, [](auto) { return false; }, [](auto) { return 0.0f; }), 0.4f, 0.001f), "asked again, it says the same");
		Check(Near(barrel.level.Left(), 0.4f, 0.001f), "left alone, it ran down to the hole meanwhile");
	}
	{
		// seen in game 2026-12-27: arrows above the liquid of a leaking barrel
		Barrel barrel;
		barrel.Shoot(0.45f);
		barrel.Run(16.0f);
		for (int i = 0; i < 5; ++i) {
			Check(!barrel.Shoot(0.9f), "an arrow above the liquid of a leaking barrel does nothing");
			barrel.Run(0.5f);
		}
		barrel.Settle();
		Check(Near(barrel.level.Left(), 1.0f - barrel.total / kVolume, 0.01f), "and does not take the same liquid off twice");
	}
	std::printf(g_failed ? "%d failed\n" : "all passed\n", g_failed);
	return g_failed ? 1 : 0;
}
