# Leaky Barrels

<p align="center">
  <a href="https://github.com/crajjjj/LeakingBarrels/releases/latest"><img src="https://img.shields.io/github/v/release/crajjjj/LeakingBarrels?label=release" alt="Latest release"></a>
  <img src="https://img.shields.io/badge/Skyrim-SE%2FAE%2FVR-orange" alt="Skyrim SE/AE/VR">
  <img src="https://img.shields.io/badge/plugin-SKSE%20(CommonLibSSE--NG)-8A2BE2" alt="SKSE plugin">
  <a href="https://github.com/crajjjj/PourFX"><img src="https://img.shields.io/badge/needs-PourFX%200.1.1%2B-1f6feb" alt="Needs PourFX 0.1.1+"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--3.0-blue" alt="License: GPL-3.0"></a>
</p>

Shoot a barrel with an arrow or a bolt and it leaks where you hit it: mead barrels, the blood
barrels of Castle Volkihar, large rain barrels, brewing vats, oil barrels and the giant barrels of Sovngarde. The lower the
hole, the harder and longer it runs. A barrel runs down to its lowest hole: an arrow above
the liquid does nothing, one farther down lets out what is left above it, and two open holes
share it. Up to four run at once; a fifth closes the highest. All barrels together run eight at
most (`max_streams` in the settings, no more than PourFX's `max_pours`): one more closes the
highest hole of the barrel with the most, and what was above it stays in. Loading a save fills
every barrel again.

With a mod that lets you fill bottles at mead barrels (Dynamic Things Alternative does), that
stops once the liquid has leaked to below the tap.

Once an oil barrel has let out about a litre, a pool of oil lies under the leak, like the ones in tombs. Fire
and lightning light it. It needs a level floor, so there is none on stairs, slopes or rough
ground. An unlit pool dries up after five minutes, or when you leave. On the landscape it lies
3 units higher (`[pool.lifts]` in the settings), as PourFX's puddles do there.

Barrels of other mods leak as well, if the name shown in the game ("Wine Barrel") or the name
of their mesh tells what is in them. Ordinary barrels, mostly containers with food or other loot, stay dry;
`plain` in the settings changes that.

Needs SKSE, Address Library and [PourFX](https://github.com/crajjjj/PourFX), 0.1.1 or newer for the oil.
With PourFX 0.3.0 or newer the holes of a barrel share their puddles, and a barrel that gets
another hole keeps the puddles it has; older ones lay a new set over the old each time.

## Try it

`barrel place` in the console puts a mead barrel in front of you; close the console and
shoot it. `barrel place 300 60 90` is 300 units away, 60 above the ground there, turned by 90
degrees. `barrel put rain` places another kind: `mead`, `blood`, `rain`, `bloodrain`, `vat`,
`sovngarde`, `oil`, `cask`, `named` (an ordinary barrel called "Mead Barrel"), `plain` (stays dry), or `wine`
and `keg` from Beyond Skyrim: Bruma, then distance, height and turn as above. `barrel bow` gives you a hunting bow and 50 iron arrows. The commands need
[ConsoleUtil Extended](https://www.nexusmods.com/skyrimspecialedition/mods/133569).
Placed barrels stay in the save: click one in the console, then `disable` and
`markfordelete` to get rid of it.

## Settings

Settings, the words and meshes other barrels are told by, and the list of meshes set by hand:
`SKSE\Plugins\LeakyBarrels.toml`. Load a save
to read them again. `LeakyBarrels.log` in the SKSE log folder has a line for every hit.

Not in yet: melee weapons, spells, levels kept in the save, filling a bottle at the leak.

## Build

    git submodule update --init --recursive
    xmake f -m release
    xmake build leveltest && xmake run leveltest    # the liquid level, the pools and the shipped settings, no game needed
    xmake build release        # DLL, scripts, Release\LeakyBarrels-<version>.zip

## License

LeakyBarrels, Copyright (C) 2026 crajjjj. Source code: https://github.com/crajjjj/LeakingBarrels

LeakyBarrels is free software: you can redistribute it and/or modify it under the terms
of the GNU General Public License, version 3, as published by the Free Software
Foundation. It is distributed in the hope that it will be useful, but WITHOUT ANY
WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A
PARTICULAR PURPOSE. The full license is in LICENSE (LeakyBarrels-LICENSE.txt in the mod
archive).

The ray casts in `src/Leaks.cpp` and `src/Ground.cpp` follow OStrands by LeonVanWinkle
(Saint), GPL-3.0. The DLL links CommonLibSSE-NG (GPL-3.0-or-later, with a modding and a
linking exception), spdlog (MIT), rapidcsv (BSD 3-Clause) and toml++ (MIT). NOTICE.txt
(LeakyBarrels-NOTICE.txt in the mod archive) names them and carries their license texts.
