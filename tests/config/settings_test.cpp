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
  s.logSessions     = true;
  s.agentsEnabled     = true;
  s.agentPort         = 5200;
  s.agentsNoticeShown = true;
  s.checkUpdates      = false;
  s.last = LastConnection{"maldorne", "mud.maldorne.org", 4000, "iso-8859-1",
                          telnetica::TransportKind::Tls};
  s.last->character = "Zoe";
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
                          "default_encoding = \"nope\"\n"
                          "[logging]\nevery_session = \"always\"\n"
                          "[agents]\nenabled = \"yes\"\nport = 80\n"));
  const auto s = loadSettings(dir / "settings.toml").settings;
  CHECK_FALSE(s.logSessions);
  CHECK_FALSE(s.agentsEnabled);
  CHECK(s.agentPort == kMinAgentPort);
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

// Whether `text` sets `key` to the string `word`, in either TOML quoting.
static bool setsString(const std::string &text, const std::string &key,
                       const std::string &word) {
  return text.find(key + " = \"" + word + "\"") != std::string::npos ||
         text.find(key + " = '" + word + "'") != std::string::npos;
}

TEST_CASE("contrast follows the system unless set") {
  CHECK(Settings{}.contrast == Contrast::System);
  CHECK(contrastIncreased(Contrast::System, true));
  CHECK_FALSE(contrastIncreased(Contrast::System, false));
  CHECK(contrastIncreased(Contrast::On, false));
  CHECK(contrastIncreased(Contrast::On, true));
  CHECK_FALSE(contrastIncreased(Contrast::Off, true));
  CHECK_FALSE(contrastIncreased(Contrast::Off, false));
}

TEST_CASE("each contrast value survives a save and a load") {
  test_support::TempDir dir;
  for (const auto contrast : {Contrast::System, Contrast::On, Contrast::Off}) {
    Settings s;
    s.preset   = "sepia";
    s.contrast = contrast;
    REQUIRE(writeFileAtomic(dir / "settings.toml", formatSettings(s)));
    const auto load = loadSettings(dir / "settings.toml");
    CHECK(load.problems.empty());
    CHECK(load.settings == s);
  }
}

TEST_CASE("contrast is stored as a word under accessibility") {
  Settings s;
  s.contrast = Contrast::On;
  CHECK(setsString(formatSettings(s), "contrast", "on"));
  s.contrast = Contrast::Off;
  CHECK(setsString(formatSettings(s), "contrast", "off"));
  s.contrast = Contrast::System;
  CHECK(setsString(formatSettings(s), "contrast", "system"));
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "settings.toml", "[accessibility]\ncontrast = \"off\"\n"));
  CHECK(loadSettings(dir / "settings.toml").settings.contrast == Contrast::Off);
}

TEST_CASE("an unknown contrast value is reported and follows the system") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "settings.toml",
                          "[appearance]\npreset = \"paper\"\n"
                          "[accessibility]\ncontrast = \"max\"\n"));
  const auto load = loadSettings(dir / "settings.toml");
  CHECK_FALSE(load.broken);
  CHECK(load.settings.contrast == Contrast::System);
  CHECK(load.settings.preset == "paper");
  REQUIRE(load.problems.size() == 1);
  CHECK(load.problems[0].file == dir / "settings.toml");
  CHECK(load.problems[0].line == 4);
  CHECK(load.problems[0].code == ProblemCode::BadValue);
  CHECK(load.problems[0].detail == "accessibility.contrast");
  CHECK(describe(load.problems[0]).find("accessibility.contrast") != std::string::npos);
}

TEST_CASE("a contrast value of the wrong type is reported and follows the system") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "settings.toml", "[accessibility]\ncontrast = true\n"));
  const auto load = loadSettings(dir / "settings.toml");
  CHECK(load.settings.contrast == Contrast::System);
  REQUIRE(load.problems.size() == 1);
  CHECK(load.problems[0].code == ProblemCode::WrongType);
  CHECK(load.problems[0].detail == "accessibility.contrast");
}

TEST_CASE("the High Contrast preset becomes Night with increased contrast") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "settings.toml",
                          "[appearance]\npreset = \"high-contrast\"\n"));
  const auto load = loadSettings(dir / "settings.toml");
  CHECK(load.problems.empty());
  CHECK(load.settings.preset == "night");
  CHECK(load.settings.contrast == Contrast::On);
  // Saved as such from then on.
  const auto text = formatSettings(load.settings);
  CHECK(text.find("high-contrast") == std::string::npos);
  CHECK(setsString(text, "preset", "night"));
  CHECK(setsString(text, "contrast", "on"));
}

TEST_CASE("the High Contrast preset turns contrast on even when the file says off") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "settings.toml",
                          "[appearance]\npreset = \"high-contrast\"\n"
                          "[accessibility]\ncontrast = \"off\"\n"));
  const auto s = loadSettings(dir / "settings.toml").settings;
  CHECK(s.preset == "night");
  CHECK(s.contrast == Contrast::On);
}

TEST_CASE("the last connection's transport defaults to telnet, and an unknown "
          "one is reported") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "a.toml", "[last]\nhost = \"h\"\nport = 23\n"));
  const auto plain = loadSettings(dir / "a.toml");
  REQUIRE(plain.settings.last);
  CHECK(plain.settings.last->transport == telnetica::TransportKind::Telnet);
  REQUIRE(writeFileAtomic(
      dir / "b.toml",
      "[last]\nhost = \"h\"\nport = 23\ntransport = \"carrier-pigeon\"\n"));
  const auto odd = loadSettings(dir / "b.toml");
  REQUIRE(odd.settings.last);
  CHECK(odd.settings.last->transport == telnetica::TransportKind::Telnet);
  REQUIRE(odd.problems.size() == 1);
  CHECK(odd.problems[0].code == ProblemCode::BadValue);
  CHECK(odd.problems[0].detail == "last.transport");
  CHECK(odd.problems[0].line == 4);
}

TEST_CASE("the last connection keeps its WebSocket path") {
  test_support::TempDir dir;
  Settings              s;
  s.last = LastConnection{.host      = "h",
                          .port      = 443,
                          .encoding  = "utf-8",
                          .transport = telnetica::TransportKind::Wss,
                          .path      = "/ws"};
  REQUIRE(writeFileAtomic(dir / "settings.toml", formatSettings(s)));
  const auto again = loadSettings(dir / "settings.toml");
  REQUIRE(again.settings.last);
  CHECK(again.settings.last->transport == telnetica::TransportKind::Wss);
  CHECK(again.settings.last->path == "/ws");
  s.last->transport = telnetica::TransportKind::Telnet;
  CHECK(formatSettings(s).find("path") == std::string::npos);
}

TEST_CASE("AI agents are off by default, on port 5155") {
  const Settings s;
  CHECK_FALSE(s.agentsEnabled);
  CHECK(s.agentPort == 5155);
  CHECK_FALSE(s.agentsNoticeShown);
}

TEST_CASE("updates are checked at start unless turned off") {
  CHECK(Settings{}.checkUpdates);
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "settings.toml",
                          "[general]\ncheck_updates = false\n"));
  CHECK_FALSE(loadSettings(dir / "settings.toml").settings.checkUpdates);
  REQUIRE(writeFileAtomic(dir / "settings.toml",
                          "[general]\ncheck_updates = \"no\"\n"));
  const auto load = loadSettings(dir / "settings.toml");
  CHECK(load.settings.checkUpdates);
  REQUIRE(load.problems.size() == 1);
  CHECK(load.problems[0].detail == "general.check_updates");
}
