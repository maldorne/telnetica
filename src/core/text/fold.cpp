#include "core/text/fold.hpp"

#include <array>

#include "core/encoding/utf8.hpp"

namespace telnetica {

  namespace {

    // U+00C0..U+017F folded; empty: kept as it is (× and ÷).
    constexpr std::array<std::string_view, 0xC0> latin = {
        "a", "a", "a", "a", "a", "a", "ae", "c",
        "e", "e", "e", "e", "i", "i", "i", "i",
        "d", "n", "o", "o", "o", "o", "o", "",
        "o", "u", "u", "u", "u", "y", "th", "ss",
        "a", "a", "a", "a", "a", "a", "ae", "c",
        "e", "e", "e", "e", "i", "i", "i", "i",
        "d", "n", "o", "o", "o", "o", "o", "",
        "o", "u", "u", "u", "u", "y", "th", "y",
        "a", "a", "a", "a", "a", "a", "c", "c",
        "c", "c", "c", "c", "c", "c", "d", "d",
        "d", "d", "e", "e", "e", "e", "e", "e",
        "e", "e", "e", "e", "g", "g", "g", "g",
        "g", "g", "g", "g", "h", "h", "h", "h",
        "i", "i", "i", "i", "i", "i", "i", "i",
        "i", "i", "ij", "ij", "j", "j", "k", "k",
        "k", "l", "l", "l", "l", "l", "l", "l",
        "l", "l", "l", "n", "n", "n", "n", "n",
        "n", "n", "n", "n", "o", "o", "o", "o",
        "o", "o", "oe", "oe", "r", "r", "r", "r",
        "r", "r", "s", "s", "s", "s", "s", "s",
        "s", "s", "t", "t", "t", "t", "t", "t",
        "u", "u", "u", "u", "u", "u", "u", "u",
        "u", "u", "u", "u", "w", "w", "y", "y",
        "y", "z", "z", "z", "z", "z", "z", "s",
    };

    // Greek letters lowered and without tonos or dialytika, as Latin letters
    // lose their accents.
    char32_t greek(char32_t cp) {
      switch (cp) {
      case 0x386: case 0x3AC: return 0x3B1;  // alpha
      case 0x388: case 0x3AD: return 0x3B5;  // epsilon
      case 0x389: case 0x3AE: return 0x3B7;  // eta
      case 0x38A: case 0x3AA: case 0x3AF: case 0x3CA: case 0x390:
        return 0x3B9;  // iota
      case 0x38C: case 0x3CC: return 0x3BF;  // omicron
      case 0x38E: case 0x3AB: case 0x3CD: case 0x3CB: case 0x3B0:
        return 0x3C5;  // upsilon
      case 0x38F: case 0x3CE: return 0x3C9;  // omega
      default: break;
      }
      if (cp >= 0x391 && cp <= 0x3A9 && cp != 0x3A2)
        return cp + 0x20;
      return cp;
    }

    // Cyrillic letters that are letters of their own, not accented ones (ё,
    // й, ...), from a lower-case base and a combining mark; 0 for any other
    // pair, whose mark is dropped. Keeps decomposed text folding like
    // composed text.
    char32_t cyrillicWith(char32_t base, char32_t mark) {
      struct Pair {
        char32_t base, mark, joined;
      };
      static constexpr Pair pairs[] = {
          {0x435, 0x300, 0x450}, {0x435, 0x308, 0x451}, {0x433, 0x301, 0x453},
          {0x456, 0x308, 0x457}, {0x43A, 0x301, 0x45C}, {0x438, 0x300, 0x45D},
          {0x443, 0x306, 0x45E}, {0x438, 0x306, 0x439},
      };
      for (const auto &p : pairs)
        if (p.base == base && p.mark == mark)
          return p.joined;
      return 0;
    }

  }  // namespace

  std::string foldForSearch(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    char32_t    last = 0;  // the last code point written, when it may combine
    std::size_t pos  = 0;
    while (pos < text.size()) {
      const char32_t cp = utf8::next(text, pos);
      if (cp >= 0x300 && cp <= 0x36F) {
        if (const char32_t joined = cyrillicWith(last, cp)) {
          out.resize(out.size() - 2);  // `last` is two bytes in UTF-8
          utf8::append(out, joined);
          last = joined;
        }
        continue;
      }
      last = 0;
      if (cp < 0x80) {
        out.push_back(static_cast<char>(cp >= 'A' && cp <= 'Z' ? cp + 32 : cp));
        continue;
      }
      if (cp >= 0xC0 && cp <= 0x17F && !latin[cp - 0xC0].empty()) {
        out += latin[cp - 0xC0];
        continue;
      }
      char32_t lower = greek(cp);
      if (cp >= 0x410 && cp <= 0x42F)
        lower = cp + 0x20;
      else if (cp >= 0x400 && cp <= 0x40F)
        lower = cp + 0x50;
      if (lower >= 0x430 && lower <= 0x45F)
        last = lower;
      utf8::append(out, lower);
    }
    return out;
  }

  std::string_view trimAscii(std::string_view text) {
    const auto space = [](char c) {
      return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' ||
             c == '\v';
    };
    while (!text.empty() && space(text.front()))
      text.remove_prefix(1);
    while (!text.empty() && space(text.back()))
      text.remove_suffix(1);
    return text;
  }

  std::string lowerAscii(std::string_view text) {
    std::string out(text);
    for (char &c : out)
      if (c >= 'A' && c <= 'Z')
        c = static_cast<char>(c - 'A' + 'a');
    return out;
  }

}  // namespace telnetica
