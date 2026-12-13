#include <doctest/doctest.h>

#include "core/encoding/encoding.hpp"

using telnetica::encoding::charWidth;

TEST_CASE("character widths follow Unicode data") {
  CHECK(charWidth(U'a') == 1);
  CHECK(charWidth(U'é') == 1);
  CHECK(charWidth(U'\u0301') == 0);  // combining acute accent
  CHECK(charWidth(U'\u200B') == 0);  // zero width space
  CHECK(charWidth(U'一') == 2);   // CJK ideograph
  CHECK(charWidth(U'Ａ') == 2);   // fullwidth A
  CHECK(charWidth(U'\U0001F600') == 2);  // emoji
  CHECK(charWidth(U'\n') == 0);
  CHECK(charWidth(U'─') == 1);   // box drawing
}

TEST_CASE("joiners, Hangul jamo and unassigned CJK points") {
  CHECK(charWidth(U'\u200D') == 0);      // zero width joiner
  CHECK(charWidth(U'\uFE0F') == 0);      // variation selector 16
  CHECK(charWidth(U'\u1160') == 0);      // Hangul jungseong filler
  CHECK(charWidth(U'\uD7B0') == 0);      // Hangul Jamo Extended-B
  CHECK(charWidth(U'\uD7FF') == 0);
  CHECK(charWidth(U'\U0002A6E0') == 2);  // unassigned, CJK Extension B block
  CHECK(charWidth(U'\U0003FFFD') == 2);
}
