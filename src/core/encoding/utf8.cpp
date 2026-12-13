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
    unsigned char lower = 0x80, upper = 0xBF;
    if (b0 >= 0xC2 && b0 <= 0xDF) {
      length = 2;
      cp     = b0 & 0x1F;
    } else if (b0 >= 0xE0 && b0 <= 0xEF) {
      length = 3;
      cp     = b0 & 0x0F;
      if (b0 == 0xE0)
        lower = 0xA0;
      else if (b0 == 0xED)
        upper = 0x9F;
    } else if (b0 >= 0xF0 && b0 <= 0xF4) {
      length = 4;
      cp     = b0 & 0x07;
      if (b0 == 0xF0)
        lower = 0x90;
      else if (b0 == 0xF4)
        upper = 0x8F;
    } else {
      ++pos;
      return U'\uFFFD';
    }
    std::size_t used = 1;
    for (std::size_t i = 1; i < length; ++i) {
      if (pos + i >= text.size())
        break;
      const auto b = static_cast<unsigned char>(text[pos + i]);
      if (b < lower || b > upper) {
        pos += used;
        return U'\uFFFD';
      }
      lower = 0x80;
      upper = 0xBF;
      cp    = (cp << 6) | (b & 0x3F);
      ++used;
    }
    pos += used;
    return used == length ? cp : U'\uFFFD';
  }

}  // namespace telnetica::utf8
