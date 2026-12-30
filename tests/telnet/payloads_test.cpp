#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "telnet/helpers.hpp"
#include "telnet/payloads.hpp"

using namespace telnet_test;
namespace cmd = telnet::cmd;
namespace opt = telnet::opt;

TEST_CASE("NAWS carries width and height as 16-bit big-endian numbers") {
  CHECK(telnet::nawsPayload(80, 24) == bytes({0, 80, 0, 24}));
  CHECK(telnet::nawsPayload(300, 1) == bytes({1, 44, 0, 1}));
  CHECK(telnet::nawsPayload(70000, 255) == bytes({255, 255, 0, 255}));
}

TEST_CASE("NAWS with byte 255 is escaped when sent") {
  std::string out;
  telnet::Parser::subnegotiationBytes(opt::WindowSize,
                                      telnet::nawsPayload(255, 24), out);
  CHECK(out == bytes({cmd::Iac, cmd::Sb, opt::WindowSize, 0, 255, 255, 0, 24,
                      cmd::Iac, cmd::Se}));
}

TEST_CASE("a NAWS payload is read back") {
  const auto size = telnet::parseNaws(bytes({1, 44, 0, 24}));
  REQUIRE(size);
  CHECK(size->width == 300);
  CHECK(size->height == 24);
  CHECK_FALSE(telnet::parseNaws(bytes({0, 80, 0})));
  CHECK_FALSE(telnet::parseNaws(""));
}

TEST_CASE("TTYPE SEND is recognised and IS carries the name") {
  CHECK(telnet::isTerminalTypeSend(bytes({telnet::ttype::Send})));
  CHECK_FALSE(telnet::isTerminalTypeSend(bytes({telnet::ttype::Is})));
  CHECK_FALSE(telnet::isTerminalTypeSend(""));
  CHECK(telnet::terminalTypeIs("XTERM") ==
        bytes({telnet::ttype::Is}) + "XTERM");
  CHECK(telnet::parseTerminalTypeIs(bytes({telnet::ttype::Is}) + "MTTS 9") ==
        "MTTS 9");
  CHECK_FALSE(telnet::parseTerminalTypeIs(bytes({telnet::ttype::Send})));
}

TEST_CASE("the terminal type cycle repeats its last name") {
  telnet::TerminalTypeCycle cycle({"ONE", "TWO", "THREE"});
  CHECK(cycle.next() == "ONE");
  CHECK(cycle.next() == "TWO");
  CHECK(cycle.next() == "THREE");
  CHECK(cycle.next() == "THREE");
  cycle.reset();
  CHECK(cycle.next() == "ONE");
  telnet::TerminalTypeCycle empty({});
  CHECK(empty.next() == "");
}

TEST_CASE("a CHARSET request lists the charsets after the separator") {
  const auto r = telnet::parseCharsetRequest(bytes({telnet::charset::Request}) +
                                             ";UTF-8;ISO-8859-1");
  REQUIRE(r);
  CHECK(*r == std::vector<std::string>{"UTF-8", "ISO-8859-1"});

  const auto space = telnet::parseCharsetRequest(
      bytes({telnet::charset::Request}) + " UTF-8 latin1");
  REQUIRE(space);
  CHECK(*space == std::vector<std::string>{"UTF-8", "latin1"});
}

TEST_CASE(
    "a CHARSET request skips empty names and the translation table version") {
  const auto r =
      telnet::parseCharsetRequest(bytes({telnet::charset::Request}) +
                                  "[TTABLE]" + bytes({1}) + ";;KOI8-R;");
  REQUIRE(r);
  CHECK(*r == std::vector<std::string>{"KOI8-R"});
}

TEST_CASE("malformed CHARSET requests are not requests") {
  CHECK_FALSE(telnet::parseCharsetRequest(""));
  CHECK_FALSE(telnet::parseCharsetRequest(bytes({telnet::charset::Request})));
  CHECK_FALSE(telnet::parseCharsetRequest(bytes({telnet::charset::Accepted}) +
                                          "UTF-8"));
  CHECK_FALSE(telnet::parseCharsetRequest(bytes({telnet::charset::Request}) +
                                          "[TTABLE]"));
  const auto onlySeparator =
      telnet::parseCharsetRequest(bytes({telnet::charset::Request}) + ";");
  REQUIRE(onlySeparator);
  CHECK(onlySeparator->empty());
}

TEST_CASE("CHARSET answers and their parsing") {
  CHECK(telnet::charsetAccepted("UTF-8") ==
        bytes({telnet::charset::Accepted}) + "UTF-8");
  CHECK(telnet::charsetRejected() == bytes({telnet::charset::Rejected}));
  CHECK(telnet::charsetRequest({"UTF-8", "latin1"}) ==
        bytes({telnet::charset::Request}) + ";UTF-8;latin1");

  const auto accepted =
      telnet::parseCharsetReply(telnet::charsetAccepted("UTF-8"));
  REQUIRE(accepted);
  CHECK(accepted->accepted);
  CHECK(accepted->charset == "UTF-8");
  const auto rejected = telnet::parseCharsetReply(telnet::charsetRejected());
  REQUIRE(rejected);
  CHECK_FALSE(rejected->accepted);
  CHECK_FALSE(
      telnet::parseCharsetReply(bytes({telnet::charset::Request}) + ";x"));
}

TEST_CASE("a request built by the helper parses back") {
  const auto r =
      telnet::parseCharsetRequest(telnet::charsetRequest({"a", "b", "c"}));
  REQUIRE(r);
  CHECK(*r == std::vector<std::string>{"a", "b", "c"});
}
