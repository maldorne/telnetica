#include <doctest/doctest.h>

#include <filesystem>
#include <string>
#include <vector>

#include "core/config/files.hpp"
#include "core/session/history.hpp"
#include "core/session/history_file.hpp"
#include "support/temp_dir.hpp"

using namespace telnetica;
namespace fs = std::filesystem;
using V = std::vector<std::string>;

TEST_CASE("history is saved one command per line and loads back") {
  test_support::TempDir dir;
  History               h;
  h.add("north");
  h.add("look");
  h.add("say ñandú");
  REQUIRE(saveHistory(dir / "h.txt", h));
  CHECK(config::readFile(dir / "h.txt") == "north\nlook\nsay ñandú\n");
  CHECK(loadHistory(dir / "h.txt") == V{"north", "look", "say ñandú"});
}

TEST_CASE("a missing history file is empty") {
  test_support::TempDir dir;
  CHECK(loadHistory(dir / "none.txt").empty());
}

TEST_CASE("entries with line breaks are not saved") {
  test_support::TempDir dir;
  History               h;
  h.add("a\nb");
  h.add("c");
  REQUIRE(saveHistory(dir / "h.txt", h));
  CHECK(loadHistory(dir / "h.txt") == V{"c"});
}

TEST_CASE("loading accepts CRLF and skips empty lines") {
  test_support::TempDir dir;
  REQUIRE(config::writeFileAtomic(dir / "h.txt", "a\r\n\r\nb\r\n"));
  CHECK(loadHistory(dir / "h.txt") == V{"a", "b"});
}

TEST_CASE("a saved MUD's history is named by its id") {
  CHECK(historyFile("maldorne", "ignored", 1) == fs::path("maldorne.txt"));
}

TEST_CASE("an unsaved connection's history lives under hosts/") {
  const auto file = historyFile("", "Mud.Example.org", 4000);
  CHECK(file.parent_path() == fs::path("hosts"));
  const auto name = file.filename().string();
  CHECK(name.starts_with("mud-example-org-4000-"));
  CHECK(name.ends_with(".txt"));
  CHECK(name.size() == std::string("mud-example-org-4000-").size() + 8 + 4);
}

TEST_CASE("an unsaved connection's history never collides with a saved MUD") {
  // A saved MUD whose id looks like a host key still gets its own file.
  const auto unsaved = historyFile("", "a", 1);
  CHECK(historyFile(unsaved.stem().string(), "", 0) != unsaved);
}

TEST_CASE("hosts that slug alike get different history files") {
  CHECK(historyFile("", "a-b.com", 23) != historyFile("", "a.b.com", 23));
  CHECK(historyFile("", "fe80::1", 23) != historyFile("", "fe80:1", 23));
  CHECK(historyFile("", "a.com", 23) != historyFile("", "a.com", 24));
}

TEST_CASE("the host's case does not change its history file") {
  CHECK(historyFile("", "MUD.example.ORG", 23) ==
        historyFile("", "mud.example.org", 23));
}

TEST_CASE("a host with nothing to slug still gets a valid history file") {
  const auto loopback = historyFile("", "::1", 4000);
  CHECK(loopback.parent_path() == fs::path("hosts"));
  CHECK(loopback.filename().string().starts_with("1-4000-"));
  const auto empty = historyFile("", ":::", 4000);
  CHECK(empty.filename().string().starts_with("host-4000-"));
  CHECK(empty != historyFile("", "::", 4000));
}

TEST_CASE("history is saved private to the owner") {
#ifndef _WIN32
  test_support::TempDir dir;
  History               h;
  h.add("north");
  const auto history = dir.path() / "history";
  REQUIRE(saveHistory(history / "hosts" / "x.txt", h));
  CHECK((fs::status(history / "hosts" / "x.txt").permissions() &
         fs::perms::mask) == (fs::perms::owner_read | fs::perms::owner_write));
  CHECK((fs::status(history).permissions() & fs::perms::mask) ==
        fs::perms::owner_all);
  CHECK((fs::status(history / "hosts").permissions() & fs::perms::mask) ==
        fs::perms::owner_all);
#endif
}

