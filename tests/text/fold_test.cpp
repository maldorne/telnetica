#include <doctest/doctest.h>

#include "core/text/fold.hpp"

using telnetica::foldForSearch;
using telnetica::trimAscii;

TEST_CASE("folding lowers case and removes accents") {
  CHECK(foldForSearch("Maldorne") == "maldorne");
  CHECK(foldForSearch("Ñandú") == "nandu");
  CHECK(foldForSearch("ÉBANO Çà") == "ebano ca");
  CHECK(foldForSearch("Łódź") == "lodz");
}

TEST_CASE("letters without a single base letter expand") {
  CHECK(foldForSearch("Straße") == "strasse");
  CHECK(foldForSearch("Æon Œuvre") == "aeon oeuvre");
  CHECK(foldForSearch("Þing") == "thing");
}

TEST_CASE("Greek and Cyrillic capitals are lowered") {
  CHECK(foldForSearch("ΩΜΕΓΑ") == "ωμεγα");
  CHECK(foldForSearch("МОСКВА Ёж") == "москва ёж");
}

TEST_CASE("other text is kept as it is") {
  CHECK(foldForSearch("3 × 4 ÷ 2") == "3 × 4 ÷ 2");
  CHECK(foldForSearch("日本 🙂") == "日本 🙂");
  CHECK(foldForSearch("") == "");
}

TEST_CASE("trimming removes ASCII space at both ends only") {
  CHECK(trimAscii("  a b \t\n") == "a b");
  CHECK(trimAscii("   ") == "");
  CHECK(trimAscii("x") == "x");
}
