#include <doctest/doctest.h>

#include <memory>
#include <string>

#include <boost/asio/connect.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <boost/json.hpp>

#include "core/mcp/http_server.hpp"
#include "mcp/fake_host.hpp"

namespace asio  = boost::asio;
namespace beast = boost::beast;
namespace http  = beast::http;
namespace json  = boost::json;
namespace mcp   = telnetica::mcp;
using tcp       = asio::ip::tcp;

namespace {

  const std::string kToken(64, 'f');

  // One HTTP/1.1 client connection to the server, kept alive.
  class Client {
  public:
    explicit Client(std::uint16_t port) : socket_(io_) {
      socket_.connect({asio::ip::make_address("127.0.0.1"), port});
      host_ = "127.0.0.1:" + std::to_string(port);
    }

    http::response<http::string_body> post(const std::string &body,
                                           const std::string &token,
                                           const std::string &session = {}) {
      http::request<http::string_body> request(http::verb::post, "/mcp", 11);
      request.set(http::field::host, host_);
      request.set(http::field::content_type, "application/json");
      request.set(http::field::accept, "application/json, text/event-stream");
      if (!token.empty())
        request.set(http::field::authorization, "Bearer " + token);
      if (!session.empty())
        request.set("Mcp-Session-Id", session);
      request.keep_alive(true);
      request.body() = body;
      request.prepare_payload();
      http::write(socket_, request);
      http::response<http::string_body> response;
      http::read(socket_, buffer_, response);
      return response;
    }

  private:
    asio::io_context   io_;
    tcp::socket        socket_;
    beast::flat_buffer buffer_;
    std::string        host_;
  };

}  // namespace

TEST_CASE("mcp over HTTP: initialize, list the tools and call one") {
  auto            transcript = std::make_shared<mcp::Transcript>();
  auto            host = std::make_shared<test_support::FakeHost>(transcript);
  mcp::HttpServer server(host, transcript,
                         {.token = kToken, .version = "1.2.3"});
  const auto      port = server.start(0);
  REQUIRE(port);
  CHECK(server.running());

  Client client(*port);
  auto   r = client.post(
      R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":"t","version":"1"}}})",
      kToken);
  CHECK(r.result_int() == 200);
  CHECK(r[http::field::content_type] == "application/json");
  const std::string session(r["Mcp-Session-Id"]);
  REQUIRE(session.size() == 32);
  CHECK(json::parse(r.body()).at("result").at("serverInfo").at("version") ==
        "1.2.3");
  CHECK(server.agentActive());

  r = client.post(R"({"jsonrpc":"2.0","method":"notifications/initialized"})",
                  kToken, session);
  CHECK(r.result_int() == 202);
  r = client.post(R"({"jsonrpc":"2.0","id":2,"method":"tools/list"})", kToken,
                  session);
  CHECK(r.result_int() == 200);
  CHECK(json::parse(r.body()).at("result").at("tools").as_array().size() == 6);

  host->connectNow();
  host->onSend = [&transcript](const std::string &) {
    transcript->append("You say: hello");
    transcript->setPartial("> ");
  };
  r = client.post(
      R"({"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"send","arguments":{"command":"say hello","wait_for":"^> $"}}})",
      kToken, session);
  CHECK(r.result_int() == 200);
  const auto result = json::parse(r.body()).at("result");
  CHECK(result.at("isError") == false);
  CHECK(result.at("content").at(1).at("text") == "You say: hello\n> ");

  // Without the token: refused, on the same connection.
  r = client.post(R"({"jsonrpc":"2.0","id":4,"method":"ping"})", "", session);
  CHECK(r.result_int() == 401);
  server.stop();
  CHECK_FALSE(server.running());
  CHECK_FALSE(server.agentActive());
}

TEST_CASE("mcp over HTTP: a port in use is reported") {
  auto            transcript = std::make_shared<mcp::Transcript>();
  auto            host = std::make_shared<test_support::FakeHost>(transcript);
  mcp::HttpServer first(host, transcript, {.token = kToken});
  const auto      port = first.start(0);
  REQUIRE(port);
  mcp::HttpServer second(host, transcript, {.token = kToken});
  const auto      taken = second.start(*port);
  REQUIRE_FALSE(taken);
  CHECK(taken.error() == asio::error::address_in_use);
  CHECK_FALSE(second.running());
  // Stopped, the port is free again.
  first.stop();
  CHECK(second.start(*port));
}
