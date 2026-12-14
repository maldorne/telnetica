#include <doctest/doctest.h>

#include <cstddef>
#include <string>
#include <vector>

#include "core/model/palette.hpp"

using telnetica::filterPalette;
using Idx = std::vector<std::size_t>;

namespace {
  const std::vector<std::string> titles = {
      "Connect to Maldorne", "New Connection", "Disconnect",   "Reconnect",
      "Theme: Night",        "Theme: Paper",   "Settings",     "Connect to Ñandú",
  };
}

TEST_CASE("an empty query lists everything in order") {
  CHECK(filterPalette(titles, "") == Idx{0, 1, 2, 3, 4, 5, 6, 7});
  CHECK(filterPalette(titles, "   ") == Idx{0, 1, 2, 3, 4, 5, 6, 7});
}

TEST_CASE("matching ignores case and accents") {
  CHECK(filterPalette(titles, "NANDU") == Idx{7});
  CHECK(filterPalette(titles, "ñandú") == Idx{7});
}

TEST_CASE("title starts rank first, then word starts, then anywhere") {
  CHECK(filterPalette(titles, "con") == Idx{0, 7, 1, 2, 3});
  CHECK(filterPalette(titles, "pa") == Idx{5});
}

TEST_CASE("a later word start counts even when an earlier match does not") {
  // "t": two titles start with it; "Connect to ..." has "to"; the rest only
  // contain it inside a word.
  CHECK(filterPalette(titles, "t") == Idx{4, 5, 0, 7, 1, 2, 3, 6});
}

TEST_CASE("no match gives nothing") {
  CHECK(filterPalette(titles, "xyz").empty());
}
