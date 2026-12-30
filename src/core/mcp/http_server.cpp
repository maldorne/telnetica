#include "core/mcp/http_server.hpp"

#include <chrono>
#include <optional>
#include <utility>

#include <boost/asio/ip/tcp.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>

#include "core/log/debug_log.hpp"

namespace telnetica::mcp {

  namespace asio  = boost::asio;
  namespace beast = boost::beast;
  namespace http  = beast::http;
  using tcp       = asio::ip::tcp;
  using boost::system::error_code;

  namespace {

    // Bigger requests are not MCP calls Telnetica takes.
    constexpr std::uint64_t kMaxBody   = 256 * 1024;
    constexpr std::uint32_t kMaxHeader = 16 * 1024;
    // An idle keep-alive connection is closed after this.
    constexpr auto kIdle = std::chrono::seconds(60);

    std::string field(const http::request<http::string_body> &request,
                      std::string_view                        name) {
      const auto it = request.find(name);
      return it == request.end() ? std::string() : std::string(it->value());
    }

    // One client connection: requests read and answered one at a time.
    class Connection : public std::enable_shared_from_this<Connection> {
    public:
      Connection(tcp::socket socket, std::shared_ptr<Server> server)
          : stream_(std::move(socket)), server_(std::move(server)) {}

      void start() {
        read();
      }

    private:
      void read() {
        parser_.emplace();
        parser_->body_limit(kMaxBody);
        parser_->header_limit(kMaxHeader);
        stream_.expires_after(kIdle);
        http::async_read(
            stream_, buffer_, *parser_,
            [self = shared_from_this()](const error_code &ec, std::size_t) {
              self->received(ec);
            });
      }

      void received(const error_code &ec) {
        if (ec) {
          close();
          return;
        }
        auto           message = parser_->release();
        HttpRequest    request{.method = std::string(message.method_string()),
                               .target = std::string(message.target()),
                               .host   = field(message, "Host"),
                               .origin = field(message, "Origin"),
                               .authorization = field(message, "Authorization"),
                               .sessionId = field(message, "Mcp-Session-Id"),
                               .protocolVersion =
                                   field(message, "MCP-Protocol-Version"),
                               .body = std::move(message.body())};
        const bool     keepAlive = message.keep_alive();
        const unsigned version   = message.version();
        // A tool may wait for the MUD up to its timeout.
        stream_.expires_never();
        server_->handle(std::move(request),
                        [self = shared_from_this(), keepAlive,
                         version](HttpResponse response) {
                          self->write(std::move(response), keepAlive, version);
                        });
      }

      void write(HttpResponse response, bool keepAlive, unsigned version) {
        auto out = std::make_shared<http::response<http::string_body>>(
            static_cast<http::status>(response.status), version);
        out->set(http::field::server, "Telnetica");
        if (!response.contentType.empty())
          out->set(http::field::content_type, response.contentType);
        for (const auto &[name, value] : response.headers)
          out->set(name, value);
        out->keep_alive(keepAlive);
        out->body() = std::move(response.body);
        out->prepare_payload();
        stream_.expires_after(kIdle);
        http::async_write(stream_, *out,
                          [self = shared_from_this(), out,
                           keepAlive](const error_code &ec, std::size_t) {
                            if (ec || !keepAlive) {
                              self->close();
                              return;
                            }
                            self->read();
                          });
      }

      void close() {
        error_code ignored;
        stream_.socket().shutdown(tcp::socket::shutdown_both, ignored);
        stream_.socket().close(ignored);
      }

      beast::tcp_stream                                      stream_;
      beast::flat_buffer                                     buffer_;
      std::optional<http::request_parser<http::string_body>> parser_;
      std::shared_ptr<Server>                                server_;
    };

    class Listener : public std::enable_shared_from_this<Listener> {
    public:
      Listener(tcp::acceptor acceptor, std::shared_ptr<Server> server)
          : acceptor_(std::move(acceptor)), server_(std::move(server)) {}

      void accept() {
        acceptor_.async_accept([self = shared_from_this()](const error_code &ec,
                                                           tcp::socket socket) {
          if (ec == asio::error::operation_aborted)
            return;
          if (!ec)
            std::make_shared<Connection>(std::move(socket), self->server_)
                ->start();
          self->accept();
        });
      }

    private:
      tcp::acceptor           acceptor_;
      std::shared_ptr<Server> server_;
    };

  }  // namespace

  HttpServer::HttpServer(std::shared_ptr<AgentHost>  host,
                         std::shared_ptr<Transcript> transcript,
                         ServerOptions               options)
      : host_(std::move(host)), transcript_(std::move(transcript)),
        options_(std::move(options)) {}

  HttpServer::~HttpServer() {
    stop();
  }

  std::expected<std::uint16_t, error_code>
  HttpServer::start(std::uint16_t port) {
    stop();
    auto                io = std::make_unique<asio::io_context>(1);
    tcp::acceptor       acceptor(*io);
    const tcp::endpoint where(asio::ip::make_address_v4("127.0.0.1"), port);
    error_code          ec;
    acceptor.open(where.protocol(), ec);
#ifndef _WIN32
    // A port left in TIME_WAIT by the last run can be taken again at once.
    // (On Windows the option would let another program take a port in
    // use.)
    if (!ec)
      acceptor.set_option(tcp::acceptor::reuse_address(true), ec);
#endif
    if (!ec)
      acceptor.bind(where, ec);
    if (!ec)
      acceptor.listen(asio::socket_base::max_listen_connections, ec);
    if (ec) {
      log::write("mcp", "could not listen on 127.0.0.1:" +
                            std::to_string(port) + ": " + ec.message());
      return std::unexpected(ec);
    }
    const auto bound = acceptor.local_endpoint(ec).port();
    server_ = std::make_shared<Server>(io->get_executor(), host_, transcript_,
                                       options_);
    std::make_shared<Listener>(std::move(acceptor), server_)->accept();
    io_     = std::move(io);
    thread_ = std::thread([io = io_.get()] { io->run(); });
    log::write("mcp", "listening on 127.0.0.1:" + std::to_string(bound));
    return bound;
  }

  void HttpServer::stop() {
    if (!io_)
      return;
    io_->stop();
    if (thread_.joinable())
      thread_.join();
    io_.reset();  // closes the sockets and drops the waits
    server_.reset();
    log::write("mcp", "stopped");
  }

  void HttpServer::setToken(std::string token) {
    options_.token = token;
    if (server_)
      server_->setToken(std::move(token));
  }

  bool HttpServer::agentActive() const {
    return server_ && server_->agentActive();
  }

}  // namespace telnetica::mcp
