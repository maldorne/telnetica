#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "core/text/ansi.hpp"
#include "core/text/line_builder.hpp"

using telnetica::RunSource;
using telnetica::StyledLine;

namespace {

  struct Built {
    telnetica::AnsiParser  ansi;
    telnetica::LineBuilder lines;

    explicit Built(std::size_t maxLine = 16384) : lines(maxLine) {}

    Built &feed(std::string_view text) {
      ansi.feed(text, lines);
      return *this;
    }
  };

  std::vector<std::string> texts(const std::vector<StyledLine> &lines) {
    std::vector<std::string> out;
    for (const auto &l : lines)
      out.push_back(l.text);
    return out;
  }

}  // namespace

TEST_CASE("every newline convention ends exactly one line") {
  Built b;
  b.feed("a\r\nb\nc\n\rd\re");
  CHECK(texts(b.lines.takeLines()) ==
        std::vector<std::string>{"a", "b", "c", "d"});
  CHECK(b.lines.partial().text == "e");
}

TEST_CASE("blank lines are kept") {
  Built b;
  b.feed("\r\n\r\n");
  CHECK(texts(b.lines.takeLines()) == std::vector<std::string>{"", ""});
}

TEST_CASE("tabs expand to the next multiple of 8 columns") {
  Built b;
  b.feed("ab\tc\n\xE6\x97\xA5\tx\n");
  const auto lines = texts(b.lines.takeLines());
  CHECK(lines[0] == "ab      c");
  CHECK(lines[1] == "\xE6\x97\xA5      x");
}

TEST_CASE("bells are counted, not shown") {
  Built b;
  b.feed("a\a\ab");
  CHECK(b.lines.partial().text == "ab");
  CHECK(b.lines.takeBells() == 2);
  CHECK(b.lines.takeBells() == 0);
}

TEST_CASE("C1 controls are dropped") {
  Built b;
  b.feed("a\xC2\x85" "b");
  CHECK(b.lines.partial().text == "ab");
}

TEST_CASE("runs follow style changes") {
  Built b;
  b.feed("\x1b[31mred\x1b[0m plain\n");
  const auto lines = b.lines.takeLines();
  REQUIRE(lines.size() == 1);
  REQUIRE(lines[0].runs.size() == 2);
  CHECK(lines[0].runs[0].start == 0);
  CHECK(lines[0].runs[0].length == 3);
  CHECK(lines[0].runs[0].style.fg == telnetica::Color::palette(1));
  CHECK(lines[0].runs[1].start == 3);
  CHECK(lines[0].runs[1].length == 6);
}

TEST_CASE("text after a prompt starts a new line") {
  Built b;
  b.feed("HP> ");
  b.lines.endPrompt();
  CHECK((b.lines.partial().flags & StyledLine::Prompt) != 0);
  b.feed("You die.\r\n");
  const auto lines = b.lines.takeLines();
  REQUIRE(lines.size() == 2);
  CHECK(lines[0].text == "HP> ");
  CHECK((lines[0].flags & StyledLine::Prompt) != 0);
  CHECK(lines[1].text == "You die.");
}

TEST_CASE("an empty partial line is no prompt") {
  Built b;
  b.lines.endPrompt();
  CHECK(b.lines.partial().flags == 0);
}

TEST_CASE("local echo joins the prompt and ends the line") {
  Built b;
  b.feed("> ");
  b.lines.endPrompt();
  b.lines.echo("look");
  const auto lines = b.lines.takeLines();
  REQUIRE(lines.size() == 1);
  CHECK(lines[0].text == "> look");
  CHECK(lines[0].flags == (StyledLine::Prompt | StyledLine::LocalEcho));
  REQUIRE(lines[0].runs.size() == 2);
  CHECK(lines[0].runs[1].source == RunSource::Echo);
  CHECK(b.lines.partial().text.empty());
}

TEST_CASE("local echo without a prompt is a line of its own") {
  Built b;
  b.lines.echo("look");
  const auto lines = b.lines.takeLines();
  REQUIRE(lines.size() == 1);
  CHECK(lines[0].text == "look");
}

TEST_CASE("an overlong line is cut") {
  Built b(10);
  b.feed("abcdefghijklmno");
  CHECK(texts(b.lines.takeLines()) == std::vector<std::string>{"abcdefghij"});
  CHECK(b.lines.partial().text == "klmno");
}

