-- Telnetica build.
--
--   xmake                                     build the app and its tools
--   xmake build telnetica-tests && xmake run telnetica-tests
--   xmake f -m releasedbg                     optimised, with symbols
--
-- Third-party libraries come from xrepo, except wxWidgets, whose recipe
-- lives in xmake/wxwidgets.lua (it says why there).

set_project("telnetica")
set_version("0.3.0")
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
    -- Beast's templates (the test MUD's WebSocket server) pass the COFF
    -- limit of 65,536 sections per object file.
    add_cxflags("/bigobj")
    -- Windows 10 APIs for Asio; no min/max macros; lean windows.h so
    -- winsock2 and wx agree.
    add_defines("_WIN32_WINNT=0x0A00", "WIN32_LEAN_AND_MEAN", "NOMINMAX")
    -- The static release C runtime in every mode: the executable needs no
    -- Visual C++ Redistributable, and wxWidgets, built in release, links
    -- with it (mixing runtimes does not link).
    set_runtimes("MT")
end

add_requires("doctest 2.5.3")

-- Configuration files. Header-only; MIT.
add_requires("toml++ v3.4.0")

-- libFuzzer targets (LLVM clang only; Apple's clang has no libFuzzer), see
-- fuzz/readme.md:
--   xmake f -m debug --toolchain=clang --fuzz=y && xmake build fuzz-telnet
-- A fuzz configuration builds no GUI, so it needs no wxWidgets.
option("fuzz")
    set_default(false)
    set_showmenu(true)
    set_description("Build the libFuzzer targets")
option_end()

if has_config("fuzz") then
    -- Coverage for everything, so the fuzzer sees into the libraries.
    add_cxflags("-fsanitize=fuzzer-no-link,address,undefined")
    add_ldflags("-fsanitize=address,undefined")
else
    includes("xmake/wxwidgets.lua")
    add_requires("telnetica-wxwidgets 3.4.0")
end

-- MCCP2 and MCCP3 (src/core/net/compression.cpp). zlib-ng's own API
-- (zng_ prefix), so it cannot clash with a system zlib; Zlib licence.
add_requires("zlib-ng 2.3.3", {configs = {zlib_compat = false}})

-- TLS for telnet (src/core/net/tls_transport.cpp); Apache-2.0. On by
-- default; `xmake f --tls=n` builds without it (no TLS choice in the
-- connection form) on a platform where OpenSSL will not build.
option("tls")
    set_default(true)
    set_showmenu(true)
    set_description("Build TLS connections with OpenSSL 3")
option_end()

if has_config("tls") then
    if is_plat("linux") then
        -- The system's (libssl-dev), as with GTK: every current distribution
        -- ships OpenSSL 3 and keeps it patched.
        add_requires("openssl3")
    else
        -- Built from source and linked statically, so the app carries its
        -- own (Windows: needs Perl and NASM, which xrepo fetches).
        add_requires("openssl3 3.6.5", {system = false})
    end
end

-- Linux password store (src/app/secrets/libsecret.cpp): the system's
-- libsecret (libsecret-1-dev), LGPL-2.1+, linked dynamically. Without it the
-- app builds with no password store: characters log in by name only.
if is_plat("linux") and not has_config("fuzz") then
    add_requires("pkgconfig::libsecret-1", {optional = true})
end

-- Asio and Beast (WebSocket, the agents' HTTP server) are header-only.
-- Boost.JSON (the agents' JSON-RPC, src/core/mcp) is a small compiled
-- library: the package installs its headers only when it builds it.
add_requires("boost 1.90.0", {configs = {asio = true, json = true, filesystem = false}})

if is_plat("windows") then
    add_requireconfs("*", {configs = {runtimes = "MT"}})
end

-- AddressSanitizer and UndefinedBehaviorSanitizer for the tests:
--   xmake f -m debug --sanitize=y && xmake build telnetica-tests && xmake run telnetica-tests
option("sanitize")
    set_default(false)
    set_showmenu(true)
    set_description("Build with AddressSanitizer and UndefinedBehaviorSanitizer")
option_end()

if has_config("sanitize") then
    set_policy("build.sanitizer.address", true)
    set_policy("build.sanitizer.undefined", true)
    -- Undefined behaviour stops the run instead of printing and going on.
    add_cxflags("-fno-sanitize-recover=undefined")
    add_ldflags("-fno-sanitize-recover=undefined")
end

-- Windows and Linux: compiled catalogs in <exe dir>/locale/<lang>/LC_MESSAGES,
-- where the app looks first, and the third-party notices beside the
-- executable. Without msgfmt the app runs in English.
function stage_locale()
    after_build(function (target)
        os.cp(path.join(os.projectdir(), "third-party-notices.md"), target:targetdir())
        import("lib.detect.find_tool")
        local msgfmt = find_tool("msgfmt")
        if not msgfmt then
            cprint("${yellow}msgfmt not found: translations not staged")
            return
        end
        for _, po in ipairs(os.files(path.join(os.projectdir(), "locale", "*.po"))) do
            local dir = path.join(target:targetdir(), "locale", path.basename(po), "LC_MESSAGES")
            os.mkdir(dir)
            os.vrunv(msgfmt.program, {"--check", "-o", path.join(dir, "telnetica.mo"), po})
        end
    end)
end

-- macOS application bundle: wraps the binary after each build and signs it
-- ad hoc, enough to run on this Mac. Release signing and notarization come
-- in a later phase.
function mac_bundle(app, exe, bundleId)
    -- Interface translations need GNU gettext: checked before anything is
    -- compiled, so a missing tool or a broken catalog fails the build early.
    before_build(function (target)
        import("lib.detect.find_tool")
        local msgfmt = find_tool("msgfmt")
        if not msgfmt then
            raise("msgfmt not found: install GNU gettext (brew install gettext)")
        end
        for _, po in ipairs(os.files(path.join(os.projectdir(), "locale", "*.po"))) do
            os.vrunv(msgfmt.program, {"--check", "-o", os.nuldev(), po})
        end
        target:data_set("msgfmt", msgfmt.program)
    end)
    after_build(function (target)
        local version = target:version()
        local bundle = path.join(path.directory(target:targetfile()), app .. ".app")
        os.mkdir(path.join(bundle, "Contents", "MacOS"))
        os.mkdir(path.join(bundle, "Contents", "Resources"))
        -- Interface translations: locale/<lang>.po compiled into the bundle,
        -- with wxWidgets' own catalog for the same language when it has one.
        local msgfmt = target:data("msgfmt")
        local resources = path.join(bundle, "Contents", "Resources")
        -- The languages the app speaks: English, the language of the code,
        -- and one per catalog.
        local langs = {"en"}
        local pos = {}
        for _, po in ipairs(os.files(path.join(os.projectdir(), "locale", "*.po"))) do
            local lang = path.basename(po)
            table.insert(langs, lang)
            pos[lang] = po
        end
        -- Catalogs whose .po is gone leave nothing behind.
        local known = {}
        for _, lang in ipairs(langs) do
            known[lang] = true
        end
        for _, dir in ipairs(os.dirs(path.join(resources, "*.lproj"))) do
            if not known[path.basename(dir)] then
                os.rm(dir)
            end
        end
        for _, dir in ipairs(os.dirs(path.join(resources, "locale", "*"))) do
            if not pos[path.filename(dir)] then
                os.rm(dir)
            end
        end
        -- An .lproj folder per language tells macOS which languages the app
        -- speaks, so the system's own menu items and panels follow.
        local wx = target:pkg("telnetica-wxwidgets")
        local localizations = ""
        for _, lang in ipairs(langs) do
            os.mkdir(path.join(resources, lang .. ".lproj"))
            localizations = localizations .. "<string>" .. lang .. "</string>"
            local po = pos[lang]
            if po then
                local dir = path.join(resources, "locale", lang, "LC_MESSAGES")
                os.mkdir(dir)
                os.vrunv(msgfmt, {"--check", "-o", path.join(dir, "telnetica.mo"), po})
                local wxstd = path.join(wx:installdir(), "share", "locale", lang, "LC_MESSAGES", "wxstd-3.4.mo")
                if os.isfile(wxstd) then
                    os.cp(wxstd, dir)
                end
            end
        end
        os.cp(path.join(os.projectdir(), "third-party-notices.md"), resources)
        os.cp(path.join(os.projectdir(), "resources", "icon", "Telnetica.icns"), resources)
        os.cp(target:targetfile(), path.join(bundle, "Contents", "MacOS", exe))
        io.writefile(path.join(bundle, "Contents", "Info.plist"), format([[
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleName</key><string>%s</string>
  <key>CFBundleDisplayName</key><string>%s</string>
  <key>CFBundleIdentifier</key><string>%s</string>
  <key>CFBundleExecutable</key><string>%s</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>%s</string>
  <key>CFBundleVersion</key><string>%s</string>
  <key>CFBundleDevelopmentRegion</key><string>en</string>
  <key>CFBundleLocalizations</key><array>%s</array>
  <key>CFBundleIconFile</key><string>Telnetica</string>
  <key>LSMinimumSystemVersion</key><string>15.0</string>
  <key>NSPrincipalClass</key><string>NSApplication</string>
  <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
]], app, app, bundleId, exe, version, version, localizations))
        os.vrunv("codesign", {"--force", "--sign", "-", bundle})
    end)
end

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
    add_packages("toml++", "zlib-ng")
    if has_config("tls") then
        -- Public: the test MUD's TLS listener uses OpenSSL too.
        add_packages("openssl3", {public = true})
        add_defines("TELNETICA_TLS", {public = true})
        -- The system's trusted roots (src/core/net/trust_store.cpp).
        if is_plat("macosx") then
            add_frameworks("Security", "CoreFoundation", {public = true})
        elseif is_plat("windows") then
            add_syslinks("crypt32", {public = true})
        end
    else
        remove_files("src/core/net/tls_transport.cpp", "src/core/net/trust_store.cpp")
        if is_plat("windows") then
            add_syslinks("bcrypt", {public = true})  -- the agents' token (src/core/mcp/token.cpp)
        end
    end
    on_load(function (target)
        target:add("includedirs", path.join(target:autogendir(), "generated"))
    end)
    before_build(function (target)
        local generator = target:dep("gen-encodings"):targetfile()
        local output = path.join(target:autogendir(), "generated")
        os.mkdir(output)
        os.vrunv(generator, {path.join(os.projectdir(), "data", "encodings"), output})
    end)

-- The test MUD as a library, so the integration tests can run it in-process.
target("telnetica-testmud-lib")
    set_kind("static")
    set_default(false)
    add_files("src/testmud/server.cpp", "src/testmud/connection.cpp",
              "src/testmud/websocket_server.cpp")
    if has_config("tls") then
        add_files("src/testmud/tls_server.cpp")
    end
    add_deps("telnetica-core")

target("telnetica-testmud")
    set_kind("binary")
    add_files("src/testmud/main.cpp")
    add_deps("telnetica-testmud-lib")

target("telnetica-tests")
    set_kind("binary")
    set_default(false)
    add_deps("telnetica-core", "telnetica-testmud-lib")
    add_files("tests/**.cpp", "tools/docs-data/tables.cpp")
    add_includedirs("src", "tests", "tools")
    add_packages("doctest", "toml++")
    -- doctest's own forward declarations of std types break with MSVC's
    -- string_view; the real headers instead.
    add_defines("DOCTEST_CONFIG_USE_STD_HEADERS")
    -- Forward slashes: in a string literal, a Windows path's backslashes
    -- would be read as escapes.
    on_load(function (target)
        target:add("defines", 'TELNETICA_SOURCE_DIR="' .. path.unix(os.projectdir()) .. '"')
    end)
    set_rundir("$(projectdir)")
    if is_plat("macosx") then
        add_syslinks("iconv")  -- test oracle only; glibc has iconv built in
    end

-- Expands generated tables in a staged copy of docs/content
-- (tools/build-docs.sh runs it before the site generator).
target("telnetica-docs-data")
    set_kind("binary")
    set_default(false)
    add_deps("telnetica-core")
    add_files("tools/docs-data/main.cpp", "tools/docs-data/tables.cpp")
    add_includedirs("src", "tools")

if not has_config("fuzz") then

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
        add_frameworks("Cocoa", "QuartzCore")
    else
        add_files("src/app/platform_other.cpp")
    end

-- The application.
target("telnetica")
    set_kind("binary")
    add_files("src/app/*.cpp", "src/app/secrets/*.cpp")
    add_includedirs("src")
    add_deps("telnetica-core")
    add_packages("telnetica-wxwidgets")
    on_load(function (target)
        target:add("defines", 'TELNETICA_VERSION="' .. target:version() .. '"')
    end)
    set_rundir("$(projectdir)")
    if is_plat("macosx") then
        remove_files("src/app/platform_other.cpp")
        add_files("src/app/mac/*.mm")
        add_mxflags("-fobjc-arc")
        -- Security and CoreFoundation: the keychain.
        add_frameworks("Cocoa", "QuartzCore", "Security", "CoreFoundation")
        mac_bundle("Telnetica", "telnetica", "org.maldorne.telnetica")
    else
        stage_locale()
    end
    if is_plat("linux") then
        add_packages("pkgconfig::libsecret-1")
        on_config(function (target)
            if target:pkg("pkgconfig::libsecret-1") then
                target:add("defines", "TELNETICA_LIBSECRET")
            end
        end)
        -- The window icons, built into the binary (src/app/app_icon.cpp).
        add_files("resources/icon/window-*.png")
    end
    -- The icons built into the binary (src/app/app_icon.cpp): the window
    -- icons on Linux, and the start screen's on every platform.
    add_rules("utils.bin2c", {extensions = {".png", ".svg"}})
    if is_plat("macosx") then
        add_files("resources/icon/telnetica-macos-light.svg",
                  "resources/icon/telnetica-macos-dark.svg")
    else
        add_files("resources/icon/telnetica-light.svg",
                  "resources/icon/telnetica-dark.svg")
    end
    if is_plat("windows") then
        add_files("src/app/windows/telnetica.rc")
        add_syslinks("advapi32")  -- Credential Manager
        -- A window app: wxIMPLEMENT_APP provides WinMain.
        add_ldflags("/SUBSYSTEM:WINDOWS", {force = true})
    end

end

if has_config("fuzz") then
    for _, name in ipairs({"telnet", "mccp", "utf8", "single_byte", "cjk", "ansi", "releases"}) do
        target("fuzz-" .. name:gsub("_", "-"))
            set_kind("binary")
            set_default(false)
            add_files("fuzz/" .. name .. "_fuzz.cpp")
            add_deps("telnetica-core")
            -- Forced: xmake's flag check links without a fuzz entry point
            -- and would drop it.
            add_ldflags("-fsanitize=fuzzer", {force = true})
    end
end
