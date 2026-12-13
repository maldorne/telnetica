-- Telnetica build.
--
--   xmake                                     build the app and its tools
--   xmake build telnetica-tests && xmake run telnetica-tests
--   xmake f -m releasedbg                     optimised, with symbols
--
-- Third-party libraries come from xrepo, except wxWidgets, whose recipe
-- lives in xmake/wxwidgets.lua (it says why there).

set_project("telnetica")
set_version("0.1.0")
set_xmakever("3.0.0")

set_languages("cxx23")
set_warnings("all", "extra")
set_symbols("debug")

-- No compiler cache: it grows without bound and an incremental build does
-- not need it.
set_policy("build.ccache", false)

add_rules("plugin.compile_commands.autoupdate", {outputdir = ".", lsp = "clangd"})

-- debug (-O0) to step through, releasedbg to judge speed, release to ship.
add_rules("mode.debug", "mode.releasedbg", "mode.release")
set_defaultmode("debug")

if is_plat("macosx") then
    add_cxflags("-mmacosx-version-min=15.0")
    add_mxflags("-mmacosx-version-min=15.0")
    add_ldflags("-mmacosx-version-min=15.0")
end
if is_plat("windows") then
    add_cxflags("/utf-8")
end

add_requires("doctest 2.5.3")

includes("xmake/wxwidgets.lua")
add_requires("telnetica-wxwidgets 3.4.0")

-- Asio only; header-only, nothing of Boost is linked.
add_requires("boost 1.90.0", {configs = {asio = true, filesystem = false}})

-- The telnet library: no dependency on anything else in the project, so it
-- can move to its own repository once its API settles.
target("telnet")
    set_kind("static")
    add_files("src/telnet/*.cpp")
    add_includedirs("src", {public = true})

-- Turns data/encodings into tables compiled into telnetica-core.
target("gen-encodings")
    set_kind("binary")
    set_default(false)
    add_files("tools/gen-encodings/main.cpp")
    -- Dependents run this binary in before_build, so it must be linked
    -- before any of them starts (the policy is read from the dependency).
    set_policy("build.fence", true)

-- Everything that is not user interface: no wxWidgets here, ever.
target("telnetica-core")
    set_kind("static")
    add_deps("telnet", "gen-encodings")
    add_files("src/core/**.cpp")
    add_includedirs("src", {public = true})
    add_packages("boost", {public = true})
    on_load(function (target)
        target:add("includedirs", path.join(target:autogendir(), "generated"))
    end)
    before_build(function (target)
        local generator = target:dep("gen-encodings"):targetfile()
        local output = path.join(target:autogendir(), "generated", "encoding_tables.inc")
        os.mkdir(path.directory(output))
        os.vrunv(generator, {path.join(os.projectdir(), "data", "encodings"), output})
    end)

-- The test MUD as a library, so the integration tests can run it in-process.
target("telnetica-testmud-lib")
    set_kind("static")
    set_default(false)
    add_files("src/testmud/server.cpp", "src/testmud/connection.cpp")
    add_deps("telnetica-core")

target("telnetica-testmud")
    set_kind("binary")
    add_files("src/testmud/main.cpp")
    add_deps("telnetica-testmud-lib")

target("telnetica-tests")
    set_kind("binary")
    set_default(false)
    add_deps("telnetica-core", "telnetica-testmud-lib")
    add_files("tests/**.cpp")
    add_includedirs("src", "tests")
    add_packages("doctest")
    add_defines('TELNETICA_SOURCE_DIR="$(projectdir)"')
    set_rundir("$(projectdir)")

-- VoiceOver spike, kept for checking accessibility changes by hand.
target("a11y-spike")
    set_kind("binary")
    set_default(false)
    add_files("tools/a11y-spike/main.cpp")
    add_includedirs("src")
    add_packages("telnetica-wxwidgets")
    if is_plat("macosx") then
        add_files("src/app/mac/platform.mm")
        add_mxflags("-fobjc-arc")
        add_frameworks("Cocoa")
    else
        add_files("src/app/platform_other.cpp")
    end
