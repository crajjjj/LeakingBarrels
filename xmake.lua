set_xmakever("3.0.0")  -- the commonlibsse-ng submodule requires 3.0

PROJECT_NAME = "LeakyBarrels"
PROJECT_VERSION = "0.0.3"
PROJECT_AUTHOR = "crajjjj"

set_project(PROJECT_NAME)
set_version(PROJECT_VERSION)
set_languages("cxx23")
set_license("gplv3")
set_warnings("allextra")

-- The one hook is a vtable slot, no code is patched: CommonLib's patch-site diagnostics
-- (and the MinHook code they bring) stay out of the DLL.
set_config("skse_patch_safety", false)
includes("lib/commonlibsse-ng")

add_requires("toml++")
set_policy("package.requires_lock", true)

add_rules("mode.debug", "mode.release")

if is_mode("debug") then
    add_defines("DEBUG")
    set_optimize("none")
    set_runtimes("MTd")
elseif is_mode("release") then
    add_defines("NDEBUG")
    set_optimize("fastest")
    set_symbols("debug")
    set_runtimes("MT")
end

add_defines("_SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING")
add_defines("NOMINMAX")  -- CommonLib headers pull in Windows.h

-- CommonLib's plugin rule installs every build into XSE_TES5_MODS_PATH\<target>, a live
-- mod list. Nothing gets installed from here: dist\ is the only way out.
rule("no_auto_install")
    on_config(function (target)
        target:set("installfiles", nil)
        target:set("installdir", path.join(os.projectdir(), "build", "install", target:name()))
    end)
rule_end()

target(PROJECT_NAME)
    set_kind("shared")
    add_deps("commonlibsse-ng")
    add_rules("commonlibsse-ng.plugin", {
        name = PROJECT_NAME,
        author = PROJECT_AUTHOR,
        description = "Barrels leak where an arrow hits them. Needs PourFX."
    })
    add_rules("no_auto_install")
    add_packages("toml++")

    add_files("src/**.cpp")
    add_headerfiles("src/**.h", "include/**.h")
    add_includedirs("src", "include")
    set_pcxxheader("src/PCH.h")
    add_cxxflags("cl::/diagnostics:caret", "cl::/wd4200", "cl::/wd4201", "cl::/Zc:preprocessor", "cl::/utf-8")
    if is_mode("debug") then
        add_cxxflags("cl::/bigobj")
    end

    after_build(function (target)
        local plugins = path.join(os.projectdir(), "dist", "SKSE", "Plugins")
        os.mkdir(plugins)
        os.cp(target:targetfile(), plugins)
    end)
target_end()

-- xmake build papyrus: the scripts and Release\LeakyBarrels-<version>.zip, through Pyro
-- (scripts\pyro.lua; overrides: PYRO_EXE, SKYRIM_GAME_PATH)
target("papyrus")
    set_kind("phony")
    set_default(false)
    on_build(function (target)
        import("scripts.pyro")
        pyro()
    end)
target_end()

-- xmake build release: the same after building the DLL
target("release")
    set_kind("phony")
    set_default(false)
    add_deps(PROJECT_NAME)
    on_build(function (target)
        import("scripts.pyro")
        pyro()
    end)
target_end()

-- The tests of the liquid level, of where a pool may lie and of the shipped settings, no game
-- needed: xmake build leveltest && xmake run leveltest
target("leveltest")
    set_kind("binary")
    set_default(false)
    add_files("test/main.cpp", "src/Level.cpp", "src/Spot.cpp", "src/Kinds.cpp", "src/Settings.cpp")
    add_includedirs("src", "test")
    add_packages("toml++")
    add_forceincludes("NoGame.h")  -- in place of src/PCH.h
    set_rundir("$(projectdir)")
target_end()
