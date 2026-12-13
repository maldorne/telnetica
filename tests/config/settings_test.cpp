#include <doctest/doctest.h>

#include "core/config/files.hpp"
#include "core/config/settings.hpp"
#include "support/temp_dir.hpp"

using namespace telnetica::config;

TEST_CASE("a missing settings file gives the defaults and no problem") {
  test_support::TempDir dir;
  const auto load = loadSettings(dir / "settings.toml");
  CHECK(load.settings == Settings{});
  CHECK_FALSE(load.problem);
}

TEST_CASE("settings survive a save and a load") {
  test_support::TempDir dir;
  Settings s;
  s.preset          = "paper";
  s.fontFamily      = "Menlo";
  s.fontSize        = 15;
  s.language        = "es";
  s.localEcho       = false;
  s.announceLines   = false;
  s.scrollbackLines = 5000;
  s.defaultEncoding = "iso-8859-1";
  s.last = LastConnection{"maldorne", "mud.maldorne.org", 4000, "iso-8859-1"};
  REQUIRE(writeFileAtomic(dir / "settings.toml", formatSettings(s)));
  CHECK(loadSettings(dir / "settings.toml").settings == s);
}

TEST_CASE("a broken settings file reports its line and gives the defaults") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "settings.toml",
                          "[appearance]\npreset = \"paper\"\nsize = = 3\n"));
  const auto load = loadSettings(dir / "settings.toml");
  CHECK(load.settings == Settings{});
  REQUIRE(load.problem);
  CHECK(load.problem->file == dir / "settings.toml");
  CHECK(load.problem->line == 3);
  CHECK_FALSE(load.problem->message.empty());
}

TEST_CASE("out-of-range values are clamped and wrong ones ignored") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "settings.toml",
                          "[appearance]\nsize = 200\n"
                          "[general]\nscrollback_lines = 10\n"
                          "local_echo = \"yes\"\nlanguage = \"tlh\"\n"
                          "default_encoding = \"nope\"\n"));
  const auto s = loadSettings(dir / "settings.toml").settings;
  CHECK(s.fontSize == kMaxFontSize);
  CHECK(s.scrollbackLines == kMinScrollback);
  CHECK(s.localEcho);
  CHECK(s.language.empty());
  CHECK(s.defaultEncoding == "utf-8");
}

TEST_CASE("encodings are stored by their canonical id") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "settings.toml",
                          "[general]\ndefault_encoding = \"Latin1\"\n"));
  CHECK(loadSettings(dir / "settings.toml").settings.defaultEncoding ==
        "iso-8859-1");
}

TEST_CASE("a last connection needs a host and a valid port") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "a.toml", "[last]\nhost = \"\"\nport = 23\n"));
  CHECK_FALSE(loadSettings(dir / "a.toml").settings.last);
  REQUIRE(writeFileAtomic(dir / "b.toml", "[last]\nhost = \"h\"\nport = 0\n"));
  CHECK_FALSE(loadSettings(dir / "b.toml").settings.last);
}
