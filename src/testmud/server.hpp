#pragma once

#include <cstdint>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/address.hpp>
#include <boost/asio/ip/tcp.hpp>

#include "testmud/connection.hpp"

namespace testmud {

  // Accepts connections and runs the scenario menu on each one, for as long
  // as the io_context runs. Must outlive the io_context's run().
  class Server {
  public:
    Server(boost::asio::io_context &io, const boost::asio::ip::address &address,
           std::uint16_t port, Greeting greeting = Greeting::Menu);

    std::uint16_t port() const;

  private:
    boost::asio::ip::tcp::acceptor acceptor_;
  };

}  // namespace testmud
