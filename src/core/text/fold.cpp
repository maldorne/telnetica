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

  }  // namespace

  std::string foldForSearch(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    std::size_t pos = 0;
    while (pos < text.size()) {
      const char32_t cp = utf8::next(text, pos);
      if (cp < 0x80) {
        out.push_back(static_cast<char>(cp >= 'A' && cp <= 'Z' ? cp + 32 : cp));
        continue;
      }
      if (cp >= 0xC0 && cp <= 0x17F && !latin[cp - 0xC0].empty()) {
        out += latin[cp - 0xC0];
        continue;
      }
      char32_t lower = cp;
      if ((cp >= 0x391 && cp <= 0x3A9 && cp != 0x3A2) ||
          (cp >= 0x410 && cp <= 0x42F))
        lower = cp + 0x20;
      else if (cp >= 0x400 && cp <= 0x40F)
        lower = cp + 0x50;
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

}  // namespace telnetica
