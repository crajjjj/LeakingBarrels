#include "Leaks.h"

#include "API/PourFXAPI.h"
#include "Clock.h"
#include "Ground.h"
#include "Level.h"
#include "Pools.h"
#include "Settings.h"

namespace LeakyBarrels::Leaks
{
	namespace
	{
		constexpr float        kGravity = 9.81f;
		constexpr float        kProbe = 40.0f;       // game units before and behind the hit
		constexpr float        kFacesUp = 0.7f;      // a hole in the lid does not run
		constexpr float        kOutOfWood = 1.0f;    // game units from the surface to the mouth
		constexpr float        kUnits = 70.0f;       // game units in a metre, as PourFX has it
		constexpr float        kOverFloor = 2.0f;    // game units above a pool's place its floor is looked for from...
		constexpr float        kUnderFloor = 20.0f;  // ...down to this far below; from higher up, a shelf over it would count
		constexpr std::int32_t kSourceSpace = 0;     // the hole goes where the barrel goes

		struct PourFX
		{
			decltype(&PourFX_PourEx)    pour{ nullptr };
			decltype(&PourFX_Stop)      stop{ nullptr };
			decltype(&PourFX_IsPouring) isPouring{ nullptr };
			decltype(&PourFX_GetPoured) poured{ nullptr };
			decltype(&PourFX_SetPuddles) setPuddles{ nullptr };
		};
		PourFX g_pourFX;

		struct Leaking
		{
			Level       level;
			float       volume{ 0.0f };
			float       tap{ 0.0f };
			float       height{ 0.0f };  // game units, of the vessel
			float       flow{ 0.0f };    // ml a second from a hole at the bottom of a full one
			std::string liquid;

			// for a pool of oil
			RE::ObjectRefHandle target;
			bool                burns{ false };
			bool                tried{ false };  // there is no place for one where it leaks now
			float               pooled{ 1.0f };  // the level when the last one was laid
		};

		// The barrels that were hit, by reference; full again after a load. SKSE runs its
		// tasks on whichever thread is free and the prompt asks from another, hence the lock.
		std::mutex                              g_lock;
		std::unordered_map<RE::FormID, Leaking> g_barrels;

		// The surface a ray finds, if it is the target's. After PourFX's Ground::Cast, which
		// follows OStrands' CastDown (FluidManager.cpp) by LeonVanWinkle (Saint), GPL-3.0.
		std::optional<RE::NiPoint3> NormalByRay(const RE::TESObjectREFR& a_target, const RE::NiPoint3& a_from, const RE::NiPoint3& a_to)
		{
			auto* cell = a_target.GetParentCell();
			auto* world = cell ? cell->GetbhkWorld() : nullptr;
			if (!world) {
				return std::nullopt;
			}
			const float     scale = RE::bhkWorld::GetWorldScale();
			RE::bhkPickData pick{};
			pick.rayInput.from = RE::hkVector4(a_from * scale);
			pick.rayInput.to = RE::hkVector4(a_to * scale);
			pick.rayInput.filterInfo.SetCollisionLayer(RE::COL_LAYER::kCameraPick);
			pick.rayInput.enableShapeCollectionFilter = true;

			RE::BSReadLockGuard guard(world->worldLock);
			if (!world->PickObject(pick) || !pick.rayOutput.HasHit() || !pick.rayOutput.rootCollidable ||
				RE::TESHavokUtilities::FindCollidableRef(*pick.rayOutput.rootCollidable) != &a_target) {
				return std::nullopt;
			}
			const auto&  quad = pick.rayOutput.normal.quad.m128_f32;
			RE::NiPoint3 normal{ quad[0], quad[1], quad[2] };
			if (!(normal.Unitize() > 0.5f)) {
				return std::nullopt;
			}
			return normal;
		}

		struct Extent
		{
			float bottom;
			float top;
		};

		using Bounds = RE::TESBoundObject::BOUND_DATA;

		bool IsFlat(const Bounds& a_bounds)
		{
			return a_bounds.boundMax.z <= a_bounds.boundMin.z;
		}

