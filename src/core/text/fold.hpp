#pragma once

#include <string>
#include <string_view>

namespace telnetica {

  // Lower case and without accents: the form in which names are compared and
  // searched, so "Ñandú" matches "nandu". Covers ASCII, Latin-1 and Latin
  // Extended-A, and lowers Greek and Cyrillic capitals; anything else is
  // kept as it is. Input is UTF-8.
  std::string foldForSearch(std::string_view text);

  // `text` without ASCII white space at either end.
  std::string_view trimAscii(std::string_view text);

}  // namespace telnetica
