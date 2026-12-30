#include <doctest/doctest.h>

#include "telnet/helpers.hpp"

using namespace telnet_test;
namespace cmd = telnet::cmd;
namespace opt = telnet::opt;

// MCCP2: the bytes after IAC SB MCCP2 IAC SE are compressed, so the parser
// must stop right there and leave them to the caller.
namespace {

  const std::string start =
      bytes({cmd::Iac, cmd::Sb, opt::Mccp2, cmd::Iac, cmd::Se});

}  // namespace

TEST_CASE("feed reads everything when no stop is asked for") {
  telnet::Parser             p(clientPolicy());
  std::vector<telnet::Event> events;
  std::string                reply;
  const std::string          input = "before" + start + "after";
  CHECK(p.feed(input, events, reply) == input.size());
  CHECK(dataOf(events) == "beforeafter");
}

TEST_CASE("feed stops right after a subnegotiation it was told to stop at") {
  telnet::Parser p(clientPolicy());
  p.stopAfter(opt::Mccp2);
  std::vector<telnet::Event> events;
  std::string                reply;
  const std::string          input = "before" + start + "\x78\x9c compressed";
  const auto                 used  = p.feed(input, events, reply);
  CHECK(used == 6 + start.size());
  CHECK(input.substr(used) == "\x78\x9c compressed");
  REQUIRE(events.size() == 2);
  CHECK(events[0] == telnet::Event{telnet::DataEvent{"before"}});
  CHECK(events[1] ==
        telnet::Event{telnet::SubnegotiationEvent{opt::Mccp2, ""}});
}

TEST_CASE("the stop holds when the start is split across reads") {
  telnet::Parser p(clientPolicy());
  p.stopAfter(opt::Mccp2);
  std::vector<telnet::Event> events;
  std::string                reply;
  const std::string          first = "text" + start.substr(0, 3);
  CHECK(p.feed(first, events, reply) == first.size());
  const std::string second = start.substr(3) + "rest";
  CHECK(p.feed(second, events, reply) == 2);
  CHECK(merged(events).back() ==
        telnet::Event{telnet::SubnegotiationEvent{opt::Mccp2, ""}});
  // After the stop, the parser reads on normally.
  events.clear();
  CHECK(p.feed("rest", events, reply) == 4);
  CHECK(dataOf(events) == "rest");
}

TEST_CASE("the start at the very end of a read leaves nothing unread") {
  telnet::Parser p(clientPolicy());
  p.stopAfter(opt::Mccp2);
  std::vector<telnet::Event> events;
  std::string                reply;
  CHECK(p.feed(start, events, reply) == start.size());
  CHECK(events.size() == 1);
}

TEST_CASE("other subnegotiations do not stop the parser") {
  telnet::Parser p(clientPolicy());
  p.stopAfter(opt::Mccp2);
  std::vector<telnet::Event> events;
  std::string                reply;
  const std::string input = bytes({cmd::Iac, cmd::Sb, opt::Gmcp}) + "x" +
                            bytes({cmd::Iac, cmd::Se}) + "after";
  CHECK(p.feed(input, events, reply) == input.size());
  CHECK(dataOf(events) == "after");
}

TEST_CASE("negotiation before the stop is answered") {
  telnet::Parser p(clientPolicy());
  p.stopAfter(opt::Mccp2);
  std::vector<telnet::Event> events;
  std::string                reply;
  const std::string          input =
      bytes({cmd::Iac, cmd::Will, opt::Mccp2}) + start + "zz";
  CHECK(p.feed(input, events, reply) == input.size() - 2);
  // MCCP2 is not in this policy: refused, but the stop is the caller's.
  CHECK(reply == bytes({cmd::Iac, cmd::Dont, opt::Mccp2}));
}
