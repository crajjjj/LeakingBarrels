#include "Console.h"

#include "Ground.h"

namespace LeakyBarrels::Console
{
	namespace
	{
		constexpr float kHead = 120.0f;   // game units above the feet the floor is looked for from first...
		constexpr float kHill = 600.0f;   // ...then from this high, when the spot is up a slope
		constexpr float kDeepest = 2000.0f;

		// The floor under a spot near the player, to stand a barrel on: the first fixed surface
		// below it. Looked for from head height first, so that a ceiling does not count, then from
		// higher up, for a spot up a slope, where head height is under the ground. a_z when there
		// is none. Not callable from tasklets: the VM runs it on the main thread.
		float FloorUnder(RE::StaticFunctionTag*, float a_x, float a_y, float a_z)
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* cell = player ? player->GetParentCell() : nullptr;
			if (!cell) {
				return a_z;
			}
			const auto cast = Ground::In(*cell, player);
			for (const float above : { kHead, kHill }) {
				if (const auto floor = cast({ a_x, a_y, a_z + above }, { a_x, a_y, a_z - kDeepest }, true)) {
					return floor->point.z;
				}
			}
			return a_z;
		}
	}

	bool Register(RE::BSScript::IVirtualMachine* a_vm)
	{
		a_vm->RegisterFunction("FloorUnder", "LeakyBarrelsTest", FloorUnder);
		return true;
	}
}
