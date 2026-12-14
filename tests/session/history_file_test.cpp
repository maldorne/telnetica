#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "core/config/files.hpp"
#include "core/session/history.hpp"
#include "core/session/history_file.hpp"
#include "support/temp_dir.hpp"

using namespace telnetica;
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

TEST_CASE("history files are named by MUD id, or by host and port") {
  CHECK(historyKey("maldorne", "ignored", 1) == "maldorne");
  CHECK(historyKey("", "Mud.Example.org", 4000) == "host-mud-example-org-4000");
}
