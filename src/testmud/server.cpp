#include "testmud/server.hpp"

#include <utility>

#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/use_awaitable.hpp>

#include "testmud/connection.hpp"

namespace testmud {

  namespace asio = boost::asio;
  using asio::ip::tcp;

  namespace {

    asio::awaitable<void> acceptLoop(tcp::acceptor &acceptor,
                                     Greeting       greeting) {
      for (;;) {
        tcp::socket socket = co_await acceptor.async_accept(asio::use_awaitable);
        asio::co_spawn(acceptor.get_executor(),
                       runConnection(makeStream(std::move(socket)), greeting),
                       asio::detached);
      }
    }

  }  // namespace

  Server::Server(asio::io_context &io, const asio::ip::address &address,
                 std::uint16_t port, Greeting greeting)
      : acceptor_(io, tcp::endpoint(address, port)) {
    asio::co_spawn(io, acceptLoop(acceptor_, greeting), asio::detached);
  }

  std::uint16_t Server::port() const {
    return acceptor_.local_endpoint().port();
  }

}  // namespace testmud
