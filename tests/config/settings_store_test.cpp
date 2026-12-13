#include <doctest/doctest.h>

#include <filesystem>

#include "core/config/files.hpp"
#include "core/config/settings.hpp"
#include "support/temp_dir.hpp"

using namespace telnetica::config;

TEST_CASE("the store saves each change and tells its listeners") {
  test_support::TempDir dir;
  SettingsStore         store(dir / "settings.toml");
  CHECK_FALSE(store.load());
  int calls = 0;
  int seen  = 0;
  store.subscribe([&](const Settings &s) {
    ++calls;
    seen = s.fontSize;
  });
  CHECK(store.update([](Settings &s) { s.fontSize = 16; }));
  CHECK(calls == 1);
  CHECK(seen == 16);
  CHECK(loadSettings(dir / "settings.toml").settings.fontSize == 16);
}

TEST_CASE("an update that changes nothing is neither saved nor announced") {
  test_support::TempDir dir;
  SettingsStore         store(dir / "settings.toml");
  store.load();
  int calls = 0;
  store.subscribe([&](const Settings &) { ++calls; });
  CHECK(store.update([](Settings &) {}));
  CHECK(calls == 0);
  CHECK_FALSE(std::filesystem::exists(dir / "settings.toml"));
}

TEST_CASE("changes are clamped like loaded values") {
  test_support::TempDir dir;
  SettingsStore         store(dir / "settings.toml");
  store.load();
  store.update([](Settings &s) { s.fontSize = 100; });
  CHECK(store.get().fontSize == kMaxFontSize);
}

TEST_CASE("a broken settings file is never overwritten") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "settings.toml", "size = = 1\n"));
  SettingsStore store(dir / "settings.toml");
  const auto    problem = store.load();
  REQUIRE(problem);
  CHECK(problem->line == 1);
  CHECK(store.update([](Settings &s) { s.fontSize = 20; }));
  CHECK(store.get().fontSize == 20);
  CHECK(readFile(dir / "settings.toml") == "size = = 1\n");
}

TEST_CASE("an unsubscribed listener hears nothing") {
  test_support::TempDir dir;
  SettingsStore         store(dir / "settings.toml");
  store.load();
  int        calls = 0;
  const auto token = store.subscribe([&](const Settings &) { ++calls; });
  store.unsubscribe(token);
  store.update([](Settings &s) { s.fontSize = 14; });
  CHECK(calls == 0);
}
