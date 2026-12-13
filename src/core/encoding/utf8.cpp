#include "core/encoding/utf8.hpp"

namespace telnetica::utf8 {

  void append(std::string &out, char32_t cp) {
    if (cp < 0x80) {
      out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
      out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
      out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0x10FFFF) {
      out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
      append(out, U'\uFFFD');
    }
  }

  char32_t next(std::string_view text, std::size_t &pos) {
    const auto b0 = static_cast<unsigned char>(text[pos]);
    if (b0 < 0x80) {
      ++pos;
      return b0;
    }
    std::size_t length;
    char32_t    cp;
    if ((b0 & 0xE0) == 0xC0) {
      length = 2;
      cp     = b0 & 0x1F;
    } else if ((b0 & 0xF0) == 0xE0) {
      length = 3;
      cp     = b0 & 0x0F;
    } else if ((b0 & 0xF8) == 0xF0) {
      length = 4;
      cp     = b0 & 0x07;
    } else {
      ++pos;
      return U'\uFFFD';
    }
    if (pos + length > text.size()) {
      ++pos;
      return U'\uFFFD';
    }
    for (std::size_t i = 1; i < length; ++i) {
      const auto b = static_cast<unsigned char>(text[pos + i]);
      if ((b & 0xC0) != 0x80) {
        ++pos;
        return U'\uFFFD';
      }
      cp = (cp << 6) | (b & 0x3F);
    }
    pos += length;
    return cp;
  }

}  // namespace telnetica::utf8
