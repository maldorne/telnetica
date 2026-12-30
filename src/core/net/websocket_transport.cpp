#include "core/net/websocket_transport.hpp"

#include <chrono>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>

#include <boost/asio/connect.hpp>
#include <boost/asio/ip/address.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/beast/core/error.hpp>
#include <boost/beast/core/stream_traits.hpp>
#include <boost/beast/websocket.hpp>

#ifdef TELNETICA_TLS
#include <boost/asio/ssl.hpp>
#include <boost/beast/websocket/ssl.hpp>

#include "core/net/tls_transport.hpp"
#endif

#include "core/log/debug_log.hpp"

namespace telnetica::net {

  namespace asio      = boost::asio;
  namespace beast     = boost::beast;
  namespace http      = beast::http;
  namespace websocket = beast::websocket;
  using tcp           = asio::ip::tcp;
  using boost::system::error_code;

  std::string webSocketHostHeader(std::string_view host, std::uint16_t port,
                                  bool secure) {
    std::string out;
    if (host.find(':') != std::string_view::npos && !host.starts_with('['))
      out = "[" + std::string(host) + "]";
    else
      out = std::string(host);
    if (port != (secure ? 443 : 80))
      out += ":" + std::to_string(port);
    return out;
  }

  namespace {

    // Plain: the TCP socket; secure: TLS over it.
    template <typename Next>
    class WebSocketTransport final
        : public Transport,
          public std::enable_shared_from_this<WebSocketTransport<Next>> {
    public:
      static constexpr bool kSecure = !std::is_same_v<Next, tcp::socket>;

      template <typename... Args>
      WebSocketTransport(asio::io_context &io, WebSocketTarget target,
                         Args &&...args)
          : resolver_(io), ws_(io, std::forward<Args>(args)...),
            target_(std::move(target)) {}

      void asyncConnect(std::string host, std::uint16_t port,
                        ConnectHandler handler) override {
        host_ = std::move(host);
        port_ = port;
        resolver_.async_resolve(
            host_, std::to_string(port),
            [self = this->shared_from_this(), handler = std::move(handler)](
                const error_code &ec, tcp::resolver::results_type results) {
              if (ec) {
                handler(ec, ConnectStep::Resolve);
                return;
              }
              asio::async_connect(
                  beast::get_lowest_layer(self->ws_), results,
                  [self, handler](const error_code &ec, const tcp::endpoint &) {
                    if (ec) {
                      handler(ec, ConnectStep::Connect);
                      return;
                    }
                    if constexpr (kSecure)
                      self->tlsHandshake(handler);
                    else
                      handler({}, ConnectStep::Done);
                  });
            });
      }

      // Part of a message, binary or text: the telnet stream either way.
      void asyncRead(asio::mutable_buffer buffer, IoHandler handler) override {
        ws_.async_read_some(
            buffer,
            [self = this->shared_from_this(), handler = std::move(handler)](
                const error_code &ec, std::size_t n) { handler(ec, n); });
      }

      void asyncWrite(asio::const_buffer buffer, IoHandler handler) override {
        ws_.async_write(
            buffer,
            [self = this->shared_from_this(), handler = std::move(handler)](
                const error_code &ec, std::size_t n) { handler(ec, n); });
      }

      // An open connection ends with the close handshake, in the
      // background; anything else is dropped at once.
      void close() override {
        error_code ec;
        resolver_.cancel();
        if (!ws_.is_open() || closing_) {
          beast::get_lowest_layer(ws_).close(ec);
          return;
        }
        closing_ = true;
        ws_.async_close(websocket::close_code::normal,
                        [self = this->shared_from_this()](const error_code &) {
                          error_code ignored;
                          beast::get_lowest_layer(self->ws_).close(ignored);
                        });
      }

      const CertificateInfo *certificate() const override {
        return certificate_ ? &*certificate_ : nullptr;
      }

      // The upgrade request goes only now, after the certificate is
      // trusted: it carries the path, which may hold a secret.
      void asyncOpen(ConnectHandler handler) override {
        upgrade(handler);
      }

    private:
#ifdef TELNETICA_TLS
      void tlsHandshake(const ConnectHandler &handler) {
        if constexpr (kSecure) {
          verifier_.prepare(ws_.next_layer(), host_);
          ws_.next_layer().async_handshake(
              asio::ssl::stream_base::client,
              [self = this->shared_from_this(), handler](const error_code &ec) {
                if (ec) {
                  handler(ec, ConnectStep::Handshake);
                  return;
                }
                self->certificate_ = self->verifier_.finish(
                    self->ws_.next_layer().native_handle(), self->host_,
                    self->port_);
                if (!self->certificate_) {
                  handler(
                      asio::error::make_error_code(asio::error::no_permission),
                      ConnectStep::Handshake);
                  return;
                }
                handler({}, ConnectStep::Done);
              });
        }
      }
#else
      void tlsHandshake(const ConnectHandler &) {}
#endif

      void upgrade(const ConnectHandler &handler) {
        // The session's own timer bounds the opening handshake; this one
        // bounds the closing one.
        ws_.set_option(websocket::stream_base::timeout{
            .handshake_timeout = std::chrono::seconds(15),
            .idle_timeout      = websocket::stream_base::none(),
            .keep_alive_pings  = false});
        ws_.set_option(websocket::stream_base::decorator(
            [subprotocol = target_.subprotocol](websocket::request_type &r) {
              r.set(http::field::user_agent, "Telnetica");
              if (!subprotocol.empty())
                r.set(http::field::sec_websocket_protocol, subprotocol);
            }));
        log::write("websocket",
                   "upgrading " + target_.path +
                       (target_.subprotocol.empty()
                            ? std::string()
                            : ", offering " + target_.subprotocol));
        ws_.async_handshake(
            response_, webSocketHostHeader(host_, port_, kSecure), target_.path,
            [self = this->shared_from_this(), handler](const error_code &ec) {
              if (ec) {
                handler(self->upgradeError(ec), ConnectStep::Upgrade);
                return;
              }
              self->ws_.binary(true);
              const auto chosen =
                  self->response_[http::field::sec_websocket_protocol];
              log::write("websocket", chosen.empty() ? std::string("open")
                                                     : "open, subprotocol " +
                                                           std::string(chosen));
              handler({}, ConnectStep::Done);
            });
      }

      // An HTTP answer other than 101 says why; an answer that is not HTTP,
      // or not a proper upgrade, is not a WebSocket server. Network errors
      // stay as they are.
      error_code upgradeError(const error_code &ec) const {
        if (ec == websocket::error::upgrade_declined) {
          const unsigned status = response_.result_int();
          log::write("websocket", "server answered HTTP " +
                                      std::to_string(status) + " " +
                                      std::string(response_.reason()));
          return make_error_code(upgradeErrorFor(status));
        }
        log::write("websocket", "handshake failed: " + ec.message());
        if (ec == beast::error::timeout)
          return asio::error::make_error_code(asio::error::timed_out);
        if (ec.category() == boost::system::system_category())
          return ec;
        return make_error_code(UpgradeError::NotWebSocket);
      }

      tcp::resolver                  resolver_;
      websocket::stream<Next>        ws_;
      WebSocketTarget                target_;
      std::string                    host_;
      std::uint16_t                  port_ = 0;
      websocket::response_type       response_;
      bool                           closing_ = false;
      std::optional<CertificateInfo> certificate_;
#ifdef TELNETICA_TLS
      TlsVerifier verifier_;
#endif
    };

  }  // namespace

  std::shared_ptr<Transport> makeWebSocketTransport(asio::io_context &io,
                                                    bool              secure,
                                                    WebSocketTarget   target) {
    if (secure) {
#ifdef TELNETICA_TLS
      return std::make_shared<
          WebSocketTransport<asio::ssl::stream<tcp::socket>>>(
          io, std::move(target), clientTlsContext());
#else
      return nullptr;
#endif
    }
    return std::make_shared<WebSocketTransport<tcp::socket>>(io,
                                                             std::move(target));
  }

}  // namespace telnetica::net
