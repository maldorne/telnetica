#include <doctest/doctest.h>

#include "telnet/helpers.hpp"

using namespace telnet_test;
namespace cmd = telnet::cmd;
namespace opt = telnet::opt;

TEST_CASE("plain data passes through") {
  telnet::Parser p(clientPolicy());
  auto           r = feed(p, "Hello, world\r\n");
  CHECK(dataOf(r.events) == "Hello, world\r\n");
  CHECK(r.reply.empty());
}

TEST_CASE("IAC IAC is a literal 255 byte") {
  telnet::Parser p(clientPolicy());
  auto r = feed(p, "a" + bytes({cmd::Iac, cmd::Iac}) + "z");
  CHECK(dataOf(r.events) == "a\xff" "z");
}

TEST_CASE("CR NUL is a bare CR") {
  telnet::Parser p(clientPolicy());
  auto           r = feed(p, bytes({'a', '\r', 0, 'b'}));
  CHECK(dataOf(r.events) == "a\rb");
}

TEST_CASE("commands split the data around them") {
  telnet::Parser p(clientPolicy());
  auto r = feed(p, "HP> " + bytes({cmd::Iac, cmd::Ga}) + "next");
  REQUIRE(r.events.size() == 3);
  CHECK(r.events[0] == telnet::Event{telnet::DataEvent{"HP> "}});
  CHECK(r.events[1] == telnet::Event{telnet::CommandEvent{cmd::Ga}});
  CHECK(r.events[2] == telnet::Event{telnet::DataEvent{"next"}});
}

TEST_CASE("IAC followed by a byte that is no command is ignored") {
  telnet::Parser p(clientPolicy());
  auto           r = feed(p, "a" + bytes({cmd::Iac, 100}) + "z");
  REQUIRE(r.events.size() == 1);
  CHECK(dataOf(r.events) == "az");
}

TEST_CASE("escape doubles IAC") {
  std::string out;
  telnet::Parser::escape("a\xff" "z", out);
  CHECK(out == "a\xff\xff" "z");
}

TEST_CASE("subnegotiation bytes are framed and escaped") {
  std::string out;
  telnet::Parser::subnegotiationBytes(opt::Gmcp, "x\xff", out);
  CHECK(out == bytes({cmd::Iac, cmd::Sb, opt::Gmcp, 'x', 0xff, 0xff,
                      cmd::Iac, cmd::Se}));
}

TEST_CASE("command bytes are IAC plus the command") {
  std::string out;
  telnet::Parser::commandBytes(cmd::Ga, out);
  CHECK(out == bytes({cmd::Iac, cmd::Ga}));
}

TEST_CASE("CR at the end of a chunk and NUL at the start of the next is a bare CR") {
  telnet::Parser p(clientPolicy());
  auto           a = feed(p, "a\r");
  auto           b = feed(p, bytes({0}) + "b");
  CHECK(dataOf(a.events) + dataOf(b.events) == "a\rb");
}

TEST_CASE("CR LF passes through unchanged") {
  telnet::Parser p(clientPolicy());
  auto           a = feed(p, "a\r");
  auto           b = feed(p, "\nb");
  CHECK(dataOf(a.events) + dataOf(b.events) == "a\r\nb");
}
