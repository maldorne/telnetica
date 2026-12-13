#include <doctest/doctest.h>

#include "telnet/helpers.hpp"

using namespace telnet_test;
namespace cmd = telnet::cmd;
namespace opt = telnet::opt;
using telnet::Side;

TEST_CASE("an allowed option offered by the peer is accepted once") {
  telnet::Parser p(clientPolicy());
  auto           r = feed(p, bytes({cmd::Iac, cmd::Will, opt::Echo}));
  CHECK(r.reply == bytes({cmd::Iac, cmd::Do, opt::Echo}));
  REQUIRE(r.events.size() == 1);
  CHECK(r.events[0] ==
        telnet::Event{telnet::OptionEvent{opt::Echo, Side::Remote, true}});
  CHECK(p.enabled(Side::Remote, opt::Echo));

  auto again = feed(p, bytes({cmd::Iac, cmd::Will, opt::Echo}));
  CHECK(again.reply.empty());
  CHECK(again.events.empty());
}

TEST_CASE("options outside the policy are refused") {
  telnet::Parser p(clientPolicy());
  auto r = feed(p, bytes({cmd::Iac, cmd::Will, opt::Gmcp, cmd::Iac, cmd::Do,
                          opt::WindowSize}));
  CHECK(r.reply == bytes({cmd::Iac, cmd::Dont, opt::Gmcp, cmd::Iac, cmd::Wont,
                          opt::WindowSize}));
  CHECK(r.events.empty());
  CHECK_FALSE(p.enabled(Side::Remote, opt::Gmcp));
  CHECK_FALSE(p.enabled(Side::Local, opt::WindowSize));
}

TEST_CASE("the peer turning an option off is acknowledged once") {
  telnet::Parser p(clientPolicy());
  feed(p, bytes({cmd::Iac, cmd::Will, opt::Echo}));
  auto r = feed(p, bytes({cmd::Iac, cmd::Wont, opt::Echo}));
  CHECK(r.reply == bytes({cmd::Iac, cmd::Dont, opt::Echo}));
  REQUIRE(r.events.size() == 1);
  CHECK(r.events[0] ==
        telnet::Event{telnet::OptionEvent{opt::Echo, Side::Remote, false}});
  CHECK_FALSE(p.enabled(Side::Remote, opt::Echo));

  auto again = feed(p, bytes({cmd::Iac, cmd::Wont, opt::Echo}));
  CHECK(again.reply.empty());
  CHECK(again.events.empty());
}

TEST_CASE("asking for an option sends one request and waits for the answer") {
  telnet::Parser p(clientPolicy());
  std::string    out;
  CHECK(p.enable(Side::Remote, opt::SuppressGoAhead, out));
  CHECK(out == bytes({cmd::Iac, cmd::Do, opt::SuppressGoAhead}));
  out.clear();
  CHECK_FALSE(p.enable(Side::Remote, opt::SuppressGoAhead, out));
  CHECK(out.empty());
  CHECK_FALSE(p.enabled(Side::Remote, opt::SuppressGoAhead));

  auto r = feed(p, bytes({cmd::Iac, cmd::Will, opt::SuppressGoAhead}));
  CHECK(r.reply.empty());
  CHECK(p.enabled(Side::Remote, opt::SuppressGoAhead));
  REQUIRE(r.events.size() == 1);
}

TEST_CASE("a refused request ends without a reply") {
  telnet::Parser p(clientPolicy());
  std::string    out;
  p.enable(Side::Remote, opt::SuppressGoAhead, out);
  auto r = feed(p, bytes({cmd::Iac, cmd::Wont, opt::SuppressGoAhead}));
  CHECK(r.reply.empty());
  CHECK(r.events.empty());
  CHECK_FALSE(p.enabled(Side::Remote, opt::SuppressGoAhead));
}

