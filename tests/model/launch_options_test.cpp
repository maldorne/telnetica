#include <doctest/doctest.h>

#include <string_view>
#include <vector>

#include "core/model/launch_options.hpp"

using telnetica::LaunchOptions;
using telnetica::parseLaunchOptions;

namespace {
  auto parse(std::vector<std::string_view> args) {
    return parseLaunchOptions(args);
  }
}  // namespace

TEST_CASE("no arguments: a normal launch") {
  const auto o = parse({});
  REQUIRE(o);
  CHECK(o->demoScene.empty());
  CHECK(o->screenshot.empty());
  CHECK(o->configDir.empty());
  CHECK(o->demoPort == 4000);
  CHECK_FALSE(o->exitAfterPaint);
}

TEST_CASE("every option is read") {
  const auto o = parse({"--demo-scene", "ansi", "--demo-port", "4111", "--screenshot",
                        "out/ansi.png", "--config-dir", "/tmp/cfg", "--exit-after-paint"});
  REQUIRE(o);
  CHECK(o->demoScene == "ansi");
  CHECK(o->demoPort == 4111);
  CHECK(o->screenshot == "out/ansi.png");
  CHECK(o->configDir == "/tmp/cfg");
  CHECK(o->exitAfterPaint);
}

TEST_CASE("the process serial number macOS may pass is ignored") {
  CHECK(parse({"-psn_0_12345"}));
}

TEST_CASE("macOS user defaults given at launch are left to the system") {
  const auto o =
      parse({"--demo-scene", "ansi", "-ApplePersistenceIgnoreState", "YES"});
  REQUIRE(o);
  CHECK(o->demoScene == "ansi");
  CHECK(parse({"-AppleLanguages", "(es)"}).has_value());
}

TEST_CASE("mistakes are reported") {
  CHECK(parse({"--demo-scene"}).error() == "--demo-scene needs a value");
  CHECK(parse({"--demo-scene", "nope"}).error().starts_with("unknown demo scene: nope"));
  CHECK(parse({"--demo-port", "0"}).error() == "--demo-port must be 1 to 65535");
  CHECK(parse({"--demo-port", "70000"}).error() == "--demo-port must be 1 to 65535");
  CHECK(parse({"--screenshot", "a.png"}).error() == "--screenshot needs --demo-scene");
  CHECK(parse({"--frobnicate"}).error() == "unknown option: --frobnicate");
}

TEST_CASE("the scene list is the one the documentation names") {
  CHECK(telnetica::demoScenes().size() == 13);
  CHECK(telnetica::demoScenes().back() == "software-update");
  CHECK(telnetica::demoScenes().front() == "connect-form");
}
