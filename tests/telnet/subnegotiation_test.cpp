#include <doctest/doctest.h>

#include "telnet/helpers.hpp"

using namespace telnet_test;
namespace cmd = telnet::cmd;
namespace opt = telnet::opt;

TEST_CASE("a subnegotiation arrives whole, with IAC unescaped") {
  telnet::Parser p(clientPolicy());
  auto r = feed(p, bytes({cmd::Iac, cmd::Sb, opt::Gmcp}) + "x" +
                       bytes({cmd::Iac, cmd::Iac}) + "y" +
                       bytes({cmd::Iac, cmd::Se}));
  REQUIRE(r.events.size() == 1);
  CHECK(r.events[0] ==
        telnet::Event{telnet::SubnegotiationEvent{opt::Gmcp, "x\xff" "y"}});
}

TEST_CASE("a subnegotiation cut short by a command is dropped") {
  telnet::Parser p(clientPolicy());
  auto r = feed(p, bytes({cmd::Iac, cmd::Sb, opt::TerminalType}) + "partial" +
                       bytes({cmd::Iac, cmd::Ga}) + "text");
  REQUIRE(r.events.size() == 2);
  CHECK(r.events[0] == telnet::Event{telnet::CommandEvent{cmd::Ga}});
  CHECK(r.events[1] == telnet::Event{telnet::DataEvent{"text"}});
}

TEST_CASE("an oversized subnegotiation is dropped") {
  telnet::Parser    p(clientPolicy());
  const std::string big(telnet::Parser::maxSubnegotiation + 10, 'x');
  auto r = feed(p, bytes({cmd::Iac, cmd::Sb, opt::Gmcp}) + big +
                       bytes({cmd::Iac, cmd::Se}) + "after");
  REQUIRE(r.events.size() == 1);
  CHECK(dataOf(r.events) == "after");
}

TEST_CASE("any split of the input gives the same result") {
  const std::string stream =
      "Hello" + bytes({cmd::Iac, cmd::Ga}) + "\r" + std::string(1, '\0') +
      "x" + bytes({cmd::Iac, cmd::Iac}) +
      bytes({cmd::Iac, cmd::Will, opt::Echo}) +
      bytes({cmd::Iac, cmd::Sb, opt::Gmcp}) + "a" +
      bytes({cmd::Iac, cmd::Iac, cmd::Iac, cmd::Se}) + "end";

  telnet::Parser whole(clientPolicy());
  const auto     expected = feed(whole, stream);

  for (std::size_t cut = 0; cut <= stream.size(); ++cut) {
    telnet::Parser p(clientPolicy());
    auto           a = feed(p, stream.substr(0, cut));
    auto           b = feed(p, stream.substr(cut));
    a.events.insert(a.events.end(), b.events.begin(), b.events.end());
    CAPTURE(cut);
    CHECK(merged(a.events) == merged(expected.events));
    CHECK(a.reply + b.reply == expected.reply);
  }
}

TEST_CASE("a subnegotiation of exactly the maximum size is delivered") {
  telnet::Parser    p(clientPolicy());
  const std::string exact(telnet::Parser::maxSubnegotiation, 'x');
  auto r = feed(p, bytes({cmd::Iac, cmd::Sb, opt::Gmcp}) + exact +
                       bytes({cmd::Iac, cmd::Se}));
  REQUIRE(r.events.size() == 1);
  CHECK(r.events[0] ==
        telnet::Event{telnet::SubnegotiationEvent{opt::Gmcp, exact}});
}

TEST_CASE("one byte over the maximum drops it and the next one still arrives") {
  telnet::Parser    p(clientPolicy());
  const std::string over(telnet::Parser::maxSubnegotiation + 1, 'x');
  auto r = feed(p, bytes({cmd::Iac, cmd::Sb, opt::Gmcp}) + over +
                       bytes({cmd::Iac, cmd::Se, cmd::Iac, cmd::Sb,
                              opt::Gmcp}) +
                       "ok" + bytes({cmd::Iac, cmd::Se}));
  REQUIRE(r.events.size() == 1);
  CHECK(r.events[0] ==
        telnet::Event{telnet::SubnegotiationEvent{opt::Gmcp, "ok"}});
}

TEST_CASE("IAC SB IAC SE does not swallow what follows") {
  telnet::Parser p(clientPolicy());
  auto r = feed(p, bytes({cmd::Iac, cmd::Sb, cmd::Iac, cmd::Se}) + "abc");
  CHECK(dataOf(r.events) == "abc");
  CHECK(r.reply.empty());
}

TEST_CASE("IAC in the option position is handled as a normal IAC") {
  telnet::Parser p(clientPolicy());
  auto r = feed(p, bytes({cmd::Iac, cmd::Sb, cmd::Iac, cmd::Ga}) + "abc");
  REQUIRE(r.events.size() == 2);
  CHECK(r.events[0] == telnet::Event{telnet::CommandEvent{cmd::Ga}});
  CHECK(r.events[1] == telnet::Event{telnet::DataEvent{"abc"}});
}

TEST_CASE("an empty subnegotiation is delivered with no payload") {
  telnet::Parser p(clientPolicy());
  auto r = feed(p, bytes({cmd::Iac, cmd::Sb, opt::Gmcp, cmd::Iac, cmd::Se}) +
                       "abc");
  REQUIRE(r.events.size() == 2);
  CHECK(r.events[0] ==
        telnet::Event{telnet::SubnegotiationEvent{opt::Gmcp, ""}});
  CHECK(r.events[1] == telnet::Event{telnet::DataEvent{"abc"}});
}

TEST_CASE("a lone IAC SE in data is ignored") {
  telnet::Parser p(clientPolicy());
  auto r = feed(p, "a" + bytes({cmd::Iac, cmd::Se}) + "b");
  CHECK(dataOf(r.events) == "ab");
  CHECK(r.events.size() == 1);
}

TEST_CASE("IAC and an ordinary byte inside a subnegotiation drops it") {
  telnet::Parser p(clientPolicy());
  auto r = feed(p, bytes({cmd::Iac, cmd::Sb, opt::Gmcp}) + "part" +
                       bytes({cmd::Iac, 0}) + "text");
  REQUIRE(r.events.size() == 1);
  CHECK(r.events[0] == telnet::Event{telnet::DataEvent{"text"}});

  telnet::Parser q(clientPolicy());
  auto r2 = feed(q, bytes({cmd::Iac, cmd::Sb, opt::Gmcp}) + "part" +
                        bytes({cmd::Iac, 238}) + "text");
  CHECK(dataOf(r2.events) == "text");
  CHECK(r2.events.size() == 1);
}

TEST_CASE("a new subnegotiation inside an unfinished one replaces it") {
  telnet::Parser p(clientPolicy());
  auto r = feed(p, bytes({cmd::Iac, cmd::Sb, opt::TerminalType}) + "lost" +
                       bytes({cmd::Iac, cmd::Sb, opt::Gmcp}) + "kept" +
                       bytes({cmd::Iac, cmd::Se}));
  REQUIRE(r.events.size() == 1);
  CHECK(r.events[0] ==
        telnet::Event{telnet::SubnegotiationEvent{opt::Gmcp, "kept"}});
}
