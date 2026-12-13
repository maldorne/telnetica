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
