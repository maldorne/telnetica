#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "core/session/commands.hpp"

using telnetica::splitCommands;
using V = std::vector<std::string>;

TEST_CASE("one line may carry several commands") {
  CHECK(splitCommands("n;e;look") == V{"n", "e", "look"});
}

TEST_CASE("an empty line is one empty command") {
  CHECK(splitCommands("") == V{""});
}

TEST_CASE("backslash keeps a semicolon") {
  CHECK(splitCommands("say hi\\; there") == V{"say hi; there"});
  CHECK(splitCommands("a\\b") == V{"a\\b"});
}

TEST_CASE("empty commands between separators are skipped") {
  CHECK(splitCommands("a;;b;") == V{"a", "b"});
  CHECK(splitCommands(";;").empty());
}