TEST_CASE("existing history folders are tightened to the owner") {
#ifndef _WIN32
  test_support::TempDir dir;
  const auto            history = dir.path() / "history";
  const auto            open    = fs::perms::owner_all | fs::perms::group_read |
                       fs::perms::group_exec | fs::perms::others_read |
                       fs::perms::others_exec;
  fs::create_directories(history / "hosts");
  fs::permissions(history, open);
  fs::permissions(history / "hosts", open);
  fs::permissions(dir.path(), open);
  History h;
  h.add("north");
  REQUIRE(saveHistory(history / "hosts" / "x.txt", h));
  CHECK((fs::status(history).permissions() & fs::perms::mask) ==
        fs::perms::owner_all);
  CHECK((fs::status(history / "hosts").permissions() & fs::perms::mask) ==
        fs::perms::owner_all);
  CHECK((fs::status(dir.path()).permissions() & fs::perms::mask) == open);

  fs::permissions(history, open);
  REQUIRE(saveHistory(history / "maldorne.txt", h));
  CHECK((fs::status(history).permissions() & fs::perms::mask) ==
        fs::perms::owner_all);
#endif
}

TEST_CASE("entries with a carriage return are not saved") {
  test_support::TempDir dir;
  History               h;
  h.add("a\rb");
  h.add("c");
  REQUIRE(saveHistory(dir / "h.txt", h));
  CHECK(config::readFile(dir / "h.txt") == "c\n");
}

TEST_CASE("loading keeps only the newest entries the history can hold") {
  test_support::TempDir dir;
  std::string           content;
  for (int i = 0; i < 10; ++i)
    content += "cmd" + std::to_string(i) + "\n";
  REQUIRE(config::writeFileAtomic(dir / "h.txt", content));
  CHECK(loadHistory(dir / "h.txt", 3) == V{"cmd7", "cmd8", "cmd9"});
}

TEST_CASE("loading reads only the end of a huge file") {
  test_support::TempDir dir;
  std::string           content;
  int                   n = 0;
  while (content.size() < kHistoryReadLimit + 100 * 1024)
    content += "line" + std::to_string(n++) + "\n";
  REQUIRE(config::writeFileAtomic(dir / "h.txt", content));
  const auto entries = loadHistory(dir / "h.txt", 1000000);
  REQUIRE_FALSE(entries.empty());
  CHECK(entries.back() == "line" + std::to_string(n - 1));
  std::size_t bytes = 0;
  for (const auto &e : entries)
    bytes += e.size() + 1;
  CHECK(bytes <= kHistoryReadLimit);
  // The first entry is a whole line, never the cut tail of one.
  const auto first = std::stoi(entries.front().substr(4));
  CHECK(entries.front() == "line" + std::to_string(first));
  CHECK(content.find("\n" + entries.front() + "\n") != std::string::npos);
  CHECK(static_cast<int>(entries.size()) == n - first);
  CHECK(content.size() - content.find("\n" + entries.front() + "\n") - 1 <=
        kHistoryReadLimit);
}

TEST_CASE("a cut at a line boundary keeps that whole line") {
  test_support::TempDir dir;
  const std::string     head(kHistoryReadLimit, 'x');
  // "x...x\n" is longer than the limit; the line after it fits exactly.
  std::string tail(kHistoryReadLimit - 1, 'y');
  REQUIRE(config::writeFileAtomic(dir / "h.txt", head + "\n" + tail + "\n"));
  CHECK(loadHistory(dir / "h.txt", 10) == V{tail});
}

TEST_CASE("lines that are not valid UTF-8 are dropped on load") {
  test_support::TempDir dir;
  REQUIRE(config::writeFileAtomic(
      dir / "h.txt", "ok\n\xff\xfe\nbad \xc3\nsay \xc3\xb1\n\xef\xbf\xbd\n\xed\xa0\x80\n"));
  CHECK(loadHistory(dir / "h.txt") == V{"ok", "say ñ", "\xef\xbf\xbd"});
}
