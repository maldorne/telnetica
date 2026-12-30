// telnetica-testmud: a local MUD-like server with one scenario per feature
// the client must handle.
//   telnetica-testmud [port [tls-port]]
// Telnet on `port` (default 4000), and in builds with TLS the same scenarios
// over TLS on `tls-port` (default `port` + 443: 4443).
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string_view>
#include <system_error>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/address.hpp>

#include "testmud/server.hpp"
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
  std::uint16_t port = 4000;
  if (argc > 3 || (argc > 1 && !parsePort(argv[1], port))) {
    std::fprintf(stderr, "usage: telnetica-testmud [port [tls-port]]\n");
    return 2;
  }
  std::uint16_t tlsPort = port == 0 || port > 65535 - 443
                              ? 0
                              : static_cast<std::uint16_t>(port + 443);
  if (argc > 2 && !parsePort(argv[2], tlsPort)) {
    std::fprintf(stderr, "usage: telnetica-testmud [port [tls-port]]\n");
    return 2;
  }
  boost::asio::io_context io;
  const auto              address = boost::asio::ip::make_address("127.0.0.1");
  testmud::Server         server(io, address, port);
  std::printf("telnetica-testmud listening on 127.0.0.1:%u\n",
              static_cast<unsigned>(server.port()));
#ifdef TELNETICA_TLS
  testmud::TlsServer tls(io, address, tlsPort);
  std::printf("TLS on 127.0.0.1:%u, key fingerprint (SHA-256)\n  %s\n",
              static_cast<unsigned>(tls.port()), tls.fingerprint().c_str());
#endif
  std::fflush(stdout);
  io.run();
}
