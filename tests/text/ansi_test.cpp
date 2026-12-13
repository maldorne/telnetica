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

TEST_CASE("a high byte after ESC aborts the escape and prints intact") {
  CHECK(parse("a\x1b\xc3\xa9"
              "b")
            .text() == "a\xc3\xa9"
                       "b");
  CHECK(parse("a\x1b(\xc3\xa9"
              "b")
            .text() == "a\xc3\xa9"
                       "b");
  CHECK(parse("\x1b\xe6\x97\xa5").text() == "\xe6\x97\xa5");
}

TEST_CASE("UTF-8 text stays whole around and inside sequences") {
  auto r = parse("\xc3\xa9\x1b[31m\xc3\xb1\x1b[0m\xe6\x97\xa5\xf0\x9f\x98\x80");
  CHECK(r.text() == "\xc3\xa9\xc3\xb1\xe6\x97\xa5\xf0\x9f\x98\x80");
  REQUIRE(r.pieces.size() == 3);
  CHECK(r.pieces[1].text == "\xc3\xb1");
  CHECK(parse("\x1b[3\xc3\xa9").text() == "\xc3\xa9");
  CHECK(parse("\x1b[3\xe6\x97\xa5x").text() == "\xe6\x97\xa5x");
}

TEST_CASE("a C0 control after ESC is executed and the escape goes on") {
  auto r = parse("a\x1b\n[31mb");
  CHECK(r.controls == "\n");
  CHECK(r.text() == "ab");
  CHECK(r.pieces.back().style.fg == Color::palette(1));
  auto r2 = parse("a\x1b\r"
                  "7z");
  CHECK(r2.controls == "\r");
  CHECK(r2.text() == "az");
  auto r3 = parse("a\x1b(\n"
                  "Bz");
  CHECK(r3.controls == "\n");
  CHECK(r3.text() == "az");
}

TEST_CASE("CAN and SUB cancel any sequence without executing it") {
  for (const char *cancel : {"\x18", "\x1a"}) {
    const std::string c = cancel;
    for (const std::string &start :
         {std::string("\x1b"), std::string("\x1b("), std::string("\x1b[3"),
          std::string("\x1b]0;ti"), std::string("\x1bPdat"),
          std::string("\x1b]0;t\x1b")}) {
      CAPTURE(start);
      auto r = parse("a" + start + c + "b");
      CHECK(r.text() == "ab");
      CHECK(r.controls.empty());
      CHECK(r.pieces.back().style == Style{});
    }
  }
  CHECK(parse("\x18").controls == "\x18");
}

TEST_CASE("DCS, SOS, PM and APC are dropped like OSC") {
  CHECK(parse("a\x1bPdata\x1b\\"
              "b\x1bXs\x07"
              "c\x1b^p\x1b\\"
              "d\x1b_q\x1b\\"
              "e")
            .text() == "abcde");
  const auto r = parse("a\x1bP" + std::string(10000, 'x') + "\x07tail");
  CHECK(r.text() == "atail");
  CHECK(parse("\x1bP\xc3\xa9\x1b\\z").text() == "z");
}

TEST_CASE("truncated or invalid extended colours are ignored and consumed") {
  CHECK(parse("\x1b[38;5mx").pieces[0].style == Style{});
  CHECK(parse("\x1b[38;2;1;2mx").pieces[0].style == Style{});
  CHECK(parse("\x1b[38;2mx").pieces[0].style == Style{});
  CHECK(parse("\x1b[48;5mx").pieces[0].style == Style{});
  CHECK(parse("\x1b[48;2;1;2mx").pieces[0].style == Style{});
  CHECK(parse("\x1b[38;5;300mx").pieces[0].style == Style{});
  CHECK(parse("\x1b[38;2;1;2;300mx").pieces[0].style == Style{});
  CHECK(parse("\x1b[38:5:300mx").pieces[0].style == Style{});
  CHECK(parse("\x1b[38;5;300;1mx").pieces[0].style.attrs == attr::Bold);
  CHECK(parse("\x1b[38;5;300;1mx").pieces[0].style.fg == Color{});
}

TEST_CASE("underline colour is skipped and 59 is a no-op") {
  CHECK(parse("\x1b[58;5;1;3mx").pieces[0].style.attrs == attr::Italic);
  CHECK(parse("\x1b[58;5;1;3mx").pieces[0].style.fg == Color{});
  CHECK(parse("\x1b[58;2;1;2;3;1mx").pieces[0].style.attrs == attr::Bold);
  CHECK(parse("\x1b[58:2::1:2:3;1mx").pieces[0].style.attrs == attr::Bold);
  CHECK(parse("\x1b[59;1mx").pieces[0].style.attrs == attr::Bold);
  CHECK(parse("\x1b[58;5mx").pieces[0].style == Style{});
}

TEST_CASE("CSI parameter overflow discards the whole sequence") {
  std::string seq = "\x1b[";
  for (int i = 0; i < 30; ++i)
    seq += "11;";
  seq += "31mx";
  auto r = parse(seq);
  CHECK(r.text() == "x");
  CHECK(r.pieces[0].style == Style{});
}

TEST_CASE("an over-long string is dropped up to its terminator") {
  auto r = parse("a\x1b]0;" + std::string(10000, 'x') + "\x07tail");
  CHECK(r.text() == "atail");
  auto r2 = parse("a\x1b]0;" + std::string(10000, 'x') + "\x1b\\tail");
  CHECK(r2.text() == "atail");
  auto r3 = parse("a\x1b]0;" + std::string(10000, 'x') + "tail");
  CHECK(r3.text() == "a");
}

TEST_CASE("OSC unterminated across chunks keeps swallowing") {
  telnetica::AnsiParser parser;
  Recorder              r;
  parser.feed("a\x1b]0;ti", r);
  parser.feed("tle and more", r);
  parser.feed("\x07z", r);
  CHECK(r.text() == "az");
}

TEST_CASE("ESC ESC starts a fresh sequence") {
  auto r = parse("\x1b\x1b[31mx");
  CHECK(r.pieces[0].text == "x");
  CHECK(r.pieces[0].style.fg == Color::palette(1));
}

TEST_CASE("SGR 21 turns underline on") {
  CHECK(parse("\x1b[21mx").pieces[0].style.attrs == attr::Underline);
}
