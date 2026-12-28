#pragma once

#include "Spot.h"

namespace LeakyBarrels::Ground
{
	// Looks for what is in the way inside a cell; a_ignore is not there for it. Water counts
	// as a surface nothing can lie on. Only valid while the cell and a_ignore are.
	Cast In(RE::TESObjectCELL& a_cell, const RE::TESObjectREFR* a_ignore);
}
