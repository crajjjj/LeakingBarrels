#pragma once

namespace LeakyBarrels::Clock
{
	// Looks after leaks and pools a few times a second, as an SKSE task and not while the
	// game is paused, until neither needs it. Call it when there is something new.
	void Start();
}
