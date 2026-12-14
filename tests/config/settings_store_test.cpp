#include <doctest/doctest.h>

#include <filesystem>

#ifndef _WIN32
#include <unistd.h>
#endif

#include "core/config/files.hpp"
#include "core/config/settings.hpp"
#include "support/temp_dir.hpp"

using namespace telnetica::config;

TEST_CASE("the store saves each change and tells its listeners") {
  test_support::TempDir dir;
  SettingsStore         store(dir / "settings.toml");
  CHECK(store.load().empty());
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
  const auto    problems = store.load();
  REQUIRE(problems.size() == 1);
  CHECK(problems[0].line == 1);
  CHECK(problems[0].code == ProblemCode::Parse);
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

TEST_CASE("a listener removed during an announcement is not called after it") {
  test_support::TempDir dir;
  SettingsStore         store(dir / "settings.toml");
  store.load();
  int bCalls = 0;
  int bToken = 0;
  store.subscribe([&](const Settings &) { store.unsubscribe(bToken); });
  bToken = store.subscribe([&](const Settings &) { ++bCalls; });
  store.update([](Settings &s) { s.fontSize = 14; });
  CHECK(bCalls == 0);
}

TEST_CASE("a listener added during an announcement waits for the next one") {
  test_support::TempDir dir;
  SettingsStore         store(dir / "settings.toml");
  store.load();
  int  lateCalls = 0;
  bool added     = false;
  store.subscribe([&](const Settings &) {
    if (!added) {
      added = true;
      store.subscribe([&](const Settings &) { ++lateCalls; });
    }
  });
  store.update([](Settings &s) { s.fontSize = 14; });
  CHECK(lateCalls == 0);
  store.update([](Settings &s) { s.fontSize = 15; });
  CHECK(lateCalls == 1);
}

#ifndef _WIN32
TEST_CASE("an uncheckable settings file is a problem and never written") {
  if (geteuid() == 0)
    return;  // root ignores directory permissions
  test_support::TempDir dir;
  const auto            locked = dir.path() / "locked";
  REQUIRE(writeFileAtomic(locked / "settings.toml",
                          "[appearance]\nsize = 15\n"));
  std::filesystem::permissions(locked, std::filesystem::perms::owner_write);
  SettingsStore store(locked / "settings.toml");
  const auto    problems = store.load();
  // Broken, so the change stays in memory and no write is attempted.
  const bool saved = store.update([](Settings &s) { s.fontSize = 20; });
  std::filesystem::permissions(locked, std::filesystem::perms::owner_all);
  REQUIRE(problems.size() == 1);
  CHECK(problems[0].file == locked / "settings.toml");
  CHECK(problems[0].code == ProblemCode::FileUnchecked);
  CHECK(problems[0].error);
  CHECK(saved);
  CHECK(store.get().fontSize == 20);
  CHECK(readFile(locked / "settings.toml") == "[appearance]\nsize = 15\n");
}
#endif
