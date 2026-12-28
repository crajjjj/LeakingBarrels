#include "Hooks.h"

#include "Leaks.h"

namespace LeakyBarrels::Hooks
{
	namespace
	{
		// ArrowProjectile::AddImpact, read from SkyrimSE.exe 1.7.104. CommonLib declares it
		// void with a uint32 at the end; it returns the impact it made (null when the hit does
		// not count), which the caller uses, and the last argument is a bool.
		struct AddImpact
		{
			static RE::Projectile::ImpactData* thunk(RE::ArrowProjectile* a_this, RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_location,
				const RE::NiPoint3& a_against, RE::hkpCollidable* a_collidable, std::int32_t a_shapeKey, bool a_arg7)
			{
				auto* impact = func(a_this, a_ref, a_location, a_against, a_collidable, a_shapeKey, a_arg7);
				if (impact && a_ref && !a_ref->IsActor()) {
					// out of the projectile update, which may hold the physics world
					if (auto* tasks = SKSE::GetTaskInterface()) {
						tasks->AddTask([hit = Leaks::Hit{ a_ref->GetHandle(), a_location, a_against }]() {
							try {
								Leaks::Open(hit);
							} catch (const std::exception& error) {
								logger::error("a hit failed: {}", error.what());
							}
						});
					}
				}
				return impact;
			}

			static inline REL::Relocation<decltype(thunk)> func;
		};

		// Mods that let you fill bottles at a barrel make it a Flora form. Below the tap it
		// answers as the game does for a harvested one: no prompt, nothing to take. The first
		// argument of GetActivateText is the reference looked at, not the activator as
		// CommonLib has it (SkyrimSE.exe 1.7.104 tests its harvested flag).
		struct Activate
		{
			static bool thunk(RE::TESFlora* a_this, RE::TESObjectREFR* a_target, RE::TESObjectREFR* a_activator, std::uint8_t a_arg3, RE::TESBoundObject* a_object, std::int32_t a_count)
			{
				if (a_target && Leaks::IsBelowTap(*a_target)) {
					return false;
				}
				return func(a_this, a_target, a_activator, a_arg3, a_object, a_count);
			}

			static inline REL::Relocation<decltype(thunk)> func;
		};

		struct GetActivateText
		{
			static bool thunk(RE::TESFlora* a_this, RE::TESObjectREFR* a_target, RE::BSString& a_text)
			{
				if (a_target && Leaks::IsBelowTap(*a_target)) {
					return false;
				}
				return func(a_this, a_target, a_text);
			}

			static inline REL::Relocation<decltype(thunk)> func;
		};
	}

	void Install()
	{
		REL::Relocation<std::uintptr_t> vtable{ RE::VTABLE_ArrowProjectile[0] };
		AddImpact::func = vtable.write_vfunc(REL::Module::IsVR() ? 0xBE : 0xBD, AddImpact::thunk);
		REL::Relocation<std::uintptr_t> flora{ RE::VTABLE_TESFlora[0] };
		Activate::func = flora.write_vfunc(0x37, Activate::thunk);
		GetActivateText::func = flora.write_vfunc(0x4C, GetActivateText::thunk);
		logger::info("arrow and flora hooks installed");
	}
}
