-- wxWidgets, built from source as static libraries.
--
-- Own recipe instead of xrepo's: xrepo carries only the 3.2 series, and on
-- Windows only prebuilt DLLs. Telnetica uses 3.4 (native dark mode on
-- Windows) and links it statically with only the parts it uses, which keeps
-- the app small. macOS, Linux (GTK3) and Windows (MSVC).
package("telnetica-wxwidgets")
    set_homepage("https://www.wxwidgets.org/")
    set_description("Cross-platform GUI library with native controls")
    set_license("wxWindows")

    add_urls("https://github.com/wxWidgets/wxWidgets/releases/download/v$(version)/wxWidgets-$(version).tar.bz2")
    add_versions("3.4.0", "e23668b201f7be4379db70006e307414657a1739300c3720f5915947533031f9")

    add_deps("cmake")

    on_install("macosx", "linux", "windows", function (package)
        local configs = {
            "-DwxBUILD_SHARED=OFF",
            "-DwxBUILD_MONOLITHIC=OFF",
            "-DwxBUILD_TESTS=OFF",
            "-DwxBUILD_SAMPLES=OFF",
            "-DwxBUILD_DEMOS=OFF",
            "-DwxBUILD_BENCHMARKS=OFF",
            "-DwxBUILD_PRECOMP=OFF",
            -- Parts Telnetica does not use.
            "-DwxUSE_WEBVIEW=OFF",
            "-DwxUSE_MEDIACTRL=OFF",
            "-DwxUSE_STC=OFF",
            "-DwxUSE_RICHTEXT=OFF",
            "-DwxUSE_RIBBON=OFF",
            "-DwxUSE_PROPGRID=OFF",
            "-DwxUSE_AUI=OFF",
            "-DwxUSE_OPENGL=OFF",
            "-DwxUSE_XRC=OFF",
            "-DwxUSE_HTML=OFF",
            "-DwxUSE_WXHTML_HELP=OFF",
            "-DwxUSE_WEBREQUEST=OFF",
            "-DwxUSE_SOUND=OFF",
            "-DwxUSE_LIBTIFF=OFF",
            "-DwxUSE_LIBWEBP=OFF",
            -- Image and regex libraries bundled with wx.
            "-DwxUSE_LIBPNG=builtin",
            "-DwxUSE_LIBJPEG=builtin",
            "-DwxUSE_REGEX=builtin",
            "-DwxUSE_NANOSVG=builtin",
        }
        if package:is_plat("macosx") then
            -- zlib and expat come from macOS itself.
            table.insert(configs, "-DwxUSE_ZLIB=sys")
            table.insert(configs, "-DwxUSE_EXPAT=sys")
            table.insert(configs, "-DCMAKE_OSX_DEPLOYMENT_TARGET=15.0")
            table.insert(configs, "-DCMAKE_OSX_ARCHITECTURES=arm64")
        else
            table.insert(configs, "-DwxUSE_ZLIB=builtin")
            table.insert(configs, "-DwxUSE_EXPAT=builtin")
        end
        if package:is_plat("linux") then
            table.insert(configs, "-DwxBUILD_TOOLKIT=gtk3")
            -- Secrets go through libsecret directly when Telnetica needs
            -- them (Phase 2), not through wx.
            table.insert(configs, "-DwxUSE_SECRETSTORE=OFF")
            -- GTK extras Telnetica does not use, each a library wx would
            -- otherwise find and link: notifications, tray icon, printing,
            -- spell checking, GNOME MIME types, private fonts, session
            -- manager detection, UI test simulator, SDL sound, CHM help.
            for _, option in ipairs({"LIBNOTIFY", "APPINDICATOR", "GTKPRINT", "SPELLCHECK",
                                     "LIBGNOMEVFS", "PRIVATE_FONTS", "DETECT_SM", "XTEST",
                                     "UIACTIONSIMULATOR", "LIBSDL", "LIBMSPACK"}) do
                table.insert(configs, "-DwxUSE_" .. option .. "=OFF")
            end
            table.insert(configs, "-DCMAKE_POSITION_INDEPENDENT_CODE=ON")
        end
        if package:is_plat("windows") then
            -- The static C runtime, as the app (see xmake.lua).
            table.insert(configs, "-DwxBUILD_USE_STATIC_RUNTIME=ON")
        end
        table.insert(configs, "-DCMAKE_BUILD_TYPE=Release")
        import("package.tools.cmake").install(package, configs)

        -- Compile and link settings come from the CMake package wx installs:
        -- for each of its libraries it lists the defines, include folders
        -- and the exact system libraries that library was built against.
        -- Starting from the two Telnetica uses (core, which needs base),
        -- only what those reach gets linked.
        -- On Windows it sits one folder deeper, named after compiler and
        -- architecture (lib/cmake/wxWidgets-3.4/vc_x64_lib): found rather
        -- than guessed.
        local exports = os.files(path.join(package:installdir(), "lib", "cmake", "**", "wxWidgetsTargets.cmake"))
        assert(#exports == 1, "expected one wx CMake package, found " .. #exports)
        local cmakedir = path.directory(exports[1])
        local prefix = package:installdir()
        local function expand(value)
            return (value:gsub("%${_IMPORT_PREFIX}", (prefix:gsub("%%", "%%%%"))):gsub("\\%$", "$"))
        end
        -- CMake generator expressions the export may hold, resolved for
        -- the Release build installed here (on Windows the setup.h folder
        -- is mswu$<$<CONFIG:Debug>:d>). Any other stops the install.
        local function forRelease(value)
            local before
            repeat
                before = value
                value = value:gsub("%$<%$<CONFIG:Debug>:[^<>]*>", "")
                value = value:gsub("%$<%$<CONFIG:Release>:([^<>]*)>", "%1")
                value = value:gsub("%$<%$<NOT:%$<CONFIG:Debug>>:([^<>]*)>", "%1")
                value = value:gsub("%$<LINK_ONLY:([^<>]*)>", "%1")
            until value == before
            assert(not value:find("%$<"), "wx's CMake package holds " .. value .. ", which this recipe does not read")
            return value
        end
        local function relative(dir)
            return path.relative(path.normalize(dir), prefix)
        end

        local props = {}
        local targets = io.readfile(path.join(cmakedir, "wxWidgetsTargets.cmake"))
        for name, body in targets:gmatch("set_target_properties%(wx::([%w_]+) PROPERTIES\n(.-)\n%)") do
            local p = {}
            for key, value in body:gmatch('([%u_]+) "([^"]*)"') do
                p[key] = forRelease(expand(value))
            end
            props[name] = p
        end
        local release = io.readfile(path.join(cmakedir, "wxWidgetsTargets-release.cmake"))
        for name, location in release:gmatch('set_target_properties%(wx::([%w_]+) PROPERTIES.-IMPORTED_LOCATION_RELEASE "([^"]+)"') do
            assert(props[name], "wx::" .. name .. " has a location but no properties")
            props[name].location = forRelease(expand(location))
        end

        -- Static libraries must come before the ones they use: a
        -- depth-first walk, then reversed.
        local visited, post = {}, {}
        local syslinks, frameworks = {}, {}
        local function addOnce(list, value)
            if not table.contains(list, value) then
                table.insert(list, value)
            end
        end
        local function systemLibrary(item)
            -- A name (gtk-3, kernel32), a -l flag or a full path to a shared
            -- library or SDK stub (/usr/lib/.../libX11.so, .../libz.tbd).
            if item:startswith("-l") then
                return item:sub(3)
            end
            local name = path.filename(item)
            name = name:gsub("%.so[%.%d]*$", ""):gsub("%.tbd$", ""):gsub("%.dylib$", ""):gsub("%.lib$", "")
            if item:find("[/\\]") then
                name = name:gsub("^lib", "")
            end
            assert(name:match("^[%w_%-%.%+]+$"), "wx's CMake package links " .. item .. ", which this recipe does not read")
            return name
        end
        local function visit(name)
            if visited[name] then
                return
            end
            visited[name] = true
            local p = props[name]
            assert(p, "wx's CMake package has no wx::" .. name)
            for _, item in ipairs((p.INTERFACE_LINK_LIBRARIES or ""):split(";")) do
                if item:startswith("wx::") then
                    visit(item:sub(5))
                elseif item == "Threads::Threads" or item == "-pthread" then
                    if package:is_plat("linux") then
                        addOnce(syslinks, "pthread")
                    end
                elseif item:startswith("-framework ") then
                    addOnce(frameworks, item:sub(12))
                elseif item ~= "" then
                    addOnce(syslinks, systemLibrary(item))
                end
            end
            for _, define in ipairs((p.INTERFACE_COMPILE_DEFINITIONS or ""):split(";")) do
                if define ~= "" then
                    package:add("defines", define)
                end
            end
            for _, dir in ipairs((p.INTERFACE_INCLUDE_DIRECTORIES or ""):split(";")) do
                if dir ~= "" then
                    package:add("includedirs", relative(dir))
                end
            end
            for _, dir in ipairs((p.INTERFACE_LINK_DIRECTORIES or ""):split(";")) do
                -- wx's own folder; system folders are searched anyway.
                if dir:startswith(prefix) then
                    package:add("linkdirs", relative(dir))
                end
            end
            if p.location then
                table.insert(post, p.location)
            end
        end
        visit("wxcore")
        for i = #post, 1, -1 do
            local lib = post[i]
            local name = path.basename(lib)
            if not package:is_plat("windows") then
                name = name:gsub("^lib", "")
            end
            package:add("links", name)
            package:add("linkdirs", relative(path.directory(lib)))
        end
        for _, lib in ipairs(syslinks) do
            package:add("syslinks", lib)
        end
        for _, framework in ipairs(frameworks) do
            package:add("frameworks", framework)
        end
        if package:is_plat("windows") then
            -- wx builds itself with these but keeps them private; the app
            -- must match.
            package:add("defines", "_UNICODE", "UNICODE")
        end
    end)

    on_test(function (package)
        assert(package:check_cxxsnippets({test = [[
            #include <wx/string.h>
            void test() { wxString s = wxString::FromUTF8("ok"); }
        ]]}, {configs = {languages = "c++17"}}))
    end)
package_end()
