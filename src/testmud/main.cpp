// telnetica-testmud: a local MUD-like server with one scenario per feature
// the client must handle.
//   telnetica-testmud [port [tls-port [ws-port]]]
// Telnet on `port` (default 4000); in builds with TLS the same scenarios
// over TLS on `tls-port` (default `port` + 443: 4443); and over WebSocket on
// `ws-port` (default `port` + 80: 4080), plain (ws) and, in builds with TLS,
// encrypted (wss) with the TLS listener's certificate.
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string_view>
#include <system_error>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/address.hpp>

#include "testmud/server.hpp"
#include "testmud/websocket_server.hpp"
#ifdef TELNETICA_TLS
#include "testmud/tls_server.hpp"
#endif

namespace {

  bool parsePort(std::string_view arg, std::uint16_t &port) {
    return std::from_chars(arg.data(), arg.data() + arg.size(), port).ec ==
           std::errc{};
  }

}  // namespace

int main(int argc, char **argv) {
  const auto usage = [] {
    std::fprintf(stderr,
                 "usage: telnetica-testmud [port [tls-port [ws-port]]]\n");
    return 2;
  };
  // A port next to `port`, or any free one when it would not fit.
  const auto after = [](std::uint16_t port, unsigned offset) {
    return port == 0 || port > 65535 - offset
               ? std::uint16_t{0}
               : static_cast<std::uint16_t>(port + offset);
  };
  std::uint16_t port = 4000;
  if (argc > 4 || (argc > 1 && !parsePort(argv[1], port)))
    return usage();
  std::uint16_t tlsPort = after(port, 443);
  std::uint16_t wsPort  = after(port, 80);
  if ((argc > 2 && !parsePort(argv[2], tlsPort)) ||
      (argc > 3 && !parsePort(argv[3], wsPort)))
    return usage();
  boost::asio::io_context io;
  const auto              address = boost::asio::ip::make_address("127.0.0.1");
  testmud::Server         server(io, address, port);
  std::printf("telnetica-testmud listening on 127.0.0.1:%u\n",
              static_cast<unsigned>(server.port()));
#ifdef TELNETICA_TLS
  testmud::TlsServer tls(io, address, tlsPort);
  std::printf("TLS on 127.0.0.1:%u, key fingerprint (SHA-256)\n  %s\n",
              static_cast<unsigned>(tls.port()), tls.fingerprint().c_str());
  testmud::WebSocketServer ws(io, address, wsPort, tls.context());
  std::printf("WebSocket (ws and wss) on 127.0.0.1:%u, at / and /ws\n",
              static_cast<unsigned>(ws.port()));
#else
  testmud::WebSocketServer ws(io, address, wsPort);
  std::printf("WebSocket (ws) on 127.0.0.1:%u, at / and /ws\n",
              static_cast<unsigned>(ws.port()));
#endif
  std::fflush(stdout);
  io.run();
}
