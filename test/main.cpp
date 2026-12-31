// Runs src/Level against a stand-in for PourFX that drains the way its Schedule does, and
// src/Spot against floors made up here. src/Kinds and src/Settings read the shipped settings.
// With a file of "mesh<tab>name<tab>width<tab>depth<tab>height" lines it says what each of them is taken for.

#include "Kinds.h"
#include "Level.h"
#include "Settings.h"
#include "Spot.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include <vector>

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

	struct Drained
	{
		Level                         level;
		std::map<std::int32_t, Pour>  pours;
		std::int32_t                  last{ 0 };
		float                         total{ 0.0f };  // everything that came out
		bool                          refuses{ false };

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
			Hole hole;
			hole.height = a_height;
			if (!level.Open(hole, [&](std::int32_t a_pour) { pours.erase(a_pour); })) {
				return false;
			}
			RunAgain();
			return true;
		}

		// As the plugin does for a barrel that gives up a hole to another one.
		bool GiveUpHole()
		{
			Settle();
			if (!level.CloseHighest([&](std::int32_t a_pour) { pours.erase(a_pour); }, false)) {
				return false;
			}
			RunAgain();
			return true;
		}

		// Every hole starts again with its share, as Leaks::Run has them.
		void RunAgain()
		{
			const float left = level.Left();
			for (auto& open : level.Holes()) {
				pours.erase(open.pour);
				if (refuses) {
					open.pour = 0;
					continue;
				}
				open.pour = ++last;
				pours[last] = { kFlow * std::sqrt(std::max(left - open.height, 0.0f)), kVolume * open.share, kVolume * open.share };
			}
			level.DropRefused();
		}
	};

	// A floor by its height, and what is not floor: walls and a crate, as boxes.
	struct Box
	{
		Point low, high;
		bool  fixed{ true };
	};

	struct Room
	{
		std::function<float(float, float)> floor;
		std::vector<Box>                   boxes;
		float                              water{ -1e9f };

		std::optional<Found> Look(const Point& a_from, const Point& a_to, bool a_onlyFixed) const
		{
			constexpr int kSteps = 1000;
			for (int i = 1; i <= kSteps; ++i) {
				const float t = static_cast<float>(i) / kSteps;
				const Point p{ std::lerp(a_from.x, a_to.x, t), std::lerp(a_from.y, a_to.y, t), std::lerp(a_from.z, a_to.z, t) };
				if (p.z <= water) {
					return Found{ p, 0.0f, true };
				}
				for (const auto& box : boxes) {
					if ((box.fixed || !a_onlyFixed) && p.x >= box.low.x && p.x <= box.high.x && p.y >= box.low.y && p.y <= box.high.y && p.z >= box.low.z && p.z <= box.high.z) {
						return Found{ p, p.z > box.high.z - 1.0f ? 1.0f : 0.0f, box.fixed };
					}
				}
				const float height = floor(p.x, p.y);
				if (p.z <= height) {
					const float dx = floor(p.x + 0.5f, p.y) - floor(p.x - 0.5f, p.y);
					const float dy = floor(p.x, p.y + 0.5f) - floor(p.x, p.y - 0.5f);
					return Found{ { p.x, p.y, height }, 1.0f / std::sqrt(1.0f + dx * dx + dy * dy), true };
				}
			}
			return std::nullopt;
		}

		Cast Eyes() const
		{
			return [this](const Point& a_from, const Point& a_to, bool a_onlyFixed) { return Look(a_from, a_to, a_onlyFixed); };
		}

		bool Holds(float a_x = 0.0f, float a_y = 0.0f) const { return IsLevel({ a_x, a_y, floor(a_x, a_y) }, 5.0f, Eyes()); }
	};
}

namespace
{
	int List(const Settings& a_settings, const char* a_file)
	{
		std::ifstream file(a_file);
		for (std::string line; std::getline(file, line);) {
			std::istringstream row(line);
			std::string        mesh, name;
			float              width{}, depth{}, height{};
			std::getline(row, mesh, '\t');
			std::getline(row, name, '\t');
			row >> width >> depth >> height;
			const auto found = a_settings.Find(mesh, name);
			if (found.why == "not a barrel") {
				continue;
			}
			const bool  listed = found.barrel && found.barrel->volume > 0.0f;
			const bool  flat = found.barrel && !listed && !IsVessel(width, depth, height);
			const float volume = !found.barrel || flat ? 0.0f : listed ? found.barrel->volume : VolumeOf(width, depth, height);
			std::printf("%-6s %6.0f ml  %s  \"%s\"  %s\n", volume > 0.0f ? found.barrel->liquid.c_str() : "-", volume, mesh.c_str(), name.c_str(), flat ? "too flat" : found.why.c_str());
		}
		return 0;
	}
}

