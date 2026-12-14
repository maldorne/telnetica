#include <doctest/doctest.h>

#include "core/config/settings.hpp"
#include "core/model/font_size.hpp"

using telnetica::biggerFontSize;
using telnetica::smallerFontSize;

TEST_CASE("bigger and smaller move one step") {
  CHECK(biggerFontSize(13) == 14);
  CHECK(biggerFontSize(16) == 18);
  CHECK(smallerFontSize(13) == 12);
  CHECK(smallerFontSize(18) == 16);
}

TEST_CASE("a size between steps moves to the nearest step that way") {
  CHECK(biggerFontSize(17) == 18);
  CHECK(smallerFontSize(17) == 16);
}

TEST_CASE("sizes stop at the limits") {
  CHECK(biggerFontSize(telnetica::config::kMaxFontSize) == telnetica::config::kMaxFontSize);
  CHECK(smallerFontSize(telnetica::config::kMinFontSize) == telnetica::config::kMinFontSize);
}