		// The bounds of a static with that mesh, zero if there is none.
		Bounds BoundsOfStatic(const std::string& a_key)
		{
			auto* data = RE::TESDataHandler::GetSingleton();
			if (!data) {
				return {};
			}
			for (const auto type : { RE::FormType::MovableStatic, RE::FormType::Static }) {
				for (auto* form : data->GetFormArray(type)) {
					// a movable static is one of these as well, and its form is that part of it
					const auto* other = static_cast<RE::TESObjectSTAT*>(form);
					if (other && !IsFlat(other->boundData) && other->GetModel() && ModelKey(other->GetModel()) == a_key) {
						return other->boundData;
					}
				}
			}
			return {};
		}

		// The bounds of the base, or of a static with the same mesh: a mod that swaps a barrel
		// for its own may leave them at zero (Dynamic Things Alternative's blood barrels).
		Bounds BoundsOf(const RE::TESBoundObject& a_base, const std::string& a_model)
		{
			if (!IsFlat(a_base.boundData)) {
				return a_base.boundData;
			}
			// A load order has tens of thousands of statics: they are gone through once for a mesh.
			static std::mutex                              lock;
			static std::unordered_map<std::string, Bounds> known;
			auto                                           key = ModelKey(a_model);
			const std::scoped_lock                         guard(lock);
			const auto                                     found = known.find(key);
			if (found != known.end()) {
				return found->second;
			}
			const auto bounds = BoundsOfStatic(key);
			known.emplace(std::move(key), bounds);
			return bounds;
		}

		// Where the barrel ends in world z, however it was placed: its bounds, turned with it.
		std::optional<Extent> ExtentOf(const RE::NiTransform& a_world, const Bounds& a_bounds)
		{
			Extent extent{ std::numeric_limits<float>::max(), std::numeric_limits<float>::lowest() };
			for (int corner = 0; corner < 8; ++corner) {
				const RE::NiPoint3 local{
					static_cast<float>(corner & 1 ? a_bounds.boundMax.x : a_bounds.boundMin.x),
					static_cast<float>(corner & 2 ? a_bounds.boundMax.y : a_bounds.boundMin.y),
					static_cast<float>(corner & 4 ? a_bounds.boundMax.z : a_bounds.boundMin.z)
				};
				const float z = (a_world * local).z;
				extent.bottom = std::min(extent.bottom, z);
				extent.top = std::max(extent.top, z);
			}
			return extent.top - extent.bottom > 1.0f ? std::optional(extent) : std::nullopt;
		}
	}

	namespace
	{
		// Metres a second out of a hole: what stands above it drives it.
		float SpeedOf(float a_head, float a_height)
		{
			return std::max(std::sqrt(2.0f * kGravity * std::max(a_head, 0.0f) * a_height * RE::bhkWorld::GetWorldScale()), 0.3f);
		}

		// Holes are kept in the barrel's own axes, as PourFX takes them.
		RE::NiPoint3 AsPoint(const float (&a_values)[3]) { return { a_values[0], a_values[1], a_values[2] }; }

		bool LayPool(RE::TESObjectREFR& a_barrel, const std::vector<Hole>& a_holes, float a_level, float a_height, const Settings& a_settings)
		{
			const RE::NiPointer<RE::NiAVObject> model(a_barrel.Get3D());
			auto*                               cell = a_barrel.GetParentCell();
			if (!model || !cell || !cell->IsAttached()) {
				return false;
			}
			const auto cast = Ground::In(*cell, &a_barrel);
			for (const auto& hole : a_holes) {
				const auto mouth = model->world.translate + model->world.rotate * AsPoint(hole.point);
				const auto along = model->world.rotate * AsPoint(hole.normal);
				const auto spot = Landing({ mouth.x, mouth.y, mouth.z }, { along.x, along.y, along.z }, SpeedOf(a_level - hole.height, a_height) * kUnits, cast);
				if (!spot) {
					logger::info("{:08X}: the oil lands on no floor; no pool", a_barrel.GetFormID());
				} else if (!IsLevel(*spot, a_settings.poolUneven, cast)) {
					logger::info("{:08X}: the floor at ({:.1f}, {:.1f}, {:.1f}) is uneven; no pool", a_barrel.GetFormID(), spot->x, spot->y, spot->z);
				} else {
					// What the floor is decides how high the pool lies: on the landscape it would sink in.
					const auto under = cast({ spot->x, spot->y, spot->z + kOverFloor }, { spot->x, spot->y, spot->z - kUnderFloor }, true);
					const auto layer = under ? under->layer : std::uint8_t{ 0 };
					if (Pools::Lay(a_barrel, *cell, { spot->x, spot->y, spot->z + a_settings.PoolLiftOn(layer) }, LayerName(layer))) {
						return true;
					}
				}
			}
			return false;
		}

