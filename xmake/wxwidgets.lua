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
            table.insert(configs, "-DCMAKE_POSITION_INDEPENDENT_CODE=ON")
        end
        if package:is_plat("windows") then
            table.insert(configs, "-DwxBUILD_USE_STATIC_RUNTIME=OFF")
        end
        table.insert(configs, "-DCMAKE_BUILD_TYPE=Release")
        import("package.tools.cmake").install(package, configs)
        if package:is_plat("windows") then
            -- MSVC builds install no wx-config: libraries and defines by
            -- hand. The library folder is named after compiler and
            -- architecture (vc_x64_lib, vc_arm64_lib), which depend on the
            -- CMake generator: found rather than guessed.
            local found = os.dirs(path.join(package:installdir(), "lib", "*_lib"))
            assert(#found == 1, "expected one wx library folder, found " .. #found)
            local libdir = path.relative(found[1], package:installdir())
            package:add("includedirs", "include", path.join(libdir, "mswu"))
            package:add("defines", "__WXMSW__", "_UNICODE", "UNICODE")
            package:add("linkdirs", libdir)
            -- Order does not matter to the MSVC linker.
            for _, lib in ipairs(os.files(path.join(found[1], "*.lib"))) do
                package:add("links", path.basename(lib))
            end
            package:add("syslinks", "kernel32", "user32", "gdi32", "gdiplus", "msimg32",
                        "comdlg32", "winspool", "winmm", "shell32", "shlwapi", "comctl32",
                        "ole32", "oleaut32", "uuid", "rpcrt4", "advapi32", "version",
                        "ws2_32", "wininet", "oleacc", "uxtheme", "dwmapi", "imm32")
            return
        end

        -- Take compile and link flags from wx-config, which knows the exact
        -- static libraries and their order.
        local wxconfig = path.join(package:installdir("bin"), "wx-config")
        local cxxflags = os.iorunv(wxconfig, {"--static", "--cxxflags", "core,base"})
        for _, flag in ipairs(cxxflags:split("%s+")) do
            if flag:startswith("-I") then
                -- Only wx's own folders; system ones are searched anyway.
                local dir = flag:sub(3)
                if dir:startswith(package:installdir()) then
                    package:add("includedirs", path.relative(dir, package:installdir()))
                end
            elseif flag:startswith("-D") then
                package:add("defines", flag:sub(3))
            end
        end
        local libs = os.iorunv(wxconfig, {"--static", "--libs", "core,base"})
        local words = libs:split("%s+")
        local i = 1
        while i <= #words do
            local flag = words[i]
            if flag == "-framework" then
                package:add("frameworks", words[i + 1])
                i = i + 1
            elseif flag == "-pthread" then
                package:add("syslinks", "pthread")
            elseif flag:startswith("-L") then
                -- wx's own folder; system folders are searched anyway.
                local dir = flag:sub(3)
                if dir:startswith(package:installdir()) then
                    package:add("linkdirs", path.relative(dir, package:installdir()))
                end
            elseif flag:startswith("-l") then
                -- System libraries (GTK, X11 on Linux; iconv, z on macOS),
                -- linked after wx's own.
                package:add("syslinks", flag:sub(3))
            elseif flag:endswith(".a") then
                local name = path.basename(flag):gsub("^lib", "")
                package:add("links", name)
                package:add("linkdirs", path.relative(path.directory(flag), package:installdir()))
            elseif flag:endswith(".tbd") then
                -- System libraries (zlib, iconv) come as SDK stub paths.
                package:add("syslinks", (path.basename(flag):gsub("^lib", "")))
            end
            i = i + 1
        end
        if package:is_plat("linux") then
            -- The wx-config CMake writes leaves out the libraries wx's GTK
            -- port finds beside GTK itself (build/cmake/init.cmake): take
            -- each one pkg-config knows, since wx found it the same way.
            -- The linker drops any the app does not use.
            local optional = {"pangoft2", "fontconfig", "x11", "xtst", "xkbcommon",
                              "sm", "ice", "gtk+-unix-print-3.0", "libnotify", "cairo",
                              "liblzma", "libcurl", "gspell-1", "libmspack",
                              "ayatana-appindicator3-0.1", "sdl2"}
            for _, pkg in ipairs(optional) do
                local ok = try { function ()
                    os.vrunv("pkg-config", {"--exists", pkg})
                    return true
                end }
                if ok then
                    for _, flag in ipairs(os.iorunv("pkg-config", {"--libs", pkg}):split("%s+")) do
                        if flag:startswith("-l") then
                            package:add("syslinks", flag:sub(3))
                        end
                    end
                end
            end
        end
    end)

    on_test(function (package)
        assert(package:check_cxxsnippets({test = [[
            #include <wx/string.h>
            void test() { wxString s = wxString::FromUTF8("ok"); }
        ]]}, {configs = {languages = "c++17"}}))
    end)
package_end()
