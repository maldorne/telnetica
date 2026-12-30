#include "testmud/websocket_server.hpp"

#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/redirect_error.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/beast/core/flat_buffer.hpp>
#include <boost/beast/core/stream_traits.hpp>
#include <boost/beast/http.hpp>
#include <boost/beast/websocket.hpp>

#ifdef TELNETICA_TLS
#include <boost/asio/ssl/stream.hpp>
#include <boost/beast/core/detect_ssl.hpp>
#include <boost/beast/websocket/ssl.hpp>
#include <openssl/bio.h>
#include <openssl/ssl.h>
#endif

#include "testmud/connection.hpp"

namespace testmud {

  namespace asio      = boost::asio;
  namespace beast     = boost::beast;
  namespace http      = beast::http;
  namespace websocket = beast::websocket;
  using asio::ip::tcp;
  using boost::system::error_code;
#ifdef TELNETICA_TLS
  using Context = asio::ssl::context;
#else
  struct Context;
#endif

  namespace {

    // A connection's stream inside WebSocket messages: each write is one
    // binary message; reads take any message, binary or text.
    template <typename Next>
    class WebSocketStream final : public Stream {
    public:
      explicit WebSocketStream(websocket::stream<Next> ws)
          : ws_(std::move(ws)) {}

      asio::awaitable<std::size_t> readSome(asio::mutable_buffer buffer,
                                            error_code          &ec) override {
        co_return co_await ws_.async_read_some(
            buffer, asio::redirect_error(asio::use_awaitable, ec));
      }

      asio::awaitable<void> write(asio::const_buffer bytes) override {
        co_await ws_.async_write(bytes, asio::use_awaitable);
      }

      // What the socket (and TLS) holds; a frame Beast has already read
      // whole is not counted, so drain() may leave it for the next read.
      std::size_t available() override {
        error_code  ec;
        std::size_t n = beast::get_lowest_layer(ws_).available(ec);
#ifdef TELNETICA_TLS
        if constexpr (!std::is_same_v<Next, tcp::socket>) {
          SSL *ssl = ws_.next_layer().native_handle();
          n += static_cast<std::size_t>(SSL_pending(ssl));
          n += BIO_ctrl_pending(SSL_get_rbio(ssl));
        }
#endif
        return ec ? 0 : n;
      }

      Socket &socket() override {
        return beast::get_lowest_layer(ws_);
      }

    private:
      websocket::stream<Next> ws_;
    };

    asio::awaitable<void> refuse(auto &stream, http::status status,
                                 unsigned version, std::string body) {
      http::response<http::string_body> response{status, version};
      response.set(http::field::server, "telnetica-testmud");
      response.set(http::field::content_type, "text/plain");
      response.keep_alive(false);
      response.body() = std::move(body);
      response.prepare_payload();
      error_code ec;
      co_await http::async_write(stream, response,
                                 asio::redirect_error(asio::use_awaitable, ec));
      beast::get_lowest_layer(stream).shutdown(tcp::socket::shutdown_both, ec);
      beast::get_lowest_layer(stream).close(ec);
    }

    template <typename Next>
    asio::awaitable<void> upgrade(websocket::stream<Next> ws,
                                  beast::flat_buffer     &buffer) {
      error_code                       ec;
      http::request<http::string_body> request;
      co_await http::async_read(ws.next_layer(), buffer, request,
                                asio::redirect_error(asio::use_awaitable, ec));
      if (ec)
        co_return;
      std::string_view path = request.target();
      path                  = path.substr(0, path.find('?'));
      if (path == "/forbidden") {
        co_await refuse(ws.next_layer(), http::status::forbidden,
                        request.version(), "Forbidden.\n");
        co_return;
      }
      if (path != "/" && path != "/ws") {
        co_await refuse(ws.next_layer(), http::status::not_found,
                        request.version(), "Not found.\n");
        co_return;
      }
      if (!websocket::is_upgrade(request)) {
        co_await refuse(ws.next_layer(), http::status::upgrade_required,
                        request.version(),
                        "This port takes WebSocket connections.\n");
        co_return;
      }
      std::string_view offered = request[http::field::sec_websocket_protocol];
      offered                  = offered.substr(0, offered.find(','));
      while (offered.ends_with(' '))
        offered.remove_suffix(1);
      ws.set_option(websocket::stream_base::decorator(
          [chosen = std::string(offered)](websocket::response_type &r) {
            r.set(http::field::server, "telnetica-testmud");
            if (!chosen.empty())
              r.set(http::field::sec_websocket_protocol, chosen);
          }));
      co_await ws.async_accept(request,
                               asio::redirect_error(asio::use_awaitable, ec));
      if (ec)
        co_return;
      ws.binary(true);
      co_await runConnection(
          std::make_unique<WebSocketStream<Next>>(std::move(ws)));
    }

    asio::awaitable<void> serve(tcp::socket socket, Context *tls) {
      beast::flat_buffer buffer;
#ifdef TELNETICA_TLS
      if (tls) {
        error_code ec;
        const bool secure = co_await beast::async_detect_ssl(
            socket, buffer, asio::redirect_error(asio::use_awaitable, ec));
        if (ec)
          co_return;
        if (secure) {
          asio::ssl::stream<tcp::socket> stream(std::move(socket), *tls);
          const std::size_t              used = co_await stream.async_handshake(
              asio::ssl::stream_base::server, buffer.data(),
              asio::redirect_error(asio::use_awaitable, ec));
          if (ec)
            co_return;  // a client that gave up, or does not speak TLS
          buffer.consume(used);
          co_await upgrade(websocket::stream<asio::ssl::stream<tcp::socket>>(
                               std::move(stream)),
                           buffer);
          co_return;
        }
      }
#else
      (void)tls;
#endif
      co_await upgrade(websocket::stream<tcp::socket>(std::move(socket)),
                       buffer);
    }

    asio::awaitable<void> acceptLoop(tcp::acceptor &acceptor, Context *tls) {
      for (;;) {
        tcp::socket socket =
            co_await acceptor.async_accept(asio::use_awaitable);
        asio::co_spawn(acceptor.get_executor(), serve(std::move(socket), tls),
                       asio::detached);
      }
    }

  }  // namespace

  WebSocketServer::WebSocketServer(asio::io_context        &io,
                                   const asio::ip::address &address,
                                   std::uint16_t            port)
      : acceptor_(io, tcp::endpoint(address, port)) {
    asio::co_spawn(io, acceptLoop(acceptor_, nullptr), asio::detached);
  }

#ifdef TELNETICA_TLS
  WebSocketServer::WebSocketServer(asio::io_context        &io,
                                   const asio::ip::address &address,
                                   std::uint16_t port, asio::ssl::context &tls)
      : acceptor_(io, tcp::endpoint(address, port)) {
    asio::co_spawn(io, acceptLoop(acceptor_, &tls), asio::detached);
  }
#endif

  std::uint16_t WebSocketServer::port() const {
    return acceptor_.local_endpoint().port();
  }

}  // namespace testmud