		// Starts every hole of the barrel with its share. PourFX cannot change what a running
		// pour has left, so the holes that were open stop and start again: as strong as they
		// were, there is no gap to see, and they land in the same PourFX puddles. Under g_lock.
		void Run(RE::TESObjectREFR& a_target, Leaking& a_leaking)
		{
			auto&       level = a_leaking.level;
			const float left = level.Left();
			for (auto& open : level.Holes()) {
				if (open.pour) {
					g_pourFX.stop(open.pour);
				}
				const float head = std::max(left - open.height, 0.0f);
				const float speed = SpeedOf(head, a_leaking.height);
				const float flow = a_leaking.flow * std::sqrt(head);
				const float volume = a_leaking.volume * open.share;
				open.pour = flow > 0.0f && volume > 0.0f ? g_pourFX.pour(&a_target, "", a_leaking.liquid.c_str(), flow, 0.0f, volume, speed, kSourceSpace,
															   open.normal[0], open.normal[1], open.normal[2], open.point[0], open.point[1], open.point[2]) :
				                                           0;
				logger::info("  hole at {:.0f}%: {}", open.height * 100.0f,
					open.pour ? std::format("pour {}, {:.0f} ml of {} at {:.0f} ml/s, {:.1f} m/s", open.pour, volume, a_leaking.liquid, flow, speed) :
					flow > 0.0f && volume > 0.0f ? std::format("PourFX refused to pour \"{}\", see PourFX.log; the barrel keeps it", a_leaking.liquid) :
												   "run dry"s);
			}
			level.DropRefused();
			if (a_leaking.burns && Pools::Has(a_target.GetFormID())) {
				for (const auto& open : level.Holes()) {
					g_pourFX.setPuddles(open.pour, false);  // it lands in the pool
				}
			}
		}

		// PourFX runs max_pours pours at once and past that cuts one short, which here would
		// count as run dry. So past max_streams in all a hole closes here first: the highest
		// of the barrel with the most running, whose liquid stays in. Under g_lock, once the
		// barrel that was hit has its new hole and before its holes run.
		void MakeRoom(RE::FormID a_hit, std::size_t a_most)
		{
			for (int round = 0; round < 64; ++round) {
				std::vector<RE::FormID>  ids;
				std::vector<std::size_t> running;
				std::size_t              hit = static_cast<std::size_t>(-1);
				std::size_t              total = 0;
				for (auto& [id, leaking] : g_barrels) {
					auto&             holes = leaking.level.Holes();
					const std::size_t count = id == a_hit ? holes.size() :
					                                        static_cast<std::size_t>(std::ranges::count_if(holes, [](const Hole& a_hole) {
																return a_hole.pour && g_pourFX.isPouring(a_hole.pour);
															}));
					if (id == a_hit) {
						hit = ids.size();
					}
					ids.push_back(id);
					running.push_back(count);
					total += count;
				}
				const auto which = total > a_most ? WhichCloses(running, hit) : static_cast<std::size_t>(-1);
				if (which >= ids.size()) {
					return;
				}
				auto& leaking = g_barrels.at(ids[which]);  // no barrel is added here: the caller's references hold
				if (which == hit) {
					leaking.level.CloseHighest(g_pourFX.stop, true);
					logger::info("  {} streams run in all: its highest hole closes", total);
					continue;
				}
				// it gives up a hole and runs again with what is left divided anew
				leaking.level.Settle(leaking.volume, g_pourFX.isPouring, g_pourFX.poured);
				if (leaking.level.CloseHighest(g_pourFX.stop, false)) {
					logger::info("  {} streams run in all: the highest hole of {:08X} closes", total, ids[which]);
					if (const auto target = leaking.target.get()) {
						Run(*target, leaking);
					}
				}
			}
		}
	}