int main(int a_count, char** a_arguments)
{
	Settings::Load("dist/SKSE/Plugins/LeakyBarrels.toml");
	const auto settings = Settings::Get();
	if (a_count > 1) {
		return List(*settings, a_arguments[1]);
	}
	{
		Check(Fits("meadbarrel01", "*meadbarrel*") && Fits("a", "a") && Fits("", "*") && Fits("xaxab", "*ab"), "patterns that fit");
		Check(!Fits("meadbarrel01", "*meadbarrel") && !Fits("ab", "a") && !Fits("a", "") && !Fits("kolskeggr", "*keg"), "and that do not");
		Check(HasWord("ale barrel", "ale") && HasWord("barrel of ale", "ale") && HasWord("mead-barrel (2)", "mead"), "words of a name");
		Check(!HasWord("whale barrel", "ale") && !HasWord("barrel of meat", "mead") && !HasWord("ales", "ale") && !HasWord("\xC3\xA9" "ale", "ale"), "not inside others");
		Check(FileOf("BSCyrodiil\\Clutter/barset\\Keg01.NIF") == "keg01" && FileOf("barrel_broken_2") == "barrel_broken_2", "the file of a path");
	}
	{
		const auto liquid = [&](const char* a_model, const char* a_name = "") {
			const auto found = settings->Find(a_model, a_name);
			return found.barrel ? found.barrel->liquid : "-"s;
		};
		Check(settings->enabled && settings->detection.enabled && settings->barrels.size() == 16 && settings->detection.kinds.size() == 7 && settings->maxStreams == 8, "the shipped settings are read");
		Check(LayerCalled("Ground") == 17 && settings->PoolLiftOn(17) == 3.0f && settings->PoolLiftOn(13) == 3.0f && settings->PoolLiftOn(*LayerCalled("static")) == 0.0f,
			"a pool lies 3 above the ground outdoors and on the floor elsewhere");
		Check(liquid("Clutter\\Meadery\\MeadBarrel01.nif") == "ale" && liquid("meshes/clutter/meadery/meadbarrel01.nif", "Mead Barrel") == "ale", "a listed barrel");
		Check(liquid("Clutter\\Meadery\\MeadBarrel01.nif", "Wine Barrel") == "wine" && liquid("Clutter\\Meadery\\MeadBarrel01.nif", "Water Casket") == "water", "its name picks another liquid");
		Check(liquid("Clutter\\OilBarrel\\BFXOilBarrelOpen01.nif", "Water Vat") == "oil", "but only where the settings let it");
		Check(settings->Find("Clutter\\Meadery\\MeadBarrel01.nif", "Wine Barrel").barrel->volume == 6000.0f, "and the size stays as listed");
		Check(liquid("Clutter\\Barrel01.nif", "Black-Briar Mead Barrel") == "ale" && liquid("x\\barrel02_fixed.nif", "Wine Barrel") == "wine", "an ordinary mesh with a name");
		Check(liquid("Clutter\\Barrel01.nif", "Barrel") == "-" && liquid("clutter\\custom_barrels\\barrel_full_3.nif", "Barrel of Meat") == "-", "loot stays dry");
		Check(liquid("other\\MeadBarrel01.nif") == "ale" && liquid("Clutter\\BreweryCaskLargeClosed01.nif") == "ale" && liquid("a\\06-LargeRainBarrel01.nif") == "water", "a mesh of another mod");
		const auto oil = settings->Find("RXB\\bfxoilbarrelclosed01.nif", "Oil Barrel");
		Check(oil.barrel && oil.barrel->liquid == "oil" && oil.barrel->burns, "its oil burns");
		Check(liquid("a\\MeadBarrel_Blood.nif") == "blood", "blood before mead");
		Check(liquid("a\\MeadBarrelFurniture.nif", "MeadBarrel") == "-" && liquid("a\\mead_barrel_broken.nif") == "-", "furniture and broken ones hold nothing");
		Check(liquid("Clutter\\Bottle.nif", "Alto Wine") == "-" && liquid("architecture\\kolskeggrwinehouse.nif") == "-", "a bottle or a house is no barrel");
		auto plain = settings->detection;
		plain.plain = "water";
		Check(Detect(plain, "Clutter\\Barrel01.nif", "Barrel").liquid == "water" && Detect(plain, "a\\CactusGiantBarrel01.nif", "").liquid.empty(), "with plain set ordinary ones leak, a cactus does not");
		plain.enabled = false;
		Check(Detect(plain, "other\\MeadBarrel01.nif", "Mead Barrel").liquid.empty(), "off is off");
	}
	{
		Check(Near(VolumeOf(40, 50, 44), 6000, 1) && Near(FlowOf(6000), 250, 1), "the size of the small mead barrel gives its volume");
		Check(Near(VolumeOf(289, 389, 302), 45000, 5000) && Near(FlowOf(45000), 900, 50), "and that of the giant one");
		Check(VolumeOf(4, 4, 6) >= 500 && VolumeOf(9000, 9000, 9000) <= 60000, "within limits");
		Check(!IsVessel(240, 240, 0) && !IsVessel(240, 240, 15) && IsVessel(284, 284, 161) && IsVessel(40, 50, 44), "a water surface is no barrel");
	}
	{
		const auto flat = [](float, float) { return 0.0f; };
		Room       room{ flat, {} };
		Check(room.Holds(), "a pool lies on a level floor");
		const auto spot = Landing({ 0.0f, 0.0f, 14.0f }, { 1.0f, 0.0f, 0.0f }, 210.0f, room.Eyes());  // 20 cm up at 3 m/s
		Check(spot && Near(spot->x, 42.4f, 1.5f) && Near(spot->z, 0.0f, 0.5f), "a stream lands where it has to");

		room.floor = [](float a_x, float) { return std::sin(a_x * 0.1f) * 2.0f; };
		Check(room.Holds(), "and on planks and flagstones");
		room.floor = [](float a_x, float) { return a_x > 60.0f ? 14.0f * std::ceil((a_x - 60.0f) / 25.0f) : 0.0f; };
		Check(!room.Holds(), "not at the foot of stairs");
		room.floor = [](float a_x, float) { return 14.0f * std::floor(a_x / 25.0f); };
		Check(!room.Holds(12.0f), "nor on them");
		room.floor = [](float a_x, float) { return a_x * 0.15f; };
		Check(!room.Holds(), "not on a slope");
		room.floor = [](float a_x, float) { return a_x * 0.02f; };
		Check(room.Holds(), "one you cannot see does not count");
		room.floor = [](float a_x, float) { return a_x > 70.0f ? -300.0f : 0.0f; };
		Check(!room.Holds(), "not at the edge of a ledge");
		room.floor = [](float a_x, float a_y) { return 9.0f * std::sin(a_x * 0.05f) * std::cos(a_y * 0.05f); };
		Check(!room.Holds(), "not on rough ground");
		room.floor = [](float a_x, float a_y) { return std::hypot(a_x - 60.0f, a_y) < 25.0f ? 12.0f : 0.0f; };
		Check(!room.Holds(), "not over a rock");
		room.floor = flat;

		room.boxes = { { { 50.0f, -500.0f, -10.0f }, { 60.0f, 500.0f, 200.0f } } };
		Check(room.Holds(), "a wall beside it is no hindrance");
		room.boxes.push_back({ { -60.0f, -500.0f, -10.0f }, { -50.0f, 500.0f, 200.0f } });
		Check(!room.Holds(), "a gap too narrow for it is");

		room.boxes = { { { 20.0f, -20.0f, 0.0f }, { 60.0f, 20.0f, 40.0f }, false } };
		Check(room.Holds(), "clutter stands in it");
		const auto below = Landing({ 0.0f, 0.0f, 14.0f }, { 1.0f, 0.0f, 0.0f }, 210.0f, room.Eyes());
		Check(below && below->x < 20.0f && below->x > 10.0f && Near(below->z, 0.0f, 0.5f), "a crate in the way: it lands in front of it");

		room.boxes.clear();
		room.water = 5.0f;
		Check(!Landing({ 0.0f, 0.0f, 14.0f }, { 1.0f, 0.0f, 0.0f }, 210.0f, room.Eyes()), "none on water");
	}
	{
		Drained barrel;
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
		Drained one, two;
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
		Drained barrel;
		barrel.Shoot(0.1f);
		for (int i = 0; i < 10; ++i) {
			barrel.Run(1.0f);
			barrel.Shoot(0.15f + 0.05f * static_cast<float>(i % 7));
		}
		Check(barrel.pours.size() <= kMostHoles && barrel.level.Holes().size() <= kMostHoles, "eleven arrows, no more pours than PourFX lets run");
		Check(barrel.total + 0.1f * kVolume <= kVolume * 1.01f, "eleven arrows never pour more than there is");
		barrel.Run(200.0f);
		Check(Near(barrel.total, 0.9f * kVolume, 60.0f), "they drain it to the lowest hole, no farther");
	}
	{
		Drained barrel;
		barrel.Shoot(0.4f);
		barrel.Run(2.0f);
		barrel.pours.clear();
		barrel.Settle();
		Check(Near(barrel.level.Now(kVolume, [](auto) { return false; }, [](auto) { return 0.0f; }), 0.4f, 0.001f), "asked again, it says the same");
		Check(Near(barrel.level.Left(), 0.4f, 0.001f), "left alone, it ran down to the hole meanwhile");
	}
	{
		// seen in game 2026-12-27: arrows above the liquid of a leaking barrel
		Drained barrel;
		barrel.Shoot(0.45f);
		barrel.Run(16.0f);
		for (int i = 0; i < 5; ++i) {
			Check(!barrel.Shoot(0.9f), "an arrow above the liquid of a leaking barrel does nothing");
			barrel.Run(0.5f);
		}
		barrel.Settle();
		Check(Near(barrel.level.Left(), 1.0f - barrel.total / kVolume, 0.01f), "and does not take the same liquid off twice");
	}
	{
		// seen in game 2026-12-28: PourFX knew no blood, and the barrel counted as drained
		Drained barrel;
		barrel.refuses = true;
		barrel.Shoot(0.2f);
		barrel.Settle();
		Check(Near(barrel.level.Left(), 1.0f, 0.001f), "a pour that is refused takes nothing out");
		barrel.refuses = false;
		Check(barrel.Shoot(0.4f), "and the barrel leaks once it is not");
		barrel.Run(200.0f);
		Check(Near(barrel.total, 0.6f * kVolume, 60.0f), "down to that hole");
	}
	{
		// reported 2026-12-31: with three barrels leaking PourFX cut streams past its eight
		constexpr auto kNone = static_cast<std::size_t>(-1);
		Check(WhichCloses({ 4, 4, 1 }, 2) == 0 && WhichCloses({ 2, 4 }, 0) == 1, "the barrel with the most running holes gives one up");
		Check(WhichCloses({ 3, 3, 3 }, 2) == 2 && WhichCloses({ 4, 3, 4 }, 2) == 2, "the one just hit, among equals");
		Check(WhichCloses({ 1, 1, 1, 1, 1 }, 4) == 0, "but not the hole it just got");
		Check(WhichCloses({ 0, 1 }, 1) == kNone && WhichCloses({}, kNone) == kNone, "and none when nothing else runs");

		Drained barrel;
		barrel.Shoot(0.2f);
		barrel.Run(1.0f);
		barrel.Shoot(0.5f);
		barrel.Run(1.0f);
		barrel.Settle();
		const float before = barrel.level.Left();
		Check(barrel.GiveUpHole() && barrel.level.Holes().size() == 1 && barrel.level.Holes().front().height == 0.2f && barrel.pours.size() == 1,
			"a barrel that gives up a hole closes its highest");
		Check(Near(barrel.level.Left(), before, 0.001f), "and what is in it stays");
		barrel.Run(200.0f);
		Check(Near(barrel.total, 0.8f * kVolume, 60.0f), "to run out through the other one, down to it");

		Drained newest;
		newest.Shoot(0.3f);
		Check(!newest.level.CloseHighest([](std::int32_t) {}, true) && newest.level.Holes().size() == 1, "the newest hole is spared when asked");
		newest.Shoot(0.1f);
		Check(newest.level.CloseHighest([](std::int32_t) {}, true) && newest.level.Holes().front().height == 0.1f, "and the one before it closes");
	}
	std::printf(g_failed ? "%d failed\n" : "all passed\n", g_failed);
	return g_failed ? 1 : 0;
}
