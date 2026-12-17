-- Telnetica's documentation site generator, its own project so building
-- the site needs only md4c (no GUI libraries):
--   xmake build -P docs/tool -y telnetica-docs
--   xmake run -P docs/tool telnetica-docs --check
--   xmake build -P docs/tool -y telnetica-docs-tests && xmake run -P docs/tool telnetica-docs-tests
-- Adapted from the okinawa engine's generator.
set_project("telnetica-docs")
set_languages("cxx23")
set_warnings("all", "extra")
set_policy("build.ccache", false)
add_rules("mode.debug", "mode.release")
set_defaultmode("release")

add_requires("md4c 2024.02.25")  -- md4c 0.5.2; MIT
add_requires("doctest 2.5.3")    -- tests only

-- Run from the repository root, where the default docs/ paths resolve.
local repo_root = path.join(os.scriptdir(), "..", "..")

target("telnetica-docs")
    set_kind("binary")
    add_files("main.cpp", "docsgen.cpp")
    add_packages("md4c")
    set_rundir(repo_root)

target("telnetica-docs-tests")
    set_kind("binary")
    set_default(false)
    add_files("docsgen_test.cpp", "docsgen.cpp")
    add_packages("doctest", "md4c")
    set_rundir(repo_root)
