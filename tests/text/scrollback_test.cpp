#include <doctest/doctest.h>

#include <string>
#include <string_view>
#include <vector>

#include "core/text/scrollback.hpp"

using telnetica::Scrollback;
using telnetica::StyledLine;
using telnetica::wrapRows;
using telnetica::displayWidth;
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

namespace {
  // Width of each row, ignoring spaces that hang off the end of a row.
  std::vector<int> rowWidths(std::string_view text, int columns) {
    const auto       starts = wrapRows(text, columns);
    std::vector<int> out;
    for (std::size_t i = 0; i < starts.size(); ++i) {
      const auto end = i + 1 < starts.size() ? starts[i + 1] : text.size();
      auto       row = text.substr(starts[i], end - starts[i]);
      while (!row.empty() && row.back() == ' ')
        row.remove_suffix(1);
      out.push_back(displayWidth(row));
    }
    return out;
  }
}  // namespace

TEST_CASE("a word break never carries a tail that overflows the next row") {
  CHECK(wrapRows(" abc\xE6\x97\xA5", 4) == Rows{0, 4});
  CHECK(wrapRows("ab cde\xE6\x97\xA5", 4) == Rows{0, 3, 6});
}

TEST_CASE("leading spaces do not produce a blank row") {
  CHECK(wrapRows(" abcdef", 4) == Rows{0, 4});
  CHECK(wrapRows("  abc", 3) == Rows{0, 3});
}

TEST_CASE("no row is wider than the width, whatever the mix") {
  const std::vector<std::string> texts = {
      " abc\xE6\x97\xA5", "ab cd\xE6\x97\xA5 x", "\xE6\x97\xA5 \xE6\x97\xA5 a b",
      "a  b   c d e\xE6\x97\xA5\xE6\x97\xA5", "e\xCC\x81 e\xCC\x81" "e\xCC\x81 abcd",
      "     ", "x     y"};
  for (const auto &t : texts)
    for (int cols = 2; cols <= 9; ++cols)
      for (int w : rowWidths(t, cols))
        CHECK_MESSAGE(w <= cols, t, " at ", cols);
}

TEST_CASE("combining characters take no column") {
  CHECK(wrapRows("e\xCC\x81" "e\xCC\x81" "e\xCC\x81" "e\xCC\x81", 2) == Rows{0, 6});
  CHECK(wrapRows("abc\xCC\x81" "d", 3) == Rows{0, 5});
}

TEST_CASE("width one wraps every character") {
  CHECK(wrapRows("abc", 1) == Rows{0, 1, 2});
  CHECK(wrapRows("a b", 1) == Rows{0, 2});
}

TEST_CASE("a wide character wider than the row sits alone") {
  CHECK(wrapRows("\xE6\x97\xA5\xE6\x97\xA5", 1) == Rows{0, 3});
  CHECK(wrapRows("a\xE6\x97\xA5" "b", 1) == Rows{0, 1, 4});
}

TEST_CASE("a wide character at the row edge moves to the next row") {
  CHECK(wrapRows("abc\xE6\x97\xA5", 4) == Rows{0, 3});
  CHECK(wrapRows("ab\xE6\x97\xA5", 4) == Rows{0});
}

TEST_CASE("lookups after eviction stay consistent") {
  Scrollback s(2, 4);
  for (int i = 0; i < 4; ++i)
    s.append(line("abcdefgh"));
  CHECK(s.firstSeq() == 2);
  CHECK_FALSE(s.containsSeq(1));
  CHECK(s.containsSeq(2));
  CHECK(s.containsSeq(3));
  CHECK_FALSE(s.containsSeq(4));
  CHECK(s.firstRow() == 4);
  CHECK_FALSE(s.containsRow(3));
  CHECK(s.containsRow(4));
  CHECK(s.containsRow(7));
  CHECK_FALSE(s.containsRow(8));
  CHECK(s.row(4).seq == 2);
  CHECK(s.row(7).seq == 3);
  CHECK(s.firstRowOf(2) == 4);
  CHECK(s.rowAt(3, 5) == 7);
  s.setColumns(8);
  CHECK(s.firstSeq() == 2);
  CHECK(s.firstRow() == 4);
  CHECK(s.endRow() == 6);
  CHECK(s.containsRow(5));
  CHECK_FALSE(s.containsRow(6));
  CHECK(s.row(5).seq == 3);
  CHECK(s.rowAt(2, 0) == 4);
}

TEST_CASE("the partial line is inside the contained ranges") {
  Scrollback s(10, 4);
  s.append(line("ab"));
  s.setPartial(line("abcde"));
  CHECK(s.containsSeq(1));
  CHECK_FALSE(s.containsSeq(2));
  CHECK(s.containsRow(2));
  CHECK_FALSE(s.containsRow(3));
  s.setPartial(line(""));
  CHECK_FALSE(s.hasPartial());
  CHECK_FALSE(s.containsSeq(1));
  CHECK_FALSE(s.containsRow(1));
  CHECK(s.endRow() == 1);
}

TEST_CASE("capacity zero keeps no lines but numbers advance") {
  Scrollback s(0, 4);
  s.append(line("abc"));
  s.append(line("defgh"));
  CHECK(s.lineCount() == 0);
  CHECK(s.firstSeq() == 2);
  CHECK(s.endSeq() == 2);
  CHECK(s.firstRow() == s.endRow());
  CHECK_FALSE(s.containsSeq(0));
  CHECK_FALSE(s.containsRow(0));
}

TEST_CASE("columns below one are clamped") {
  Scrollback s(10, 0);
  CHECK(s.columns() == 1);
  s.append(line("ab"));
  CHECK(s.endRow() == 2);
  s.setColumns(-5);
  CHECK(s.columns() == 1);
  CHECK(s.endRow() == 2);
}

TEST_CASE("lowering the capacity drops the oldest lines") {
  Scrollback sb(10, 80);
  for (int i = 0; i < 5; ++i)
    sb.append(line(std::to_string(i)));
  sb.setCapacity(2);
  CHECK(sb.lineCount() == 2);
  CHECK(sb.firstSeq() == 3);
  CHECK(sb.line(3).text == "3");
  CHECK(sb.firstRow() == 3);
  sb.setCapacity(0);  // at least one line is kept
  CHECK(sb.lineCount() == 1);
  sb.setCapacity(100);
  sb.append(line("5"));
  CHECK(sb.lineCount() == 2);
}
