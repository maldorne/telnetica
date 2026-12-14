#pragma once

#include <string>
#include <string_view>

namespace telnetica {

  // Lower case and without accents: the form in which names are compared and
  // searched, so "Ñandú" matches "nandu". Covers ASCII, Latin-1, Latin
  // Extended-A and Greek, and lowers Cyrillic capitals; anything else is
  // kept as it is. Combining marks (U+0300-U+036F) are dropped, so
  // decomposed text folds like composed text. Input is UTF-8; invalid bytes
  // become U+FFFD.
  std::string foldForSearch(std::string_view text);

  // `text` without ASCII white space at either end.
  std::string_view trimAscii(std::string_view text);

}  // namespace telnetica
