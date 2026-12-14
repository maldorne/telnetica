#include "core/model/palette.hpp"

#include <algorithm>
#include <string_view>
#include <utility>

#include "core/encoding/utf8.hpp"
#include "core/text/fold.hpp"

namespace telnetica {

  namespace {

    // White space, Unicode spaces included.
    bool spaceCp(char32_t cp) {
      return cp == ' ' || (cp >= '\t' && cp <= '\r') || cp == 0xA0 || cp == 0x1680 ||
             (cp >= 0x2000 && cp <= 0x200A) || cp == 0x2028 || cp == 0x2029 ||
             cp == 0x202F || cp == 0x205F || cp == 0x3000;
    }

    // What ends a word: white space, ASCII and Latin-1 punctuation and
    // symbols, General Punctuation (dashes, ellipsis, quotes) and CJK
    // punctuation. Every other code point counts as a letter.
    bool separatorCp(char32_t cp) {
      if (cp < 0x80)
        return !((cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') ||
                 (cp >= '0' && cp <= '9'));
      return cp <= 0xBF || cp == 0xD7 || cp == 0xF7 || spaceCp(cp) ||
             (cp >= 0x2000 && cp <= 0x206F) || (cp >= 0x3000 && cp <= 0x303F);
    }

    // Runs of white space as one ASCII space, none at either end.
    std::string collapseSpaces(std::string_view text) {
      std::string out;
      out.reserve(text.size());
      bool        gap = false;
      std::size_t pos = 0;
      while (pos < text.size()) {
        const std::size_t start = pos;
        const char32_t    cp    = utf8::next(text, pos);
        if (spaceCp(cp)) {
          gap = !out.empty();
          continue;
        }
        if (gap)
          out.push_back(' ');
        gap = false;
        out.append(text.substr(start, pos - start));
      }
      return out;
    }

    // Whether the code point that ends just before `pos` ends a word.
    bool afterSeparator(const std::string &text, std::size_t pos) {
      std::size_t start = pos - 1;
      while (start > 0 && (static_cast<unsigned char>(text[start]) & 0xC0) == 0x80)
        --start;
      std::size_t at = start;
      return separatorCp(utf8::next(text, at));
    }

    // 0: at the start; 1: at a word start; 2: inside a word; -1: absent.
    int rank(const std::string &title, const std::string &query) {
      int best = -1;
      for (auto pos = title.find(query); pos != std::string::npos;
           pos      = title.find(query, pos + 1)) {
        const int r = pos == 0 ? 0 : afterSeparator(title, pos) ? 1 : 2;
        if (best < 0 || r < best)
          best = r;
        if (best == 0)
          break;
      }
      return best;
    }

  }  // namespace

  std::vector<std::size_t> filterPalette(std::span<const std::string> titles,
                                         std::string_view             query) {
    const std::string q = collapseSpaces(foldForSearch(query));
    std::vector<std::pair<int, std::size_t>> hits;
    for (std::size_t i = 0; i < titles.size(); ++i) {
      if (q.empty()) {
        hits.emplace_back(0, i);
        continue;
      }
      if (const int r = rank(collapseSpaces(foldForSearch(titles[i])), q); r >= 0)
        hits.emplace_back(r, i);
    }
    std::ranges::stable_sort(hits, {}, &std::pair<int, std::size_t>::first);
    std::vector<std::size_t> out;
    out.reserve(hits.size());
    for (const auto &[r, i] : hits)
      out.push_back(i);
    return out;
  }

}  // namespace telnetica
