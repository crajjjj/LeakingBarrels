#include "Ground.h"

// From PourFX's Ground.cpp, whose raycast follows OStrands' CastDown (FluidManager.cpp) by
// LeonVanWinkle (Saint), GPL-3.0.

namespace LeakyBarrels::Ground
{
	namespace
	{
		constexpr float kStepOver = 1.0f;  // game units past something ignored
		constexpr int   kMostIgnored = 8;

		bool IsLoose(RE::COL_LAYER a_layer)
		{
			switch (a_layer) {
			case RE::COL_LAYER::kClutter:
			case RE::COL_LAYER::kWeapon:
			case RE::COL_LAYER::kProps:
			case RE::COL_LAYER::kProjectile:
			case RE::COL_LAYER::kDebrisSmall:
			case RE::COL_LAYER::kDebrisLarge:
				return true;
			default:
				return false;
			}
		}

		bool IsUnseen(RE::COL_LAYER a_layer)
		{
			switch (a_layer) {
			case RE::COL_LAYER::kCharController:
			case RE::COL_LAYER::kBipedNoCC:
			case RE::COL_LAYER::kTrigger:
			case RE::COL_LAYER::kInvisibleWall:
			case RE::COL_LAYER::kStairHelper:
				return true;
			default:
				return false;
			}
		}

		std::optional<float> WaterHeight(RE::TESObjectCELL& a_cell)
		{
			if (a_cell.cellFlags.none(RE::TESObjectCELL::Flag::kHasWater)) {
				return std::nullopt;
			}
			const float height = a_cell.IsInteriorCell() ? a_cell.GetRuntimeData().waterHeight : a_cell.GetExteriorWaterHeight();
			return std::abs(height) < 1e6f ? std::optional(height) : std::nullopt;  // the "none" values are huge
		}

		std::optional<Found> Look(RE::TESObjectCELL& a_cell, const RE::TESObjectREFR* a_ignore, const RE::NiPoint3& a_from, const RE::NiPoint3& a_to, bool a_onlyFixed)
		{
			auto* world = a_cell.GetbhkWorld();
			if (!world) {
				return std::nullopt;
			}
			std::optional<Found> found;
			const float          scale = RE::bhkWorld::GetWorldScale();
			RE::NiPoint3         along = a_to - a_from;
			const float          length = along.Unitize();
			{
				RE::BSReadLockGuard guard(world->worldLock);
				float               start = 0.0f;
				for (int ignored = 0; ignored <= kMostIgnored && start < length; ++ignored) {
					RE::bhkPickData pick{};
					pick.rayInput.from = RE::hkVector4((a_from + along * start) * scale);
					pick.rayInput.to = RE::hkVector4(a_to * scale);
					pick.rayInput.filterInfo.SetCollisionLayer(RE::COL_LAYER::kCameraPick);
					pick.rayInput.enableShapeCollectionFilter = true;
					if (!world->PickObject(pick) || !pick.rayOutput.HasHit() || !pick.rayOutput.rootCollidable) {
						break;
					}
					const float fraction = pick.rayOutput.hitFraction;
					if (!(fraction >= 0.0f && fraction <= 1.0f)) {
						break;
					}
					const float at = start + (length - start) * fraction;
					const auto& collidable = *pick.rayOutput.rootCollidable;
					const auto  layer = collidable.GetCollisionLayer();
					const auto* ref = RE::TESHavokUtilities::FindCollidableRef(collidable);
					const bool  loose = IsLoose(layer) || (ref && ref->IsActor());
					if (IsUnseen(layer) || (ref && ref == a_ignore) || (loose && a_onlyFixed)) {
						start = at + kStepOver;
						continue;
					}
					const auto&  quad = pick.rayOutput.normal.quad.m128_f32;
					RE::NiPoint3 normal{ quad[0], quad[1], quad[2] };
					if (!(normal.Unitize() > 0.5f)) {
						normal = { 0.0f, 0.0f, 1.0f };
					}
					if (normal.Dot(along) > 0.0f) {
						normal = -normal;
					}
					const RE::NiPoint3 point = a_from + along * at;
					found = Found{ { point.x, point.y, point.z }, normal.z, !loose, static_cast<std::uint8_t>(layer) };
					break;
				}
			}
			if (const auto water = WaterHeight(a_cell); water && a_to.z <= *water && (!found || found->point.z < *water)) {
				return Found{ { a_to.x, a_to.y, *water }, 0.0f, true, static_cast<std::uint8_t>(RE::COL_LAYER::kWater) };
			}
			return found;
		}
	}

	Cast In(RE::TESObjectCELL& a_cell, const RE::TESObjectREFR* a_ignore)
	{
		return [&a_cell, a_ignore](const Point& a_from, const Point& a_to, bool a_onlyFixed) {
			return Look(a_cell, a_ignore, { a_from.x, a_from.y, a_from.z }, { a_to.x, a_to.y, a_to.z }, a_onlyFixed);
		};
	}
}
