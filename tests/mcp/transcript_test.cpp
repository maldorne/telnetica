#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "core/config/files.hpp"
#include "core/mcp/token.hpp"
#include "core/mcp/transcript.hpp"
#include "support/temp_dir.hpp"

namespace mcp = telnetica::mcp;
using Lines   = std::vector<std::string>;

TEST_CASE("transcript: lines since a point, with the partial line") {
  mcp::Transcript t;
  t.append("one");
  const auto mark = t.end();
  CHECK(mark == 1);
  t.setPartial("> ");
  t.append("> look");
  t.append("A room.");
  t.setPartial("HP> ");
  const auto s = t.since(mark);
  CHECK(s.first == 1);
  CHECK(s.lines == Lines{"> look", "A room."});
  CHECK(s.partial == "HP> ");
  CHECK(s.end == 3);
}

TEST_CASE("transcript: a completed line ends the partial one") {
  mcp::Transcript t;
  t.setPartial("Name: ");
  t.append("Name: Mira");
  CHECK(t.since(0).partial.empty());
  t.setPartial("Password: ");
  t.commitPartial();
  CHECK(t.since(0).lines == Lines{"Name: Mira", "Password: "});
  CHECK(t.since(0).partial.empty());
}

TEST_CASE("transcript: keeps its capacity, dropping the oldest") {
  mcp::Transcript t(3);
  for (int i = 0; i < 5; ++i)
    t.append(std::to_string(i));
  const auto s = t.since(0);
  CHECK(s.first == 2);
  CHECK(s.lines == Lines{"2", "3", "4"});
  CHECK(t.since(4).lines == Lines{"4"});
  CHECK(t.since(9).lines.empty());
}

TEST_CASE("transcript: the last lines count the partial line") {
  mcp::Transcript t;
  for (int i = 0; i < 5; ++i)
    t.append(std::to_string(i));
  CHECK(t.last(2).lines == Lines{"3", "4"});
  t.setPartial("> ");
  const auto s = t.last(2);
  CHECK(s.lines == Lines{"4"});
  CHECK(s.partial == "> ");
  CHECK(t.last(100).lines.size() == 5);
}

TEST_CASE("transcript: connected follows the app") {
  mcp::Transcript t;
  CHECK_FALSE(t.connected());
  t.setConnected(true);
  CHECK(t.connected());
}

TEST_CASE("keepTail keeps the end and whole characters") {
  bool cut = true;
  CHECK(mcp::keepTail("hello", 10, &cut) == "hello");
  CHECK_FALSE(cut);
  CHECK(mcp::keepTail("hello", 3, &cut) == "llo");
  CHECK(cut);
  // "ñ" is two bytes: half of it is never kept.
  CHECK(mcp::keepTail("a\xC3\xB1"
                      "b",
                      2) == "b");
  CHECK(mcp::keepTail("a\xC3\xB1"
                      "b",
                      3) == "\xC3\xB1"
                            "b");
}

TEST_CASE("token: 32 random bytes in hex, a new one each time") {
  const auto a = mcp::randomHex(mcp::kTokenBytes);
  const auto b = mcp::randomHex(mcp::kTokenBytes);
  CHECK(a.size() == 64);
  CHECK(a.find_first_not_of("0123456789abcdef") == std::string::npos);
  CHECK(a != b);
}

TEST_CASE("token: compared whole") {
  CHECK(mcp::secretsEqual("abc", "abc"));
  CHECK_FALSE(mcp::secretsEqual("abc", "abd"));
  CHECK_FALSE(mcp::secretsEqual("abc", "ab"));
  CHECK_FALSE(mcp::secretsEqual("", "a"));
}

TEST_CASE("token: kept in the password store and reused") {
  test_support::TempDir                 dir;
  telnetica::secrets::MemorySecretStore store;
  const auto first = mcp::loadOrCreateToken(store, dir / "agent-token");
  REQUIRE(first);
  CHECK(first->size() == 64);
  CHECK(store.size() == 1);
  CHECK(**store.get(mcp::kTokenStoreId, mcp::kTokenStoreName) == *first);
  CHECK(mcp::loadOrCreateToken(store, dir / "agent-token") == first);
  CHECK_FALSE(std::filesystem::exists(dir / "agent-token"));
  const auto second = mcp::regenerateToken(store, dir / "agent-token");
  REQUIRE(second);
  CHECK(*second != *first);
  CHECK(mcp::loadOrCreateToken(store, dir / "agent-token") == second);
}

TEST_CASE("token: in a private file when there is no password store") {
  test_support::TempDir             dir;
  telnetica::secrets::NoSecretStore store;
  const auto                        file  = dir / "agent-token";
  const auto                        first = mcp::loadOrCreateToken(store, file);
  REQUIRE(first);
  CHECK(telnetica::config::readFile(file) == *first + "\n");
#ifndef _WIN32
  using std::filesystem::perms;
  CHECK((std::filesystem::status(file).permissions() & perms::all) ==
        (perms::owner_read | perms::owner_write));
#endif
  CHECK(mcp::loadOrCreateToken(store, file) == first);
  // A file that is not a token is replaced.
  REQUIRE(telnetica::config::writeFileAtomic(file, "nope\n"));
  const auto replaced = mcp::loadOrCreateToken(store, file);
  REQUIRE(replaced);
  CHECK(*replaced != *first);
  CHECK(replaced->size() == 64);
}
