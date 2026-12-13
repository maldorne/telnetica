#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "core/text/scrollback.hpp"

using telnetica::Scrollback;
using telnetica::StyledLine;
using telnetica::wrapRows;
using Rows = std::vector<std::uint32_t>;

namespace {
  StyledLine line(std::string text) {
    StyledLine l;
    l.text = std::move(text);
    l.runs.push_back({0, static_cast<std::uint32_t>(l.text.size()), {}, {}});
    return l;
  }
}  // namespace

TEST_CASE("wrapping prefers the last space in the row") {
  CHECK(wrapRows("hello world", 5) == Rows{0, 6});
  CHECK(wrapRows("the quick brown", 10) == Rows{0, 10});
}

TEST_CASE("wrapping breaks words that do not fit") {
  CHECK(wrapRows("abcdefghij", 4) == Rows{0, 4, 8});
}

TEST_CASE("wrapping counts wide characters as two columns") {
  CHECK(wrapRows("\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E", 4) == Rows{0, 6});
}

TEST_CASE("an empty line is one row") {
  CHECK(wrapRows("", 10) == Rows{0});
}

TEST_CASE("old lines are evicted past capacity, numbers keep counting") {
  Scrollback s(3, 80);
  for (int i = 0; i < 5; ++i)
    s.append(line("line " + std::to_string(i)));
  CHECK(s.lineCount() == 3);
  CHECK(s.firstSeq() == 2);
  CHECK(s.line(2).text == "line 2");
  CHECK(s.firstRow() == 2);
  CHECK(s.endRow() == 5);
}

TEST_CASE("rows map back to lines and byte ranges") {
  Scrollback s(100, 4);
  s.append(line("abcdefgh"));
  s.append(line("xy"));
  REQUIRE(s.endRow() - s.firstRow() == 3);
  const auto r = s.row(s.firstRow() + 1);
  CHECK(r.seq == 0);
  CHECK(r.begin == 4);
  CHECK(r.end == 8);
  CHECK(s.row(s.firstRow() + 2).seq == 1);
  CHECK(s.rowAt(0, 5) == s.firstRow() + 1);
}

TEST_CASE("the partial line comes after the committed lines") {
  Scrollback s(100, 4);
  s.append(line("ab"));
  s.setPartial(line("abcde"));
  CHECK(s.hasPartial());
  CHECK(s.endSeq() == 2);
  CHECK(s.endRow() == 3);
  CHECK(s.row(2).seq == 1);
  CHECK(s.line(1).text == "abcde");
  s.append(line("abcdef"));
  CHECK_FALSE(s.hasPartial());
  CHECK(s.line(1).text == "abcdef");
}

TEST_CASE("committing the partial line keeps it") {
  Scrollback s(100, 80);
  s.setPartial(line("Bye"));
  s.commitPartial();
  CHECK_FALSE(s.hasPartial());
  CHECK(s.lineCount() == 1);
  CHECK(s.line(0).text == "Bye");
}

TEST_CASE("changing the width rewraps everything") {
  Scrollback s(100, 4);
  s.append(line("abcdefgh"));
  s.setPartial(line("abcdefgh"));
  CHECK(s.endRow() - s.firstRow() == 4);
  s.setColumns(10);
  CHECK(s.endRow() - s.firstRow() == 2);
  CHECK(s.row(s.firstRow() + 1).seq == 1);
}
