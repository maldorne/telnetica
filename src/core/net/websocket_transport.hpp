#pragma once

#include <memory>

#include <boost/asio/io_context.hpp>

#include "core/net/transport.hpp"

namespace telnetica::net {

  // The telnet stream in WebSocket messages, as MUD web clients connect:
  // over TLS when `secure` (wss, only in builds with TLS; certificates are
  // checked as TlsTransport checks them) or plain TCP (ws). What is written
  // goes out as one binary message; what arrives, binary or text, is read
  // as the bytes of the stream. Pings are answered while reading. close()
  // says goodbye with a close frame when the connection is open.
  std::shared_ptr<Transport> makeWebSocketTransport(boost::asio::io_context &io,
                                                    bool            secure,
                                                    WebSocketTarget target);

  // The Host header for host:port: an IPv6 address in brackets, and the
  // port left out when it is the scheme's own (443 for wss, 80 for ws).
  std::string webSocketHostHeader(std::string_view host, std::uint16_t port,
                                  bool secure);

}  // namespace telnetica::net
