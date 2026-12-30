#include <doctest/doctest.h>

#include <chrono>
#include <string>

#include "core/config/files.hpp"
#include "core/config/paths.hpp"
#include "core/update/state.hpp"
#include "support/temp_dir.hpp"

using namespace telnetica;
using namespace telnetica::update;
using namespace std::chrono_literals;
using std::chrono::system_clock;

namespace {

  const system_clock::time_point kNow{std::chrono::seconds(1'800'000'000)};

  Version version(const char *text) {
    return *parseVersion(text);
  }

}  // namespace

TEST_CASE("the update state lives in the data folder") {
  const config::Paths paths{"/config", "/data"};
  CHECK(paths.updateStateFile() ==
        std::filesystem::path("/data") / "update-check.toml");
}

TEST_CASE("a missing update state file gives the defaults") {
  test_support::TempDir dir;
  const auto            state = loadUpdateState(dir / "update-check.toml");
  CHECK_FALSE(state.lastChecked);
  CHECK(state.skippedVersion.empty());
}

TEST_CASE("the update state survives a save and a load") {
  test_support::TempDir dir;
  const auto            file = dir / "update-check.toml";
  UpdateState           state{.lastChecked    = kNow + 123ms,
                              .skippedVersion = "0.2.0-beta.1"};
  REQUIRE(saveUpdateState(file, state));
  const auto again = loadUpdateState(file);
  // Kept to the second.
  CHECK(again.lastChecked == kNow);
  CHECK(again.skippedVersion == "0.2.0-beta.1");
  const auto text = config::readFile(file);
  REQUIRE(text);
  CHECK(text->find("last_checked = 2027-01-15T08:00:00Z") != std::string::npos);
}

TEST_CASE("a broken update state file gives the defaults") {
  test_support::TempDir dir;
  const auto            file = dir / "update-check.toml";
  for (const char *text :
       {"not toml at all [",
        "last_checked = \"yesterday\"\nskipped_version = 3",
        "last_checked = 2027-01-15T08:00:00\n",  // no offset: local time
        "last_checked = 2027-01-15\n", "skipped_version = \"nightly\"\n",
        "last_checked = 1800000000\n"}) {
    const std::string content = text;
    CAPTURE(content);
    REQUIRE(config::writeFileAtomic(file, content));
    const auto state = loadUpdateState(file);
    CHECK_FALSE(state.lastChecked);
    CHECK(state.skippedVersion.empty());
  }
}

TEST_CASE("a time with an offset is read in UTC") {
  test_support::TempDir dir;
  const auto            file = dir / "update-check.toml";
  REQUIRE(config::writeFileAtomic(
      file, "last_checked = 2027-01-15T09:00:00+01:00\n"));
  CHECK(loadUpdateState(file).lastChecked == kNow);
}

TEST_CASE("updates are checked at start once a day, when the setting is on") {
  CHECK(shouldCheckAtStartup(true, std::nullopt, kNow));
  CHECK(shouldCheckAtStartup(true, kNow - 24h, kNow));
  CHECK(shouldCheckAtStartup(true, kNow - 48h, kNow));
  CHECK_FALSE(shouldCheckAtStartup(true, kNow - 23h, kNow));
  CHECK_FALSE(shouldCheckAtStartup(true, kNow, kNow));
  // A time in the future (the clock was wrong): checked again.
  CHECK(shouldCheckAtStartup(true, kNow + 1s, kNow));
  CHECK_FALSE(shouldCheckAtStartup(false, std::nullopt, kNow));
  CHECK_FALSE(shouldCheckAtStartup(false, kNow - 48h, kNow));
}

TEST_CASE("a skipped version is announced only when asked for") {
  CHECK(shouldAnnounce(version("0.2.0"), "", false));
  CHECK(shouldAnnounce(version("0.2.0"), "0.1.5", false));
  CHECK_FALSE(shouldAnnounce(version("0.2.0"), "0.2.0", false));
  CHECK_FALSE(shouldAnnounce(version("0.2.0"), "v0.2.0", false));
  CHECK(shouldAnnounce(version("0.2.0"), "0.2.0", true));
  // A later one than the one skipped is news again.
  CHECK(shouldAnnounce(version("0.2.1"), "0.2.0", false));
  CHECK(shouldAnnounce(version("0.2.0"), "nonsense", false));
}
