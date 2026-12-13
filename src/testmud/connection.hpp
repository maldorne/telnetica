#pragma once

#include <boost/asio/awaitable.hpp>
#include <boost/asio/ip/tcp.hpp>

namespace testmud {

  // Serves one client until it quits or disconnects.
  boost::asio::awaitable<void> runConnection(boost::asio::ip::tcp::socket socket);

}  // namespace testmud