TEST_CASE("changing our mind while a request is pending is queued") {
  telnet::Parser p(clientPolicy());
  std::string    out;
  p.enable(Side::Remote, opt::SuppressGoAhead, out);
  out.clear();
  CHECK(p.disable(Side::Remote, opt::SuppressGoAhead, out));
  CHECK(out.empty());

  auto r = feed(p, bytes({cmd::Iac, cmd::Will, opt::SuppressGoAhead}));
  CHECK(r.reply == bytes({cmd::Iac, cmd::Dont, opt::SuppressGoAhead}));
  CHECK_FALSE(p.enabled(Side::Remote, opt::SuppressGoAhead));

  auto r2 = feed(p, bytes({cmd::Iac, cmd::Wont, opt::SuppressGoAhead}));
  CHECK(r2.reply.empty());
  CHECK(r2.events.empty());
}

TEST_CASE("the server side answers DO with WILL for allowed local options") {
  telnet::Policy policy;
  policy.allow(Side::Local, opt::Echo);
  telnet::Parser p(policy);
  auto           r = feed(p, bytes({cmd::Iac, cmd::Do, opt::Echo}));
  CHECK(r.reply == bytes({cmd::Iac, cmd::Will, opt::Echo}));
  REQUIRE(r.events.size() == 1);
  CHECK(r.events[0] ==
        telnet::Event{telnet::OptionEvent{opt::Echo, Side::Local, true}});

  auto r2 = feed(p, bytes({cmd::Iac, cmd::Dont, opt::Echo}));
  CHECK(r2.reply == bytes({cmd::Iac, cmd::Wont, opt::Echo}));
}

TEST_CASE("a server offering and withdrawing ECHO converges on both ends") {
  telnet::Policy serverPolicy;
  serverPolicy.allow(Side::Local, opt::Echo);
  telnet::Parser server(serverPolicy);
  telnet::Parser client(clientPolicy());

  std::string out;
  server.enable(Side::Local, opt::Echo, out);
  auto c1 = feed(client, out);
  CHECK(client.enabled(Side::Remote, opt::Echo));
  auto s1 = feed(server, c1.reply);
  CHECK(server.enabled(Side::Local, opt::Echo));
  CHECK(s1.reply.empty());

  out.clear();
  server.disable(Side::Local, opt::Echo, out);
  auto c2 = feed(client, out);
  CHECK_FALSE(client.enabled(Side::Remote, opt::Echo));
  auto s2 = feed(server, c2.reply);
  CHECK(s2.reply.empty());
  CHECK_FALSE(server.enabled(Side::Local, opt::Echo));
}

namespace {
  constexpr auto sga = opt::SuppressGoAhead;

  telnet::Event on(Side side) {
    return telnet::Event{telnet::OptionEvent{sga, side, true}};
  }
  telnet::Event off(Side side) {
    return telnet::Event{telnet::OptionEvent{sga, side, false}};
  }
}  // namespace

TEST_CASE("re-enabling while an off request is pending reopens on the refusal") {
  telnet::Parser p(clientPolicy());
  std::string    out;
  p.enable(Side::Remote, sga, out);
  feed(p, bytes({cmd::Iac, cmd::Will, sga}));
  REQUIRE(p.enabled(Side::Remote, sga));

  out.clear();
  CHECK(p.disable(Side::Remote, sga, out));
  CHECK(out == bytes({cmd::Iac, cmd::Dont, sga}));
  out.clear();
  CHECK(p.enable(Side::Remote, sga, out));
  CHECK(out.empty());

  auto wont = feed(p, bytes({cmd::Iac, cmd::Wont, sga}));
  CHECK(wont.reply == bytes({cmd::Iac, cmd::Do, sga}));
  REQUIRE(wont.events.size() == 1);
  CHECK(wont.events[0] == off(Side::Remote));
  CHECK_FALSE(p.enabled(Side::Remote, sga));

  auto will = feed(p, bytes({cmd::Iac, cmd::Will, sga}));
  CHECK(will.reply.empty());
  REQUIRE(will.events.size() == 1);
  CHECK(will.events[0] == on(Side::Remote));
  CHECK(p.enabled(Side::Remote, sga));
}

