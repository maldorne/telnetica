#include "core/net/transport.hpp"

#include <utility>

#include <boost/asio/connect.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/write.hpp>

#include "core/net/websocket_transport.hpp"
#include "core/text/fold.hpp"
#ifdef TELNETICA_TLS
#include "core/net/tls_transport.hpp"
#endif

namespace telnetica {

  std::string_view transportId(TransportKind kind) {
    switch (kind) {
    case TransportKind::Telnet:
      return "telnet";
    case TransportKind::Tls:
      return "tls";
    case TransportKind::Wss:
      return "wss";
    case TransportKind::Ws:
      return "ws";
    }
    return "telnet";
  }

  std::optional<TransportKind> transportFromId(std::string_view id) {
    const std::string word = lowerAscii(id);
    if (word == "telnet")
      return TransportKind::Telnet;
    if (word == "tls")
      return TransportKind::Tls;
    if (word == "wss")
      return TransportKind::Wss;
    if (word == "ws")
      return TransportKind::Ws;
    return std::nullopt;
  }

  bool tlsAvailable() {
#ifdef TELNETICA_TLS
    return true;
#else
    return false;
#endif
  }

}  // namespace telnetica

namespace telnetica::net {

  namespace asio = boost::asio;
  using tcp      = asio::ip::tcp;
  using boost::system::error_code;

  namespace {

    class UpgradeCategory final : public boost::system::error_category {
    public:
      const char *name() const noexcept override {
        return "websocket-upgrade";
      }
      std::string message(int value) const override {
        switch (static_cast<UpgradeError>(value)) {
        case UpgradeError::NotFound:
          return "no WebSocket at that path";
        case UpgradeError::Forbidden:
          return "WebSocket refused";
        case UpgradeError::NotWebSocket:
          return "not a WebSocket server";
        }
        return "WebSocket handshake failed";
      }
    };

  }  // namespace

  const boost::system::error_category &upgradeCategory() {
    static const UpgradeCategory category;
    return category;
  }

  error_code make_error_code(UpgradeError error) {
    return {static_cast<int>(error), upgradeCategory()};
  }

  UpgradeError upgradeErrorFor(unsigned status) {
    switch (status) {
    case 404:
    case 410:
      return UpgradeError::NotFound;
    case 401:
    case 403:
      return UpgradeError::Forbidden;
    default:
      return UpgradeError::NotWebSocket;
    }
  }

  namespace {

    // Plain telnet: the TCP socket itself.
    class TcpTransport final
        : public Transport,
          public std::enable_shared_from_this<TcpTransport> {
    public:
      explicit TcpTransport(asio::io_context &io)
          : resolver_(io), socket_(io) {}

      void asyncConnect(std::string host, std::uint16_t port,
                        ConnectHandler handler) override {
        resolver_.async_resolve(
            host, std::to_string(port),
            [self = shared_from_this(), handler = std::move(handler)](
                const error_code &ec, tcp::resolver::results_type results) {
              if (ec) {
                handler(ec, ConnectStep::Resolve);
                return;
              }
              asio::async_connect(
                  self->socket_, results,
                  [self, handler](const error_code &ec, const tcp::endpoint &) {
                    handler(ec, ec ? ConnectStep::Connect : ConnectStep::Done);
                  });
            });
      }

      void asyncRead(asio::mutable_buffer buffer, IoHandler handler) override {
        socket_.async_read_some(
            buffer,
            [self = shared_from_this(), handler = std::move(handler)](
                const error_code &ec, std::size_t n) { handler(ec, n); });
      }

      void asyncWrite(asio::const_buffer buffer, IoHandler handler) override {
        asio::async_write(
            socket_, buffer,
            [self = shared_from_this(), handler = std::move(handler)](
                const error_code &ec, std::size_t n) { handler(ec, n); });
      }

      void close() override {
        error_code ec;
        resolver_.cancel();
        socket_.close(ec);
      }

    private:
      tcp::resolver resolver_;
      tcp::socket   socket_;
    };

  }  // namespace

  std::shared_ptr<Transport> makeTransport(asio::io_context &io,
                                           TransportKind     kind,
                                           WebSocketTarget   target) {
    if (!transportAvailable(kind))
      return nullptr;
    switch (kind) {
    case TransportKind::Telnet:
      return std::make_shared<TcpTransport>(io);
    case TransportKind::Tls:
#ifdef TELNETICA_TLS
      return makeTlsTransport(io);
#else
      return nullptr;
#endif
    case TransportKind::Wss:
    case TransportKind::Ws:
      return makeWebSocketTransport(io, kind == TransportKind::Wss,
                                    std::move(target));
    }
    return nullptr;
  }

}  // namespace telnetica::net
