#include <doctest/doctest.h>

#include "core/net/transport_kind.hpp"
#include "core/net/websocket_transport.hpp"

using telnetica::net::webSocketHostHeader;

TEST_CASE("the Host header leaves out the scheme's own port") {
  CHECK(webSocketHostHeader("mud.example.org", 443, true) == "mud.example.org");
  CHECK(webSocketHostHeader("mud.example.org", 80, false) == "mud.example.org");
  CHECK(webSocketHostHeader("mud.example.org", 80, true) ==
        "mud.example.org:80");
  CHECK(webSocketHostHeader("127.0.0.1", 4080, false) == "127.0.0.1:4080");
  CHECK(webSocketHostHeader("::1", 4080, false) == "[::1]:4080");
  CHECK(webSocketHostHeader("[::1]", 443, true) == "[::1]");
}

TEST_CASE("WebSocket transports have their words, and wss needs TLS") {
  using telnetica::TransportKind;
  CHECK(telnetica::transportId(TransportKind::Wss) == "wss");
  CHECK(telnetica::transportId(TransportKind::Ws) == "ws");
  CHECK(telnetica::transportFromId("WSS") == TransportKind::Wss);
  CHECK(telnetica::transportFromId("ws") == TransportKind::Ws);
  CHECK(telnetica::isWebSocket(TransportKind::Ws));
  CHECK_FALSE(telnetica::isWebSocket(TransportKind::Tls));
  CHECK(telnetica::usesTls(TransportKind::Wss));
  CHECK_FALSE(telnetica::usesTls(TransportKind::Ws));
  CHECK(telnetica::transportAvailable(TransportKind::Ws));
  CHECK(telnetica::transportAvailable(TransportKind::Wss) ==
        telnetica::tlsAvailable());
}
