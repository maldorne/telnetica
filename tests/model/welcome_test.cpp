#include <doctest/doctest.h>

#include <chrono>

#include "core/model/welcome.hpp"

using namespace telnetica;
using namespace std::chrono;

namespace {
  config::Mud mud(std::string name) {
    config::Mud m;
    m.id   = name;
    m.name = std::move(name);
    m.host = "h.example.org";
    return m;
  }
  const auto kNow = sys_days{2026y / December / 31} + 18h;
}  // namespace

TEST_CASE("saved MUDs: most recent first, then the rest by name") {
  auto a                           = mud("Zed");
  a.lastConnected                  = kNow - 24h;
  auto b                           = mud("ápex");
  auto c                           = mud("Mid");
  c.lastConnected                  = kNow - 1h;
  auto                           d = mud("beta");
  const std::vector<config::Mud> all{a, b, c, d};
  std::vector<std::string>       names;
  for (const auto *m : byRecentUse(all))
    names.push_back(m->name);
  CHECK(names == std::vector<std::string>{"Mid", "Zed", "ápex", "beta"});
}

TEST_CASE("how long ago, in calendar days") {
  constexpr auto utc = 0s;
  CHECK(ago(std::nullopt, kNow, utc).unit == AgoUnit::Never);
  CHECK(ago(kNow - 5min, kNow, utc).unit == AgoUnit::Today);
  CHECK(ago(kNow - 20h, kNow, utc).unit == AgoUnit::Yesterday);
  auto three = ago(kNow - 3 * 24h, kNow, utc);
  CHECK(three.unit == AgoUnit::Days);
  CHECK(three.count == 3);
  auto twoWeeks = ago(kNow - 15 * 24h, kNow, utc);
  CHECK(twoWeeks.unit == AgoUnit::Weeks);
  CHECK(twoWeeks.count == 2);
  auto months = ago(kNow - 70 * 24h, kNow, utc);
  CHECK(months.unit == AgoUnit::Months);
  CHECK(months.count == 2);
  auto years = ago(kNow - 800 * 24h, kNow, utc);
  CHECK(years.unit == AgoUnit::Years);
  CHECK(years.count == 2);
  // A clock set back: never in the future.
  CHECK(ago(kNow + 48h, kNow, utc).unit == AgoUnit::Today);
}

TEST_CASE("the character offered: the last one, else the first") {
  auto m = mud("M");
  CHECK(defaultCharacter(m) == "");
  m.characters = {{.name = "Ana"}, {.name = "Bo"}};
  CHECK(defaultCharacter(m) == "Ana");  // never connected
  m.lastConnected = kNow;
  m.lastCharacter = "bo";
  CHECK(defaultCharacter(m) == "Bo");  // ignoring case, as saved
  m.lastCharacter = "";
  CHECK(defaultCharacter(m) == "");  // last time with none
  m.lastCharacter = "Gone";
  CHECK(defaultCharacter(m) == "Ana");  // removed since
}

TEST_CASE("the address shown under a MUD's name") {
  auto m = mud("M");
  m.port = 4000;
  CHECK(addressText(m) == "h.example.org:4000");
  m.transport = TransportKind::Tls;
  CHECK(addressText(m) == "h.example.org:4000 · TLS");
  m.transport = TransportKind::Wss;
  m.path      = "/ws";
  CHECK(addressText(m) == "h.example.org:4000/ws · wss");
}

TEST_CASE("how long ago, by the local calendar") {
  const auto now = system_clock::now();
  CHECK(ago(std::nullopt, now).unit == AgoUnit::Never);
  CHECK(ago(now, now).unit == AgoUnit::Today);
  // Two days back is at least one calendar day in any zone, DST or not.
  CHECK(ago(now - 48h, now).unit == AgoUnit::Days);
}

TEST_CASE("how long ago, with an offset from UTC") {
  // Connected at 16:00 UTC, asked at 18:00 UTC.
  CHECK(ago(kNow - 2h, kNow, 5h).unit == AgoUnit::Today);      // 21:00, 23:00
  CHECK(ago(kNow - 2h, kNow, 7h).unit == AgoUnit::Yesterday);  // 23:00, 01:00
  CHECK(ago(kNow - 2h, kNow, 9h).unit == AgoUnit::Today);      // 01:00, 03:00
}
