#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace telnetica {

  // Indices of the titles that contain `query`, ignoring case and accents:
  // first those that start with it, then those where a word starts with it,
  // then the rest; the original order within each group. White space and
  // punctuation (ASCII, Latin-1, General Punctuation, CJK) start words; runs
  // of white space, Unicode spaces included, match one space. An empty query
  // keeps every title.
  std::vector<std::size_t> filterPalette(std::span<const std::string> titles,
                                         std::string_view             query);

}  // namespace telnetica
