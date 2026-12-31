#include <doctest/doctest.h>

#include <chrono>

#include "core/config/toml_file.hpp"

using namespace telnetica::config;
using namespace std::chrono;

TEST_CASE("a time survives the trip through TOML to the second") {
  const auto t    = sys_days{2026y / December / 31} + 18h + 4min + 35s;
  const auto back = fromTomlTime(toTomlTime(t + 400ms));
  REQUIRE(back);
  CHECK(*back == t);
}

TEST_CASE("a TOML time with an offset is placed in UTC") {
  const toml::date_time dt{toml::date{2026, 12, 31}, toml::time{19, 0, 0},
                           toml::time_offset{1, 0}};
  CHECK(fromTomlTime(dt) == sys_days{2026y / December / 31} + 18h);
}

TEST_CASE("a local TOML time or a bad date cannot be placed") {
  CHECK_FALSE(fromTomlTime(
      toml::date_time{toml::date{2026, 12, 31}, toml::time{18, 0, 0}}));
  CHECK_FALSE(fromTomlTime(toml::date_time{
      toml::date{2026, 2, 30}, toml::time{0, 0, 0}, toml::time_offset{}}));
}
