#pragma once

#include <cstdint>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/address.hpp>
#include <boost/asio/ip/tcp.hpp>

#ifdef TELNETICA_TLS
#include <boost/asio/ssl/context.hpp>
#endif

namespace testmud {

  // The scenario menu over WebSocket, as MUD web clients connect: the
  // telnet stream in binary messages. The handshake is taken at "/" and
  // "/ws" (any query); "/forbidden" answers 403, other paths 404, and a
  // request that is not an upgrade 426. The first subprotocol the client
  // offers, if any, is accepted. Must outlive the io_context's run().
  class WebSocketServer {
  public:
    // Plain WebSocket (ws) only.
    WebSocketServer(boost::asio::io_context        &io,
                    const boost::asio::ip::address &address,
                    std::uint16_t                   port);
#ifdef TELNETICA_TLS
    // ws, and wss on the same port: a connection that opens with a TLS
    // handshake gets it with `tls` (the TLS listener's context, so the
    // certificate is the same), which must outlive the server.
    WebSocketServer(boost::asio::io_context        &io,
                    const boost::asio::ip::address &address, std::uint16_t port,
                    boost::asio::ssl::context &tls);
#endif

    std::uint16_t port() const;

  private:
    boost::asio::ip::tcp::acceptor acceptor_;
  };

}  // namespace testmud
