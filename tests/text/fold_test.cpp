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

TEST_CASE("decomposed accents fold like composed ones") {
  // "Ñandú" written as N + U+0303 and u + U+0301.
  CHECK(foldForSearch("N\xCC\x83" "andu\xCC\x81") == "nandu");
  CHECK(foldForSearch("E\xCC\x81" "bano") == foldForSearch("Ébano"));
  CHECK(foldForSearch("a\xCD\xAF" "b") == "ab");
}

TEST_CASE("decomposed Cyrillic letters keep their own letter") {
  // Ё as Е + U+0308 and й as и + U+0306.
  CHECK(foldForSearch("\xD0\x95\xCC\x88") == foldForSearch("Ё"));
  CHECK(foldForSearch("\xD0\xB8\xCC\x86") == "й");
  CHECK(foldForSearch("\xD0\x98\xCC\x86") == "й");
}

TEST_CASE("Greek accented letters fold to their base letter") {
  CHECK(foldForSearch("ΆΈΉΊΌΎΏ") == "αεηιουω");
  CHECK(foldForSearch("άέήίόύώ") == "αεηιουω");
  CHECK(foldForSearch("ΪΫϊϋΐΰ") == "ιυιυιυ");
  // Decomposed: Α + U+0301.
  CHECK(foldForSearch("\xCE\x91\xCC\x81") == foldForSearch("Ά"));
  // U+0387 (ano teleia) and unassigned U+038B are kept.
  CHECK(foldForSearch("\xCE\x87\xCE\x8B") == "\xCE\x87\xCE\x8B");
}

TEST_CASE("invalid UTF-8 becomes the replacement character") {
  CHECK(foldForSearch("a\xFF" "B") == "a\xEF\xBF\xBD" "b");
  CHECK(foldForSearch("\xC3") == "\xEF\xBF\xBD");
  CHECK(foldForSearch("\xE2\x82" "X") == "\xEF\xBF\xBD" "x");
}
