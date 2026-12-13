-- wxWidgets, built from source as static libraries.
--
-- Own recipe instead of xrepo's: xrepo carries only the 3.2 series, and on
-- Windows only prebuilt DLLs. Telnetica uses 3.4 (native dark mode on
-- Windows) and links it statically with only the parts it uses, which keeps
-- the app small. macOS only for now; Linux and Windows join with CI.
package("telnetica-wxwidgets")
    set_homepage("https://www.wxwidgets.org/")
    set_description("Cross-platform GUI library with native controls")
    set_license("wxWindows")

    add_urls("https://github.com/wxWidgets/wxWidgets/releases/download/v$(version)/wxWidgets-$(version).tar.bz2")
    add_versions("3.4.0", "e23668b201f7be4379db70006e307414657a1739300c3720f5915947533031f9")

    add_deps("cmake")

    on_install("macosx", function (package)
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
            -- Image and regex libraries bundled with wx; zlib and expat come
            -- from macOS itself.
            "-DwxUSE_LIBPNG=builtin",
            "-DwxUSE_LIBJPEG=builtin",
            "-DwxUSE_REGEX=builtin",
            "-DwxUSE_NANOSVG=builtin",
            "-DwxUSE_ZLIB=sys",
            "-DwxUSE_EXPAT=sys",
            "-DCMAKE_OSX_DEPLOYMENT_TARGET=15.0",
            "-DCMAKE_OSX_ARCHITECTURES=arm64",
            "-DCMAKE_BUILD_TYPE=Release",
        }
        import("package.tools.cmake").install(package, configs)

        -- Take compile and link flags from wx-config, which knows the exact
        -- static libraries and their order.
        local wxconfig = path.join(package:installdir("bin"), "wx-config")
        local cxxflags = os.iorunv(wxconfig, {"--static", "--cxxflags", "core,base"})
        for _, flag in ipairs(cxxflags:split("%s+")) do
            if flag:startswith("-I") then
                package:add("includedirs", path.relative(flag:sub(3), package:installdir()))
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
            elseif flag:startswith("-l") then
                package:add("links", flag:sub(3))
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
    end)

    on_test(function (package)
        assert(package:check_cxxsnippets({test = [[
            #include <wx/string.h>
            void test() { wxString s = wxString::FromUTF8("ok"); }
        ]]}, {configs = {languages = "c++17"}}))
    end)
package_end()
