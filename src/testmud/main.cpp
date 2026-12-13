// telnetica-testmud: a local MUD-like server with one scenario per feature
// the client must handle. Usage: telnetica-testmud [port]   (default 4000)
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <string_view>
#include <system_error>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/address.hpp>

#include "testmud/server.hpp"

int main(int argc, char **argv) {
  std::uint16_t port = 4000;
  if (argc > 1) {
    const std::string_view arg = argv[1];
    if (std::from_chars(arg.data(), arg.data() + arg.size(), port).ec !=
        std::errc{}) {
      std::fprintf(stderr, "usage: telnetica-testmud [port]\n");
      return 2;
    }
  }
  boost::asio::io_context io;
  testmud::Server         server(io, boost::asio::ip::make_address("127.0.0.1"),
                                 port);
  std::printf("telnetica-testmud listening on 127.0.0.1:%u\n",
              static_cast<unsigned>(server.port()));
  std::fflush(stdout);
  io.run();
}
