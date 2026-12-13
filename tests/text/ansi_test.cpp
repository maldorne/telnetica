#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "core/text/ansi.hpp"

using telnetica::Color;
using telnetica::Style;
namespace attr = telnetica::attr;

namespace {

  struct Piece {
    std::string text;
    Style       style;
  };

  struct Recorder final : telnetica::AnsiSink {
    std::vector<Piece> pieces;
    std::string        controls;

    void print(std::string_view text, const Style &style) override {
      if (!pieces.empty() && pieces.back().style == style)
        pieces.back().text += text;
      else
        pieces.push_back({std::string(text), style});
    }

    void control(char c, const Style &) override {
      controls.push_back(c);
    }

    std::string text() const {
      std::string out;
      for (const auto &p : pieces)
        out += p.text;
      return out;
    }
  };

  Recorder parse(std::string_view input) {
    telnetica::AnsiParser parser;
    Recorder              r;
    parser.feed(input, r);
    return r;
  }

  Style fg(Color c, std::uint16_t attrs = 0) {
    Style s;
    s.fg    = c;
    s.attrs = attrs;
    return s;
  }

}  // namespace

TEST_CASE("plain text has the default style") {
  auto r = parse("hello");
  REQUIRE(r.pieces.size() == 1);
  CHECK(r.pieces[0].text == "hello");
  CHECK(r.pieces[0].style == Style{});
}

TEST_CASE("basic colours and bold, then reset") {
  auto r = parse("\x1b[1;31mred\x1b[0m plain");
  REQUIRE(r.pieces.size() == 2);
  CHECK(r.pieces[0].text == "red");
  CHECK(r.pieces[0].style == fg(Color::palette(1), attr::Bold));
  CHECK(r.pieces[1].style == Style{});
}

TEST_CASE("bright colours") {
  auto r = parse("\x1b[91;104mx");
  CHECK(r.pieces[0].style.fg == Color::palette(9));
  CHECK(r.pieces[0].style.bg == Color::palette(12));
}

TEST_CASE("256 colours") {
  CHECK(parse("\x1b[38;5;208mx").pieces[0].style.fg == Color::palette(208));
  CHECK(parse("\x1b[48;5;17mx").pieces[0].style.bg == Color::palette(17));
  CHECK(parse("\x1b[38:5:208mx").pieces[0].style.fg == Color::palette(208));
}

TEST_CASE("truecolour in every form") {
  const auto rgb = Color::rgb(10, 20, 30);
  CHECK(parse("\x1b[38;2;10;20;30mx").pieces[0].style.fg == rgb);
  CHECK(parse("\x1b[38:2::10:20:30mx").pieces[0].style.fg == rgb);
  CHECK(parse("\x1b[38:2:10:20:30mx").pieces[0].style.fg == rgb);
  CHECK(parse("\x1b[48;2;10;20;30mx").pieces[0].style.bg == rgb);
}

TEST_CASE("parameters after an extended colour still apply") {
  CHECK(parse("\x1b[38;5;1;1mx").pieces[0].style ==
        fg(Color::palette(1), attr::Bold));
}

TEST_CASE("every attribute turns on and off") {
  auto r = parse("\x1b[1;2;3;4;5;7;8;9mx\x1b[22;23;24;25;27;28;29my");
  REQUIRE(r.pieces.size() == 2);
  CHECK(r.pieces[0].style.attrs ==
        (attr::Bold | attr::Dim | attr::Italic | attr::Underline |
         attr::Blink | attr::Reverse | attr::Conceal | attr::Strike));
  CHECK(r.pieces[1].style.attrs == 0);
}

TEST_CASE("default colours and empty reset") {
  auto r = parse("\x1b[31;42mx\x1b[39;49my\x1b[1mz\x1b[mw");
  CHECK(r.pieces[1].style == Style{});
  CHECK(r.pieces.back().text == "w");
  CHECK(r.pieces.back().style == Style{});
}

TEST_CASE("underline sub-parameter turns it off") {
  auto r = parse("\x1b[4mx\x1b[4:0my");
  CHECK(r.pieces[0].style.attrs == attr::Underline);
  CHECK(r.pieces[1].style.attrs == 0);
}

TEST_CASE("other escape sequences are dropped") {
  auto r = parse("a\x1b[2Jb\x1b[?25lc\x1b]0;title\x07"
                 "d\x1b]2;t\x1b\\e\x1b(Bf\x1b"
                 "7g");
  CHECK(r.text() == "abcdefg");
  CHECK(r.pieces.size() == 1);
}

TEST_CASE("private SGR forms are ignored") {
  CHECK(parse("\x1b[>4;2mx").pieces[0].style == Style{});
}

TEST_CASE("controls reach the sink, also inside a sequence") {
  CHECK(parse("a\r\nb\tc\a").controls == "\r\n\t\a");
  auto r = parse("\x1b[3\n1mx");
  CHECK(r.controls == "\n");
  CHECK(r.pieces[0].style.fg == Color::palette(1));
}

TEST_CASE("any split of the input gives the same result") {
  const std::string s =
      "x\x1b[1;38;2;1;2;3mab\x1b]0;t\x07"
      "c\x1b[0md\r\n";
  const auto expected = parse(s);
  for (std::size_t cut = 0; cut <= s.size(); ++cut) {
    telnetica::AnsiParser parser;
    Recorder              r;
    parser.feed(s.substr(0, cut), r);
    parser.feed(s.substr(cut), r);
    CAPTURE(cut);
    CHECK(r.text() == expected.text());
    CHECK(r.controls == expected.controls);
    REQUIRE(r.pieces.size() == expected.pieces.size());
    for (std::size_t i = 0; i < r.pieces.size(); ++i)
      CHECK(r.pieces[i].style == expected.pieces[i].style);
  }
}
