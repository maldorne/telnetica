#include <doctest/doctest.h>

#include <string>

#include "core/config/files.hpp"
#include "core/config/known_hosts.hpp"
#include "support/temp_dir.hpp"

using namespace telnetica::config;

namespace {

  // A valid fingerprint whose first byte is `first`.
  std::string fingerprint(const char *first = "AB") {
    std::string f = first;
    for (int i = 1; i < 32; ++i)
      f += ":0" + std::to_string(i % 10);
    return f;
  }

}  // namespace

TEST_CASE("a pinned key is saved and found again, host case ignored") {
  test_support::TempDir dir;
  KnownHosts            hosts(dir / "known_hosts.toml");
  CHECK(hosts.load().empty());
  CHECK_FALSE(hosts.find("mud.example.org", 4443));
  CHECK(hosts.add({.host        = "MUD.example.org",
                   .port        = 4443,
                   .fingerprint = fingerprint(),
                   .firstSeen   = "2026-12-30"}));

  KnownHosts again(dir / "known_hosts.toml");
  CHECK(again.load().empty());
  const auto found = again.find("mud.EXAMPLE.org", 4443);
  REQUIRE(found);
  CHECK(found->host == "mud.example.org");
  CHECK(found->fingerprint == fingerprint());
  CHECK(found->firstSeen == "2026-12-30");
  CHECK_FALSE(again.find("mud.example.org", 4444));
  const auto text = readFile(dir / "known_hosts.toml");
  REQUIRE(text);
  CHECK(text->find("[[server]]") != std::string::npos);
  CHECK(text->find("first_seen = 2026-12-30") != std::string::npos);
}

TEST_CASE("a new pin is dated today and replaces the old one for its server") {
  test_support::TempDir dir;
  KnownHosts            hosts(dir / "known_hosts.toml");
  hosts.load();
  hosts.add({.host = "a", .port = 1, .fingerprint = fingerprint("AA")});
  hosts.add({.host = "a", .port = 1, .fingerprint = fingerprint("BB")});
  REQUIRE(hosts.all().size() == 1);
  CHECK(hosts.all()[0].fingerprint == fingerprint("BB"));
  CHECK(hosts.all()[0].firstSeen == today());
  CHECK(today().size() == 10);
}

TEST_CASE("pins are listed by host and port and can be removed") {
  test_support::TempDir dir;
  KnownHosts            hosts(dir / "known_hosts.toml");
  hosts.load();
  int       changes = 0;
  const int token   = hosts.subscribe([&] { ++changes; });
  hosts.add({.host = "zeta.org", .port = 992, .fingerprint = fingerprint()});
  hosts.add({.host = "alpha.org", .port = 4443, .fingerprint = fingerprint()});
  hosts.add({.host = "alpha.org", .port = 992, .fingerprint = fingerprint()});
  const auto all = hosts.all();
  REQUIRE(all.size() == 3);
  CHECK(all[0].host == "alpha.org");
  CHECK(all[0].port == 992);
  CHECK(all[2].host == "zeta.org");
  CHECK(hosts.remove("ALPHA.org", 992));
  CHECK_FALSE(hosts.remove("alpha.org", 992));
  CHECK(changes == 4);
  hosts.unsubscribe(token);
  hosts.remove("zeta.org", 992);
  CHECK(changes == 4);

  KnownHosts again(dir / "known_hosts.toml");
  again.load();
  REQUIRE(again.all().size() == 1);
  CHECK(again.all()[0].host == "alpha.org");
}

TEST_CASE("entries that cannot be used are reported and left out") {
  test_support::TempDir dir;
  REQUIRE(
      writeFileAtomic(dir / "known_hosts.toml", "[[server]]\n"
                                                "host = \"good.org\"\n"
                                                "port = 4443\n"
                                                "fingerprint = \"" +
                                                    fingerprint() +
                                                    "\"\n"
                                                    "[[server]]\n"
                                                    "host = \"short.org\"\n"
                                                    "port = 4443\n"
                                                    "fingerprint = \"AB:CD\"\n"
                                                    "[[server]]\n"
                                                    "host = \"\"\n"
                                                    "port = 4443\n"
                                                    "fingerprint = \"" +
                                                    fingerprint() +
                                                    "\"\n"
                                                    "[[server]]\n"
                                                    "host = \"noport.org\"\n"
                                                    "fingerprint = \"" +
                                                    fingerprint() + "\"\n"));
  KnownHosts hosts(dir / "known_hosts.toml");
  const auto problems = hosts.load();
  REQUIRE(problems.size() == 3);
  CHECK(problems[0].code == ProblemCode::BadValue);
  CHECK(problems[0].line == 8);
  CHECK(problems[1].code == ProblemCode::MissingHost);
  CHECK(problems[2].code == ProblemCode::BadPort);
  REQUIRE(hosts.all().size() == 1);
  CHECK(hosts.all()[0].host == "good.org");
  CHECK(hosts.all()[0].firstSeen.empty());
}

TEST_CASE("a file that cannot be parsed is reported and never overwritten") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "known_hosts.toml", "[[server]\n"));
  KnownHosts hosts(dir / "known_hosts.toml");
  const auto problems = hosts.load();
  REQUIRE(problems.size() == 1);
  CHECK(problems[0].code == ProblemCode::Parse);
  CHECK_FALSE(
      hosts.add({.host = "a", .port = 1, .fingerprint = fingerprint()}));
  CHECK(hosts.find("a", 1));  // kept for this run
  CHECK(*readFile(dir / "known_hosts.toml") == "[[server]\n");
}
