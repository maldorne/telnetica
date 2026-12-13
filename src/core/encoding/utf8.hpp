#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace telnetica::utf8 {

  // Appends a code point as UTF-8. Values past U+10FFFF become U+FFFD.
  void append(std::string &out, char32_t codepoint);

  // Reads the code point at `pos` and moves `pos` past it. Malformed input
  // gives U+FFFD and moves one byte. `pos` must be inside `text`.
  char32_t next(std::string_view text, std::size_t &pos);

}  // namespace telnetica::utf8
