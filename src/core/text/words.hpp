#pragma once

#include <cstddef>
#include <string_view>
#include <utility>

namespace telnetica {

  // The byte range of the word around `offset` in UTF-8 `text`, as a double
  // click selects it: a run of letters, digits and underscores (any letter,
  // not only ASCII), a run of white space, or a single other character.
  // At the end of the text, the character before counts. Empty text gives
  // an empty range.
  std::pair<std::size_t, std::size_t> wordAt(std::string_view text, std::size_t offset);

}  // namespace telnetica
