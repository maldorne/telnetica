#include "core/text/words.hpp"

#include <vector>

#include "core/encoding/utf8.hpp"

namespace telnetica {

  namespace {
    enum class Kind { Space, Word, Other };

    Kind kindOf(char32_t cp) {
      if (cp == U' ' || cp == U'\t' || cp == 0xA0 || cp == 0x3000 ||
          (cp >= 0x2000 && cp <= 0x200B))
        return Kind::Space;
      if ((cp >= U'0' && cp <= U'9') || (cp >= U'a' && cp <= U'z') ||
          (cp >= U'A' && cp <= U'Z') || cp == U'_')
        return Kind::Word;
      // Beyond ASCII, everything but punctuation and symbols in the Latin-1
      // and general punctuation blocks is taken as part of a word.
      if (cp >= 0x80 && !(cp >= 0xA1 && cp <= 0xBF) && cp != 0xD7 && cp != 0xF7 &&
          !(cp >= 0x2010 && cp <= 0x206F) && cp != 0xFFFD)
        return Kind::Word;
      return Kind::Other;
    }
  }  // namespace

  std::pair<std::size_t, std::size_t> wordAt(std::string_view text, std::size_t offset) {
    struct Char {
      std::size_t begin, end;
      Kind        kind;
    };
    std::vector<Char> chars;
    for (std::size_t pos = 0; pos < text.size();) {
      const std::size_t begin = pos;
      const char32_t    cp    = utf8::next(text, pos);
      chars.push_back({begin, pos, kindOf(cp)});
    }
    if (chars.empty())
      return {0, 0};
    std::size_t i = 0;
    while (i + 1 < chars.size() && chars[i].end <= offset)
      ++i;
    const Kind kind = chars[i].kind;
    if (kind == Kind::Other)
      return {chars[i].begin, chars[i].end};
    std::size_t first = i, last = i;
    while (first > 0 && chars[first - 1].kind == kind)
      --first;
    while (last + 1 < chars.size() && chars[last + 1].kind == kind)
      ++last;
    return {chars[first].begin, chars[last].end};
  }

}  // namespace telnetica
