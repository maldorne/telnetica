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

TEST_CASE("Unicode punctuation and spaces separate words") {
  const std::vector<std::string> t = {
      "Xbar",                // inside a word
      "Foo—Bar",        // em dash
      "Foo–Bar",        // en dash
      "Foo…Bar",        // ellipsis
      "Foo Bar",        // no-break space
      "Foo、Bar",        // ideographic comma
      "Foo　Bar",        // ideographic space
      "Foo Bar",        // narrow no-break space
      "Fooжbar",             // Cyrillic letter: inside a word
  };
  CHECK(filterPalette(t, "bar") == Idx{1, 2, 3, 4, 5, 6, 7, 0, 8});
}

TEST_CASE("ASCII and Latin-1 separators separate words") {
  const std::vector<std::string> t = {"xbaz", "foo-baz", "foo/baz", "foo·baz",
                                      "foo.baz", "fooébaz"};
  CHECK(filterPalette(t, "baz") == Idx{1, 2, 3, 4, 0, 5});
}

TEST_CASE("extra and internal white space in a query") {
  CHECK(filterPalette(titles, "connect to") == Idx{0, 7});
  CHECK(filterPalette(titles, "  connect   to  ") == Idx{0, 7});
  CHECK(filterPalette(titles, "\tconnect\tto\n") == Idx{0, 7});
  CHECK(filterPalette(titles, "connect to") == Idx{0, 7});
  CHECK(filterPalette(titles, "theme:  night") == Idx{4});
  CHECK(filterPalette(titles, "connectto").empty());
}

TEST_CASE("white space in a title matches a plain space") {
  const std::vector<std::string> t = {"Foo  Bar", "Foo  Bar", "FooBar"};
  CHECK(filterPalette(t, "foo bar") == Idx{0, 1});
}

TEST_CASE("a very long query matches nothing") {
  const std::string longQuery(200000, 'a');
  CHECK(filterPalette(titles, longQuery).empty());
  std::string repeated;
  for (int i = 0; i < 20000; ++i)
    repeated += "connect to ";
  CHECK(filterPalette(titles, repeated).empty());
}
