#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>

#include <boost/asio/buffer.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/system/error_code.hpp>

#include "core/net/certificate.hpp"
#include "core/net/transport_kind.hpp"

namespace telnetica::net {

  // The step of a connection an error came from.
  enum class ConnectStep : std::uint8_t {
    Resolve,    // looking the host up
    Connect,    // opening the TCP connection
    Handshake,  // setting up what runs over it (TLS)
    Upgrade,    // the WebSocket handshake (an HTTP upgrade)
    Done
  };

  // Why a server did not take the WebSocket handshake, as the error code of
  // ConnectStep::Upgrade (upgradeCategory). Network errors on the way keep
  // their own codes.
  enum class UpgradeError : int {
    NotFound = 1,  // HTTP 404 (or 410): nothing at that path
    Forbidden,     // HTTP 401 or 403
    NotWebSocket   // any other answer, or one that is not HTTP at all
  };

  const boost::system::error_category &upgradeCategory();
  boost::system::error_code            make_error_code(UpgradeError error);

  // The UpgradeError for the HTTP status a server answered the handshake
  // with (anything but 101 Switching Protocols).
  UpgradeError upgradeErrorFor(unsigned status);

  // Where a WebSocket connection goes on the server.
  struct WebSocketTarget {
    std::string path = "/";   // the request target: path, and query if any
    std::string subprotocol;  // offered in Sec-WebSocket-Protocol; none when
                              // empty
  };

  // A byte stream to the server, used by the session on the engine thread.
  // Every handler runs on that thread; after close() the pending ones run
  // with an error (the session ignores them). Implementations keep
  // themselves alive while an operation is pending, so the session may drop
  // a closed transport at once.
  class Transport {
  public:
    using ConnectHandler =
        std::function<void(const boost::system::error_code &, ConnectStep)>;
    using IoHandler =
        std::function<void(const boost::system::error_code &, std::size_t)>;

    virtual ~Transport() = default;

    // Resolves the host, connects, and sets up TLS over the connection
    // when it has it. The handler gets the step that failed, or Done.
    // Nothing of the user's is sent yet: the certificate is checked next.
    virtual void asyncConnect(std::string host, std::uint16_t port,
                              ConnectHandler handler) = 0;
    // After asyncConnect, once the certificate (if any) is trusted: opens
    // what runs over the connection, the WebSocket handshake for a
    // WebSocket. The handler gets the step that failed, or Done. Nothing
    // to open by default: Done at once.
    virtual void asyncOpen(ConnectHandler handler) {
      handler({}, ConnectStep::Done);
    }
    // Reads some bytes into `buffer`, which must outlive the operation.
    virtual void asyncRead(boost::asio::mutable_buffer buffer,
                           IoHandler                   handler) = 0;
    // Writes all of `buffer`, which must outlive the operation.
    virtual void asyncWrite(boost::asio::const_buffer buffer,
                            IoHandler                 handler) = 0;
    virtual void close()                                       = 0;

    // The server's certificate, once connected over TLS; null otherwise.
    virtual const CertificateInfo *certificate() const {
      return nullptr;
    }
  };

  // A transport of `kind`; `target` is for WebSocket only. Null for TLS or
  // wss in a build without TLS (tlsAvailable() false), never a plain one in
  // its place.
  std::shared_ptr<Transport> makeTransport(boost::asio::io_context &io,
                                           TransportKind            kind,
                                           WebSocketTarget target = {});

}  // namespace telnetica::net

template <>
struct boost::system::is_error_code_enum<telnetica::net::UpgradeError>
    : std::true_type {};
