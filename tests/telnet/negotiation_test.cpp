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