TEST_CASE("a WILL answering our off request ends in NO") {
  telnet::Parser p(clientPolicy());
  std::string    out;
  p.enable(Side::Remote, sga, out);
  feed(p, bytes({cmd::Iac, cmd::Will, sga}));
  p.disable(Side::Remote, sga, out);

  auto r = feed(p, bytes({cmd::Iac, cmd::Will, sga}));
  CHECK(r.reply.empty());
  REQUIRE(r.events.size() == 1);
  CHECK(r.events[0] == off(Side::Remote));
  CHECK_FALSE(p.enabled(Side::Remote, sga));

  auto again = feed(p, bytes({cmd::Iac, cmd::Wont, sga}));
  CHECK(again.reply.empty());
  CHECK(again.events.empty());
}

TEST_CASE("a refusal after a queued cancel ends in NO without a reply") {
  telnet::Parser p(clientPolicy());
  std::string    out;
  p.enable(Side::Remote, sga, out);
  p.disable(Side::Remote, sga, out);
  out.clear();

  auto r = feed(p, bytes({cmd::Iac, cmd::Wont, sga}));
  CHECK(r.reply.empty());
  CHECK(r.events.empty());
  CHECK_FALSE(p.enabled(Side::Remote, sga));

  CHECK_FALSE(p.disable(Side::Remote, sga, out));
}

TEST_CASE("the local side negotiates through WILL and WONT") {
  telnet::Parser p(clientPolicy());
  std::string    out;
  CHECK(p.enable(Side::Local, sga, out));
  CHECK(out == bytes({cmd::Iac, cmd::Will, sga}));
  CHECK_FALSE(p.enabled(Side::Local, sga));

  auto accepted = feed(p, bytes({cmd::Iac, cmd::Do, sga}));
  CHECK(accepted.reply.empty());
  REQUIRE(accepted.events.size() == 1);
  CHECK(accepted.events[0] == on(Side::Local));
  CHECK(p.enabled(Side::Local, sga));

  out.clear();
  CHECK(p.disable(Side::Local, sga, out));
  CHECK(out == bytes({cmd::Iac, cmd::Wont, sga}));
  CHECK_FALSE(p.enabled(Side::Local, sga));

  auto released = feed(p, bytes({cmd::Iac, cmd::Dont, sga}));
  CHECK(released.reply.empty());
  REQUIRE(released.events.size() == 1);
  CHECK(released.events[0] == off(Side::Local));
  CHECK_FALSE(p.enabled(Side::Local, sga));
}

TEST_CASE("the local side handles a refusal and a queued reversal") {
  telnet::Parser p(clientPolicy());
  std::string    out;
  p.enable(Side::Local, sga, out);
  auto refused = feed(p, bytes({cmd::Iac, cmd::Dont, sga}));
  CHECK(refused.reply.empty());
  CHECK(refused.events.empty());

  p.enable(Side::Local, sga, out);
  feed(p, bytes({cmd::Iac, cmd::Do, sga}));
  p.disable(Side::Local, sga, out);
  out.clear();
  CHECK(p.enable(Side::Local, sga, out));
  auto r = feed(p, bytes({cmd::Iac, cmd::Dont, sga}));
  CHECK(r.reply == bytes({cmd::Iac, cmd::Will, sga}));
  feed(p, bytes({cmd::Iac, cmd::Do, sga}));
  CHECK(p.enabled(Side::Local, sga));
}

TEST_CASE("requests that change nothing return false and send nothing") {
  telnet::Parser p(clientPolicy());
  std::string    out;

  CHECK_FALSE(p.disable(Side::Remote, sga, out));

  p.enable(Side::Remote, sga, out);
  feed(p, bytes({cmd::Iac, cmd::Will, sga}));
  out.clear();
  CHECK_FALSE(p.enable(Side::Remote, sga, out));

  p.disable(Side::Remote, sga, out);
  p.enable(Side::Remote, sga, out);
  out.clear();
  CHECK_FALSE(p.enable(Side::Remote, sga, out));
  CHECK(out.empty());

  telnet::Parser q(clientPolicy());
  q.enable(Side::Remote, sga, out);
  q.disable(Side::Remote, sga, out);
  out.clear();
  CHECK_FALSE(q.disable(Side::Remote, sga, out));
  CHECK(out.empty());
}
