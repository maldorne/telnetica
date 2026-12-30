#include <doctest/doctest.h>

#include "core/model/connect_form.hpp"

using namespace telnetica;

TEST_CASE("connect options come from trimmed fields") {
  const FormFields f{" Maldorne ", " mud.maldorne.org ", " 4000 ", "iso-8859-1"};
  const auto       o = connectOptionsFrom(f);
  REQUIRE(o);
  CHECK(o->host == "mud.maldorne.org");
  CHECK(o->port == 4000);
  CHECK(o->encoding == "iso-8859-1");
}

TEST_CASE("an empty port means the default port") {
  const auto o = connectOptionsFrom({"", "localhost", "", "utf-8"});
  REQUIRE(o);
  CHECK(o->port == kDefaultPort);
}

TEST_CASE("a host is required") {
  CHECK(connectOptionsFrom({"Name", "   ", "23", "utf-8"}).error() ==
        FormError::MissingHost);
}

TEST_CASE("a host with a user name or path is refused") {
  CHECK(connectOptionsFrom({"", "me@mud.org", "23", "utf-8"}).error() ==
        FormError::BadHost);
  CHECK(connectOptionsFrom({"", "mud.org/x", "23", "utf-8"}).error() ==
        FormError::BadHost);
  CHECK(connectOptionsFrom({"", "[::1]", "23", "utf-8"})->host == "[::1]");
}

TEST_CASE("ports are whole numbers from 1 to 65535") {
  for (const char *bad : {"0", "65536", "12a", "-1", "+23", "123456", "4 000"}) {
    CAPTURE(bad);
    CHECK(connectOptionsFrom({"", "h", bad, "utf-8"}).error() == FormError::BadPort);
  }
  CHECK(connectOptionsFrom({"", "h", "1", "utf-8"})->port == 1);
  CHECK(connectOptionsFrom({"", "h", "65535", "utf-8"})->port == 65535);
}

TEST_CASE("encodings are canonical, and unknown ones fall back to UTF-8") {
  CHECK(connectOptionsFrom({"", "h", "", "latin1"})->encoding == "iso-8859-1");
  CHECK(connectOptionsFrom({"", "h", "", ""})->encoding == "utf-8");
  CHECK(connectOptionsFrom({"", "h", "", "nope"})->encoding == "utf-8");
}

TEST_CASE("saving needs a name") {
  CHECK(mudFrom({"  ", "h", "23", "utf-8"}).error() == FormError::MissingName);
  const auto m = mudFrom({" Maldorne ", "mud.maldorne.org", "4000", "iso-8859-1"});
  REQUIRE(m);
  CHECK(m->id.empty());
  CHECK(m->name == "Maldorne");
  CHECK(m->host == "mud.maldorne.org");
  CHECK(m->port == 4000);
  CHECK(m->encoding == "iso-8859-1");
}

TEST_CASE("fields differ from a MUD only when saving would change it") {
  config::Mud m;
  m.id       = "maldorne";
  m.name     = "Maldorne";
  m.host     = "mud.maldorne.org";
  m.port     = 4000;
  m.encoding = "iso-8859-1";
  const FormFields same = fieldsFrom(m);
  CHECK(same.port == "4000");
  CHECK_FALSE(differs(same, m));
  CHECK_FALSE(differs({"Maldorne ", "mud.maldorne.org", "4000 ", "iso-8859-1"}, m));
  CHECK(differs({"Maldorne ES", "mud.maldorne.org", "4000", "iso-8859-1"}, m));
  CHECK(differs({"Maldorne", "mud.maldorne.org", "5000", "iso-8859-1"}, m));
  CHECK(differs({"Maldorne", "mud.maldorne.org", "4000", "utf-8"}, m));
  CHECK(differs({"Maldorne", "mud.maldorne.org", "x", "iso-8859-1"}, m));
}

TEST_CASE("the transport goes from the form to the options and the saved MUD") {
  FormFields f{"Secure", "mud.example.org", "4443", "utf-8",
               TransportKind::Tls};
  CHECK(connectOptionsFrom(f)->transport == TransportKind::Tls);
  const auto m = mudFrom(f);
  REQUIRE(m);
  CHECK(m->transport == TransportKind::Tls);
  CHECK(fieldsFrom(*m).transport == TransportKind::Tls);
  CHECK_FALSE(differs(f, *m));
  f.transport = TransportKind::Telnet;
  CHECK(differs(f, *m));
}

TEST_CASE("the theme goes from the form to the saved MUD") {
  FormFields f{"Lit", "mud.example.org", "4000", "utf-8"};
  f.preset     = "sepia";
  const auto m = mudFrom(f);
  REQUIRE(m);
  CHECK(m->preset == "sepia");
  CHECK(fieldsFrom(*m).preset == "sepia");
  CHECK_FALSE(differs(f, *m));
  f.preset.clear();
  CHECK(differs(f, *m));
}

