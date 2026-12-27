# Leaky Barrels (prototype)

Shoot a barrel with an arrow or a bolt and it leaks where you hit it: mead barrels, the blood
barrels of Castle Volkihar, large rain barrels, brewing vats and the giant barrels of Sovngarde. The lower the
hole, the harder and longer it runs. A barrel runs down to its lowest hole: an arrow above
the liquid does nothing, one farther down lets out what is left above it, and two open holes
share it. Loading a save fills every barrel again.

With a mod that lets you fill bottles at mead barrels (Dynamic Things Alternative does), that
stops once the liquid has leaked to below the tap.

Needs SKSE, Address Library and [PourFX](https://github.com/crajjjj/PourFX).

## Try it

`barrel place` in the console puts a mead barrel in front of you; close the console and
shoot it. `barrel place 300 60 90` is 300 units away, 60 above your feet, turned by 90
degrees. `barrel put rain` places another kind: `mead`, `blood`, `rain`, `bloodrain`, `vat` or
`sovngarde`, then distance, height and turn as above. `barrel bow` gives you a hunting bow and 50 iron arrows. The commands need
[ConsoleUtil Extended](https://www.nexusmods.com/skyrimspecialedition/mods/133569).
Placed barrels stay in the save: click one in the console, then `disable` and
`markfordelete` to get rid of it.

## Settings

Settings, and the list of meshes that leak: `SKSE\Plugins\LeakyBarrels.toml`. Load a save
to read them again. `LeakyBarrels.log` in the SKSE log folder has a line for every hit.

Not in yet: melee weapons, spells, levels kept in the save, filling a bottle at the leak.

## Build

    git submodule update --init --recursive
    xmake f -m release
    xmake build leveltest && xmake run leveltest    # the liquid level, no game needed
    xmake build release        # DLL, scripts, Release\LeakyBarrels-<version>.zip

GPL-3.0. The ray cast in `src/Leaks.cpp` follows OStrands by LeonVanWinkle (Saint), GPL-3.0.
