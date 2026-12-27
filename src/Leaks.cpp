#include "Leaks.h"

#include "API/PourFXAPI.h"
#include "Level.h"
#include "Settings.h"

namespace LeakyBarrels::Leaks
{
	namespace
	{
		constexpr float        kGravity = 9.81f;
		constexpr float        kProbe = 40.0f;       // game units before and behind the hit
		constexpr float        kFacesUp = 0.7f;      // a hole in the lid does not run
		constexpr float        kOutOfWood = 1.0f;    // game units from the surface to the mouth
		constexpr std::int32_t kWorldSpace = 2;

		struct PourFX
		{
			decltype(&PourFX_PourEx)    pour{ nullptr };
			decltype(&PourFX_Stop)      stop{ nullptr };
			decltype(&PourFX_IsPouring) isPouring{ nullptr };
			decltype(&PourFX_GetPoured) poured{ nullptr };
		};
		PourFX g_pourFX;

		struct Leaking
		{
			Level level;
			float volume{ 0.0f };
			float tap{ 0.0f };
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
			if (!world->PickObject(pick) || !pick.rayOutput.HasHit() ||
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

		// The bounds of the base, or of a static with the same mesh: a mod that swaps a barrel
		// for its own may leave them at zero (Dynamic Things Alternative's blood barrels).
		Bounds BoundsOf(const RE::TESBoundObject& a_base, const std::string& a_model)
		{
			auto* data = RE::TESDataHandler::GetSingleton();
			if (!IsFlat(a_base.boundData) || !data) {
				return a_base.boundData;
			}
			const auto key = ModelKey(a_model);
			for (const auto type : { RE::FormType::MovableStatic, RE::FormType::Static }) {
				for (auto* form : data->GetFormArray(type)) {
					// a movable static is one of these as well, and its form is that part of it
					const auto* other = static_cast<RE::TESObjectSTAT*>(form);
					if (other && !IsFlat(other->boundData) && other->GetModel() && ModelKey(other->GetModel()) == key) {
						return other->boundData;
					}
				}
			}
			return a_base.boundData;
		}

		// Where the barrel ends in world z, however it was placed: its bounds, turned with it.
		std::optional<Extent> ExtentOf(const RE::TESObjectREFR& a_target, const Bounds& a_bounds)
		{
			const auto* model = a_target.Get3D();
			if (!model) {
				return std::nullopt;
			}
			Extent extent{ std::numeric_limits<float>::max(), std::numeric_limits<float>::lowest() };
			for (int corner = 0; corner < 8; ++corner) {
				const RE::NiPoint3 local{
					static_cast<float>(corner & 1 ? a_bounds.boundMax.x : a_bounds.boundMin.x),
					static_cast<float>(corner & 2 ? a_bounds.boundMax.y : a_bounds.boundMin.y),
					static_cast<float>(corner & 4 ? a_bounds.boundMax.z : a_bounds.boundMin.z)
				};
				const float z = (model->world * local).z;
				extent.bottom = std::min(extent.bottom, z);
				extent.top = std::max(extent.top, z);
			}
			return extent.top - extent.bottom > 1.0f ? std::optional(extent) : std::nullopt;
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
		       find(g_pourFX.isPouring, "PourFX_IsPouring") && find(g_pourFX.poured, "PourFX_GetPoured");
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
		const auto& [level, volume, tap] = found->second;
		return level.Now(volume, g_pourFX.isPouring, g_pourFX.poured) <= tap;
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
		const auto*       barrel = settings->Find(path);
		if (settings->debugLog) {
			logger::info("arrow hit {:08X} (base {:08X}, \"{}\"): {}", target->GetFormID(), base->GetFormID(), path, barrel ? "a barrel" : "not listed");
		}
		if (!barrel) {
			return;
		}

		// The game gives the surface normal when its ray found the hit, and the arrow's
		// reversed velocity, hundreds of units long, when a swept shape did.
		RE::NiPoint3 normal = a_hit.against;
		const float  length = normal.Unitize();
		const char*  source = "engine";
		if (!(length > 0.9f && length < 1.1f)) {
			const auto found = NormalByRay(*target, a_hit.point + normal * kProbe, a_hit.point - normal * kProbe);
			source = found ? "ray" : "flight";
			normal = found.value_or(normal);
		}

		const auto extent = ExtentOf(*target, BoundsOf(*base, path));
		if (!extent) {
			logger::warn("{:08X}: no 3D or no bounds; no leak", target->GetFormID());
			return;
		}
		const float bottom = std::lerp(extent->bottom, extent->top, barrel->bottom);
		const float height = extent->top - bottom;
		if (a_hit.point.z < bottom && barrel->bottom > 0.0f) {
			logger::info("{:08X} hit at height {:.1f}, below the vessel, which starts at {:.1f}: no leak", target->GetFormID(), a_hit.point.z, bottom);
			return;
		}
		const auto  mouth = a_hit.point + normal * kOutOfWood;
		const Hole  hole{
			.height = std::clamp((a_hit.point.z - bottom) / height, 0.0f, 1.0f),
			.point = { mouth.x, mouth.y, mouth.z },
			.normal = { normal.x, normal.y, normal.z }
		};

		const std::scoped_lock lock(g_lock);
		auto&                  leaking = g_barrels[target->GetFormID()];
		auto&                  level = leaking.level;
		leaking.volume = barrel->volume;
		leaking.tap = barrel->tap;
		level.Settle(barrel->volume, g_pourFX.isPouring, g_pourFX.poured);
		const float left = level.Left();
		const bool  runs = normal.z < kFacesUp && level.Open(hole);
		logger::info("{:08X} hit at ({:.1f}, {:.1f}, {:.1f}), vector length {:.2f}, normal ({:.2f}, {:.2f}, {:.2f}) from {}; hole at {:.0f}% of the height, liquid at {:.0f}%: {}",
			target->GetFormID(), a_hit.point.x, a_hit.point.y, a_hit.point.z, length, normal.x, normal.y, normal.z, source, hole.height * 100.0f, left * 100.0f,
			runs ? "it leaks" : "no leak");
		if (!runs) {
			return;
		}

		// PourFX cannot change what a running pour has left, so the holes that were open
		// start again with their new share: as strong as they were, there is no gap to see.
		for (auto& open : level.Holes()) {
			if (open.pour) {
				g_pourFX.stop(open.pour);
			}
			// what stands above a hole drives it
			const float head = std::max(left - open.height, 0.0f);
			const float speed = std::max(std::sqrt(2.0f * kGravity * head * height * RE::bhkWorld::GetWorldScale()), 0.3f);
			const float flow = barrel->flow * std::sqrt(head);
			const float volume = barrel->volume * open.share;
			open.pour = flow > 0.0f && volume > 0.0f ? g_pourFX.pour(target.get(), "", barrel->liquid.c_str(), flow, 0.0f, volume, speed, kWorldSpace,
														   open.normal[0], open.normal[1], open.normal[2], open.point[0], open.point[1], open.point[2]) :
			                                           0;
			logger::info("  hole at {:.0f}%: {}", open.height * 100.0f,
				open.pour ? std::format("pour {}, {:.0f} ml of {} at {:.0f} ml/s, {:.1f} m/s", open.pour, volume, barrel->liquid, flow, speed) :
				flow > 0.0f && volume > 0.0f ? "PourFX refused the pour"s :
											   "run dry"s);
		}
	}
}