TEST_CASE("an empty port is the default for the transport") {
  CHECK(
      connectOptionsFrom({"", "h", "", "utf-8", TransportKind::Telnet})->port ==
      kDefaultPort);
  CHECK(connectOptionsFrom({"", "h", " ", "utf-8", TransportKind::Tls})->port ==
        kDefaultTlsPort);
}

TEST_CASE("the usual ports follow the transport; typed ones stay") {
  using enum TransportKind;
  CHECK(portAfterSwitch("23", Telnet, Tls) == "992");
  CHECK(portAfterSwitch("992", Tls, Telnet) == "23");
  CHECK(portAfterSwitch(" 4000 ", Telnet, Tls) == "4443");
  CHECK(portAfterSwitch("4443", Tls, Telnet) == "4000");
  CHECK(portAfterSwitch("", Telnet, Tls) == "");
  CHECK(portAfterSwitch("6666", Telnet, Tls) == "6666");
  // Only the port usual for the transport left behind moves.
  CHECK(portAfterSwitch("992", Telnet, Tls) == "992");
  CHECK(portAfterSwitch("23", Telnet, Telnet) == "23");
}

TEST_CASE("WebSocket ports default to the web's") {
  using enum TransportKind;
  CHECK(connectOptionsFrom({"", "h", "", "utf-8", Wss})->port == 443);
  CHECK(connectOptionsFrom({"", "h", "", "utf-8", Ws})->port == 80);
  CHECK(portAfterSwitch("4000", Telnet, Wss) == "443");
  CHECK(portAfterSwitch("4443", Tls, Ws) == "80");
  CHECK(portAfterSwitch("443", Wss, Ws) == "80");
  CHECK(portAfterSwitch("80", Ws, Telnet) == "4000");
  CHECK(portAfterSwitch("443", Wss, Tls) == "4443");
  CHECK(portAfterSwitch("23", Telnet, Wss) == "23");
  CHECK(portAfterSwitch("8443", Wss, Telnet) == "8443");
}

TEST_CASE("the path goes with WebSocket only") {
  using enum TransportKind;
  FormFields f{"Web", "mud.example.org", "443", "utf-8", Wss, "ws"};
  const auto o = connectOptionsFrom(f);
  REQUIRE(o);
  CHECK(o->path == "/ws");
  const auto m = mudFrom(f);
  REQUIRE(m);
  CHECK(m->path == "/ws");
  CHECK(fieldsFrom(*m).path == "/ws");
  CHECK_FALSE(differs(f, *m));
  f.path = "/other";
  CHECK(differs(f, *m));
  f.path = "/a b";
  CHECK(connectOptionsFrom(f).error() == FormError::BadPath);
  // Telnet ignores whatever the hidden field holds.
  f.transport = Telnet;
  CHECK(connectOptionsFrom(f)->path == "/");
  CHECK(fieldsFrom(*mudFrom(f)).path.empty());
}

TEST_CASE("a WebSocket URL in the host field is spread over the fields") {
  using enum TransportKind;
  FormFields f{"Web", " wss://mud.example.org:4443/ws?x=1 ", "23", "utf-8"};
  auto       s = spreadUrl(f);
  REQUIRE(s);
  CHECK(s->transport == Wss);
  CHECK(s->host == "mud.example.org");
  CHECK(s->port == "4443");
  CHECK(s->path == "/ws?x=1");
  CHECK(s->name == "Web");

  f.host = "WS://[::1]:8080";
  s      = spreadUrl(f);
  REQUIRE(s);
  CHECK(s->transport == Ws);
  CHECK(s->host == "::1");
  CHECK(s->port == "8080");
  CHECK(s->path == "/");

  f.host = "wss://user@mud.example.org?token=2";
  s      = spreadUrl(f);
  REQUIRE(s);
  CHECK(s->host == "mud.example.org");
  CHECK(s->port.empty());
  CHECK(s->path == "/?token=2");

  f.host = "mud.example.org";
  CHECK_FALSE(spreadUrl(f));
  f.host = "https://mud.example.org/";
  CHECK_FALSE(spreadUrl(f));
  f.host = "wss:///path";
  CHECK_FALSE(spreadUrl(f));
}

TEST_CASE("the form offers the character last used, or a MUD's only one") {
  config::Mud mud{.id = "m", .characters = {{.name = "Zoe"}}};
  CHECK(characterFor(mud, std::nullopt) == "Zoe");
  config::LastConnection other{.mudId = "other", .character = "Ana"};
  CHECK(characterFor(mud, other) == "Zoe");
  // Last time on this MUD with none: none again.
  config::LastConnection here{.mudId = "m"};
  CHECK(characterFor(mud, here) == "");
  mud.characters.push_back({.name = "Ana"});
  CHECK(characterFor(mud, std::nullopt) == "");
  here.character = "ana";
  CHECK(characterFor(mud, here) == "Ana");
  here.character = "Gone";
  CHECK(characterFor(mud, here) == "");
}
