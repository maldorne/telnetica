#include <doctest/doctest.h>

#include <string_view>

#include "core/text/words.hpp"

using telnetica::wordAt;

namespace {
  std::string_view word(std::string_view text, std::size_t offset) {
    const auto [b, e] = wordAt(text, offset);
    return text.substr(b, e - b);
  }
}  // namespace

TEST_CASE("a double click takes the run of word characters around it") {
  CHECK(word("look north_east now", 0) == "look");
  CHECK(word("look north_east now", 3) == "look");
  CHECK(word("look north_east now", 7) == "north_east");
  CHECK(word("you have 42 coins", 10) == "42");
}

TEST_CASE("words include letters beyond ASCII") {
  CHECK(word("el ñandú corre", 4) == "ñandú");
  CHECK(word("Привет мир", 2) == "Привет");
}

TEST_CASE("punctuation is taken one character at a time") {
  CHECK(word("hp: 100/120", 2) == ":");
  CHECK(word("hp: 100/120", 7) == "/");
  CHECK(word("<<<", 1) == "<");
}

TEST_CASE("white space is taken as a run") {
  CHECK(word("a   b", 2) == "   ");
}

TEST_CASE("at the end of the text the last character counts") {
  CHECK(word("go west", 7) == "west");
  CHECK(wordAt("", 0) == std::pair<std::size_t, std::size_t>{0, 0});
}
