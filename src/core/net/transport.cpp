#include "core/net/transport.hpp"

#include <utility>

#include <boost/asio/connect.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/write.hpp>

#include "core/net/tls_transport.hpp"
#include "core/text/fold.hpp"

namespace telnetica {

  std::string_view transportId(TransportKind kind) {
    switch (kind) {
    case TransportKind::Telnet:
      return "telnet";
    case TransportKind::Tls:
      return "tls";
    }
    return "telnet";
  }

  std::optional<TransportKind> transportFromId(std::string_view id) {
    const std::string word = lowerAscii(id);
    if (word == "telnet")
      return TransportKind::Telnet;
    if (word == "tls")
      return TransportKind::Tls;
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
                                           TransportKind     kind) {
    switch (kind) {
    case TransportKind::Telnet:
      return std::make_shared<TcpTransport>(io);
    case TransportKind::Tls:
#ifdef TELNETICA_TLS
      return makeTlsTransport(io);
#else
      return nullptr;
#endif
    }
    return nullptr;
  }

}  // namespace telnetica::net
