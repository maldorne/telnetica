#include <doctest/doctest.h>

#include <climits>

#include "core/model/number_field.hpp"

using telnetica::parseClamped;

TEST_CASE("a number in range is taken as typed") {
  CHECK(parseClamped("13", 9, 32) == 13);
  CHECK(parseClamped("20000", 1000, 200000) == 20000);
  CHECK(parseClamped("+14", 9, 32) == 14);
}

TEST_CASE("surrounding spaces are ignored") {
  CHECK(parseClamped("  18\t", 9, 32) == 18);
  CHECK(parseClamped("\n12 ", 9, 32) == 12);
}

TEST_CASE("a number out of range goes to the nearest limit") {
  CHECK(parseClamped("4", 9, 32) == 9);
  CHECK(parseClamped("0", 9, 32) == 9);
  CHECK(parseClamped("-5", 9, 32) == 9);
  CHECK(parseClamped("100", 9, 32) == 32);
  CHECK(parseClamped("999999999999999999999999", 9, 32) == 32);
  CHECK(parseClamped("-999999999999999999999999", 9, 32) == 9);
}

TEST_CASE("negative ranges and the extremes of the type") {
  CHECK(parseClamped("-3", -10, 10) == -3);
  CHECK(parseClamped("-0", -10, 10) == 0);
  CHECK(parseClamped("-20", -10, 10) == -10);
  CHECK(parseClamped("5", -10, -2) == -2);
  CHECK(parseClamped("9223372036854775807", 0, LLONG_MAX) == LLONG_MAX);
  CHECK(parseClamped("-9223372036854775808", LLONG_MIN, 0) == LLONG_MIN);
}

TEST_CASE("text that is not a whole number gives nothing") {
  CHECK_FALSE(parseClamped("", 9, 32).has_value());
  CHECK_FALSE(parseClamped("   ", 9, 32).has_value());
  CHECK_FALSE(parseClamped("abc", 9, 32).has_value());
  CHECK_FALSE(parseClamped("12a", 9, 32).has_value());
  CHECK_FALSE(parseClamped("1 2", 9, 32).has_value());
  CHECK_FALSE(parseClamped("13.5", 9, 32).has_value());
  CHECK_FALSE(parseClamped("-", 9, 32).has_value());
  CHECK_FALSE(parseClamped("+-3", 9, 32).has_value());
}
