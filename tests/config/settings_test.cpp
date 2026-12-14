#include <type_traits>

#include <doctest/doctest.h>

#include "core/config/files.hpp"
#include "core/config/settings.hpp"
#include "support/temp_dir.hpp"

using namespace telnetica::config;

// A problem always says what went wrong: its code cannot be left out.
static_assert(!std::is_default_constructible_v<ConfigProblem>);

TEST_CASE("a missing settings file gives the defaults and no problem") {
  test_support::TempDir dir;
  const auto load = loadSettings(dir / "settings.toml");
  CHECK(load.settings == Settings{});
  CHECK(load.problems.empty());
  CHECK_FALSE(load.broken);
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
  CHECK(load.broken);
  REQUIRE(load.problems.size() == 1);
  CHECK(load.problems[0].file == dir / "settings.toml");
  CHECK(load.problems[0].line == 3);
  CHECK(load.problems[0].code == ProblemCode::Parse);
  CHECK_FALSE(load.problems[0].detail.empty());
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

TEST_CASE("each value of the wrong type is ignored and reported") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "settings.toml",
                          "[appearance]\nsize = \"big\"\n"
                          "[general]\nlocal_echo = \"yes\"\n"
                          "[last]\nhost = \"h\"\nport = \"23\"\n"));
  const auto load = loadSettings(dir / "settings.toml");
  CHECK_FALSE(load.broken);
  CHECK(load.settings.fontSize == kDefaultFontSize);
  CHECK(load.settings.localEcho);
  REQUIRE(load.problems.size() == 3);
  CHECK(load.problems[0].file == dir / "settings.toml");
  CHECK(load.problems[0].line == 2);
  CHECK(load.problems[0].code == ProblemCode::WrongType);
  CHECK(load.problems[0].detail == "appearance.size");
  CHECK(load.problems[0].expected == ValueType::Integer);
  CHECK(load.problems[1].line == 4);
  CHECK(load.problems[1].code == ProblemCode::WrongType);
  CHECK(load.problems[1].detail == "general.local_echo");
  CHECK(load.problems[1].expected == ValueType::Boolean);
  CHECK(load.problems[2].line == 7);
  CHECK(load.problems[2].code == ProblemCode::WrongType);
  CHECK(load.problems[2].detail == "last.port");
  CHECK(load.problems[2].expected == ValueType::Integer);
  CHECK(describe(load.problems[2]).find("last.port") != std::string::npos);
}

TEST_CASE("values of the right type are not reported") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "settings.toml",
                          "[appearance]\nsize = 200\n"
                          "[general]\nlanguage = \"tlh\"\n"));
  CHECK(loadSettings(dir / "settings.toml").problems.empty());
}