	bool Connect()
	{
		const auto dll = GetModuleHandleA("PourFX.dll");
		if (!dll) {
			return false;
		}
		const auto find = [dll]<class T>(T& a_function, const char* a_name) {
			a_function = reinterpret_cast<T>(GetProcAddress(dll, a_name));
			return a_function != nullptr;
		};
		return find(g_pourFX.pour, "PourFX_PourEx") && find(g_pourFX.stop, "PourFX_Stop") &&
		       find(g_pourFX.isPouring, "PourFX_IsPouring") && find(g_pourFX.poured, "PourFX_GetPoured") &&
		       find(g_pourFX.setPuddles, "PourFX_SetPuddles");
	}

	void Reset()
	{
		const std::scoped_lock lock(g_lock);
		g_barrels.clear();
	}

	bool IsBelowTap(const RE::TESObjectREFR& a_target)
	{
		const std::scoped_lock lock(g_lock);
		const auto             found = g_barrels.find(a_target.GetFormID());
		if (found == g_barrels.end()) {
			return false;
		}
		const auto& leaking = found->second;
		return leaking.level.Now(leaking.volume, g_pourFX.isPouring, g_pourFX.poured) <= leaking.tap;
	}

	bool Tick()
	{
		const auto settings = Settings::Get();
		if (!settings->pools) {
			return false;
		}
		struct Due
		{
			RE::FormID          barrel;
			RE::ObjectRefHandle target;
			std::vector<Hole>   holes;
			float               level;
			float               height;
		};
		std::vector<Due> dues;
		bool             waiting = false;
		{
			const std::scoped_lock lock(g_lock);
			for (auto& [id, leaking] : g_barrels) {
				const auto& holes = leaking.level.Holes();
				if (!leaking.burns || leaking.tried || holes.empty()) {
					continue;
				}
				const float level = leaking.level.Now(leaking.volume, g_pourFX.isPouring, g_pourFX.poured);
				if ((leaking.pooled - level) * leaking.volume >= settings->poolAfter && !Pools::Has(id)) {
					dues.push_back({ id, leaking.target, holes, level, leaking.height });
				} else {
					waiting |= std::ranges::any_of(holes, [](const Hole& a_hole) { return g_pourFX.isPouring(a_hole.pour); });
				}
			}
		}
		for (auto& due : dues) {
			std::ranges::sort(due.holes, {}, &Hole::height);  // the lowest runs longest
			const auto target = due.target.get();
			const bool laid = target && LayPool(*target, due.holes, due.level, due.height, *settings);

			const std::scoped_lock lock(g_lock);
			const auto             found = g_barrels.find(due.barrel);
			if (found == g_barrels.end()) {
				continue;
			}
			found->second.tried = !laid;
			if (laid) {
				found->second.pooled = due.level;
				for (const auto& hole : found->second.level.Holes()) {
					g_pourFX.setPuddles(hole.pour, false);  // it lands in the pool from now on
				}
				waiting = true;
			}
		}
		return waiting;
	}

