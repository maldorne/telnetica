#include "core/model/palette.hpp"

#include <algorithm>
#include <utility>

#include "core/text/fold.hpp"

namespace telnetica {

  namespace {

    // Bytes of UTF-8 sequences count as letters.
    bool wordByte(char c) {
      const auto u = static_cast<unsigned char>(c);
      return u >= 0x80 || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
             (c >= '0' && c <= '9');
    }

    // 0: at the start; 1: at a word start; 2: inside a word; -1: absent.
    int rank(const std::string &title, const std::string &query) {
      int best = -1;
      for (auto pos = title.find(query); pos != std::string::npos;
           pos      = title.find(query, pos + 1)) {
        const int r = pos == 0 ? 0 : !wordByte(title[pos - 1]) ? 1 : 2;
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
    const std::string q(trimAscii(foldForSearch(query)));
    std::vector<std::pair<int, std::size_t>> hits;
    for (std::size_t i = 0; i < titles.size(); ++i) {
      if (q.empty()) {
        hits.emplace_back(0, i);
        continue;
      }
      if (const int r = rank(foldForSearch(titles[i]), q); r >= 0)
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