TEST_CASE("partial changes are reported once") {
  Built b;
  CHECK_FALSE(b.lines.takePartialChanged());
  b.feed("abc");
  CHECK(b.lines.takePartialChanged());
  CHECK_FALSE(b.lines.takePartialChanged());
}

TEST_CASE("a line of exactly the cap followed by CR LF is not split twice") {
  Built b(10);
  b.feed("abcdefghij\r\nx\n");
  CHECK(texts(b.lines.takeLines()) ==
        std::vector<std::string>{"abcdefghij", "x"});
}

TEST_CASE("a cut never splits a multi-byte code point") {
  Built b(10);
  b.feed("abcdefghi\xE6\x97\xA5z\n");
  const auto lines = texts(b.lines.takeLines());
  REQUIRE(lines.size() == 2);
  CHECK(lines[0] == "abcdefghi");
  CHECK(lines[1] == "\xE6\x97\xA5z");
}

TEST_CASE("no line exceeds the cap") {
  Built b(6);
  b.feed("a\t\t\tb\n\xE6\x97\xA5\xE6\x97\xA5\xE6\x97\xA5xyz\n");
  for (const auto &l : b.lines.takeLines())
    CHECK(l.text.size() <= 6);
}

TEST_CASE("tabs respect the cap") {
  Built b(4);
  b.feed("a\t\t\tb\n");
  for (const auto &l : b.lines.takeLines())
    CHECK(l.text.size() <= 4);
}

TEST_CASE("CR and LF split across chunks are one line end") {
  Built b;
  b.feed("a\r").feed("\nb\n");
  CHECK(texts(b.lines.takeLines()) == std::vector<std::string>{"a", "b"});
}

TEST_CASE("CR CR LF is two line ends") {
  Built b;
  b.feed("a\r\r\nb\n");
  CHECK(texts(b.lines.takeLines()) == std::vector<std::string>{"a", "", "b"});
}

TEST_CASE("an ignored control between CR and LF breaks the pair") {
  Built b;
  b.feed("a\r\a\nb");
  CHECK(texts(b.lines.takeLines()) == std::vector<std::string>{"a", ""});
  CHECK(b.lines.partial().text == "b");
  CHECK(b.lines.takeBells() == 1);
}

TEST_CASE("an ignored C0 control between LF and CR breaks the pair") {
  Built b;
  b.feed("a\n\x01\rb");
  CHECK(texts(b.lines.takeLines()) == std::vector<std::string>{"a", ""});
}

TEST_CASE("a tab after a zero-width character does not count it") {
  Built b;
  b.feed("a\xCC\x81\tb\n");
  CHECK(texts(b.lines.takeLines())[0] == "a\xCC\x81       b");
}

TEST_CASE("tab runs keep the style") {
  Built b;
  b.feed("\x1b[31ma\t\tb\x1b[0m\n");
  const auto lines = b.lines.takeLines();
  REQUIRE(lines.size() == 1);
  REQUIRE(lines[0].runs.size() == 1);
  CHECK(lines[0].runs[0].length == lines[0].text.size());
  CHECK(lines[0].runs[0].style.fg == telnetica::Color::palette(1));
}

TEST_CASE("a prompt followed by CR LF ends as its own line") {
  Built b;
  b.feed("> ");
  b.lines.endPrompt();
  b.feed("\r\nx\n");
  const auto lines = b.lines.takeLines();
  REQUIRE(lines.size() >= 1);
  CHECK(lines[0].text == "> ");
  CHECK((lines[0].flags & StyledLine::Prompt) != 0);
  CHECK(lines.back().text == "x");
}

TEST_CASE("a prompt followed by a tab starts a new line") {
  Built b;
  b.feed("> ");
  b.lines.endPrompt();
  b.feed("\tx");
  const auto lines = b.lines.takeLines();
  REQUIRE(lines.size() == 1);
  CHECK(lines[0].text == "> ");
  CHECK(b.lines.partial().text == "        x");
}

TEST_CASE("echo expands tabs, drops controls and respects the cap") {
  Built b(8);
  b.lines.echo("a\tb\r\n\x01" "c");
  auto lines = b.lines.takeLines();
  REQUIRE(lines.size() == 1);
  CHECK(lines[0].text == "a       ");
  Built c;
  c.lines.echo("a\tb\r\n\x01" "c");
  lines = c.lines.takeLines();
  REQUIRE(lines.size() == 1);
  CHECK(lines[0].text == "a       bc");
}