	void Open(const Hit& a_hit)
	{
		const auto target = a_hit.target.get();
		auto*      base = target ? target->GetBaseObject() : nullptr;
		const auto settings = Settings::Get();
		if (!base || !settings->enabled || !g_pourFX.pour) {
			return;
		}
		// by mesh, not by form: base object swaps replace the form and keep the mesh
		const auto*       model = skyrim_cast<RE::TESModel*>(base);
		const std::string path = model && model->GetModel() ? model->GetModel() : "";
		auto              found = settings->Find(path, base->GetName());
		if (settings->debugLog) {
			logger::info("arrow hit {:08X} (base {:08X}, \"{}\"): {}", target->GetFormID(), base->GetFormID(), path, found.why);
		}
		if (!found.barrel) {
			return;
		}
		auto& barrel = *found.barrel;

		// One look at the model for all that follows: this need not be the main thread, and the
		// game may take the 3D away meanwhile.
		const RE::NiPointer<RE::NiAVObject> model3D(target->Get3D());
		if (!model3D) {
			logger::warn("{:08X}: no 3D; no leak", target->GetFormID());
			return;
		}
		const auto world = model3D->world;

		// The game gives the surface normal when its ray found the hit, and the arrow's
		// reversed velocity, hundreds of units long, when a swept shape did.
		RE::NiPoint3 normal = a_hit.against;
		const float  length = normal.Unitize();
		const char*  source = "engine";
		if (!std::isfinite(length) || length <= 0.0f || !std::isfinite(a_hit.point.x + a_hit.point.y + a_hit.point.z)) {
			logger::warn("{:08X}: the game gave no place or direction for the hit; no leak", target->GetFormID());
			return;
		}
		if (!(length > 0.9f && length < 1.1f)) {
			const auto surface = NormalByRay(*target, a_hit.point + normal * kProbe, a_hit.point - normal * kProbe);
			source = surface ? "ray" : "flight";
			normal = surface.value_or(normal);
		}

		const auto bounds = BoundsOf(*base, path);
		const auto extent = ExtentOf(world, bounds);
		if (!extent) {
			logger::warn("{:08X}: no bounds; no leak", target->GetFormID());
			return;
		}
		if (barrel.volume <= 0.0f) {
			const float scale = world.scale;
			const auto  side = [scale](std::int16_t a_from, std::int16_t a_to) { return static_cast<float>(a_to - a_from) * scale; };
			const float width = side(bounds.boundMin.x, bounds.boundMax.x);
			const float depth = side(bounds.boundMin.y, bounds.boundMax.y);
			const float tall = side(bounds.boundMin.z, bounds.boundMax.z);
			if (!IsVessel(width, depth, tall)) {
				logger::info("{:08X} is {:.0f} x {:.0f} x {:.0f}, too flat for a barrel: no leak", target->GetFormID(), width, depth, tall);
				return;
			}
			barrel.volume = VolumeOf(width, depth, tall);
			barrel.flow = FlowOf(barrel.volume);
		}
		const float bottom = std::lerp(extent->bottom, extent->top, barrel.bottom);
		const float height = extent->top - bottom;
		if (a_hit.point.z < bottom && barrel.bottom > 0.0f) {
			logger::info("{:08X} hit at height {:.1f}, below the vessel, which starts at {:.1f}: no leak", target->GetFormID(), a_hit.point.z, bottom);
			return;
		}
		const auto  inward = world.rotate.Transpose();
		const auto  mouth = inward * (a_hit.point + normal * kOutOfWood - world.translate);
		const auto  along = inward * normal;
		const Hole  hole{
			.height = std::clamp((a_hit.point.z - bottom) / height, 0.0f, 1.0f),
			.point = { mouth.x, mouth.y, mouth.z },
			.normal = { along.x, along.y, along.z }
		};

		const std::scoped_lock lock(g_lock);
		auto&                  leaking = g_barrels[target->GetFormID()];
		auto&                  level = leaking.level;
		leaking.volume = barrel.volume;
		leaking.tap = barrel.tap;
		leaking.height = height;
		leaking.flow = barrel.flow;
		leaking.liquid = barrel.liquid;
		leaking.target = a_hit.target;
		leaking.burns = barrel.burns;
		level.Settle(barrel.volume, g_pourFX.isPouring, g_pourFX.poured);
		const float left = level.Left();
		const bool  runs = normal.z < kFacesUp && level.Open(hole, g_pourFX.stop);
		logger::info("{:08X} hit at ({:.1f}, {:.1f}, {:.1f}), vector length {:.2f}, normal ({:.2f}, {:.2f}, {:.2f}) from {}; hole at {:.0f}% of the height, liquid at {:.0f}%: {}",
			target->GetFormID(), a_hit.point.x, a_hit.point.y, a_hit.point.z, length, normal.x, normal.y, normal.z, source, hole.height * 100.0f, left * 100.0f,
			runs ? "it leaks" : "no leak");
		if (!runs) {
			return;
		}
		MakeRoom(target->GetFormID(), static_cast<std::size_t>(settings->maxStreams));
		Run(*target, leaking);
		if (leaking.burns && settings->pools && !level.Holes().empty()) {
			leaking.tried = false;
			Clock::Start();
		}
	}
}
