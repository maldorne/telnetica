#include <doctest/doctest.h>

#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <boost/asio/io_context.hpp>
#include <boost/asio/post.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/json.hpp>

#include "core/log/debug_log.hpp"
#include "core/mcp/server.hpp"
#include "mcp/fake_host.hpp"

using namespace std::chrono_literals;
namespace json = boost::json;
namespace mcp  = telnetica::mcp;
using telnetica::SessionState;

namespace {

  const std::string kToken(64, 'a');

  class Capture final : public telnetica::log::Sink {
  public:
    void write(std::string_view line) override {
      lines.emplace_back(line);
    }
    std::vector<std::string> lines;
  };

  struct Fixture {
    boost::asio::io_context          io;
    std::shared_ptr<mcp::Transcript> transcript =
        std::make_shared<mcp::Transcript>();
    std::shared_ptr<test_support::FakeHost> host =
        std::make_shared<test_support::FakeHost>(transcript);
    // Added to the real time, so a test can move it on.
    mcp::Clock::duration         offset{};
    std::shared_ptr<mcp::Server> server;

    Fixture() {
      server = std::make_shared<mcp::Server>(
          io.get_executor(), host, transcript,
          mcp::ServerOptions{
              .token         = kToken,
              .version       = "9.9.9",
              .poll          = 2ms,
              .connectWait   = 500ms,
              .connectSettle = 20ms,
              .now           = [this] { return mcp::Clock::now() + offset; }});
    }

    mcp::HttpResponse handle(mcp::HttpRequest request) {
      std::optional<mcp::HttpResponse> out;
      server->handle(std::move(request),
                     [&out](mcp::HttpResponse r) { out = std::move(r); });
      io.restart();
      while (!out && io.run_one_for(5s) > 0) {
      }
      REQUIRE(out);
      return *out;
    }

    mcp::HttpRequest post(const json::value &body, std::string session = {}) {
      return {.method          = "POST",
              .target          = "/mcp",
              .host            = "127.0.0.1:5155",
              .origin          = {},
              .authorization   = "Bearer " + kToken,
              .sessionId       = std::move(session),
              .protocolVersion = {},
              .body            = json::serialize(body)};
    }

    std::string initialize(std::string version = "2025-06-18") {
      const auto r = handle(
          post({{"jsonrpc", "2.0"},
                {"id", 1},
                {"method", "initialize"},
                {"params",
                 {{"protocolVersion", version},
                  {"capabilities", json::object()},
                  {"clientInfo", {{"name", "test"}, {"version", "1"}}}}}}));
      REQUIRE(r.status == 200);
      return r.header("Mcp-Session-Id");
    }

    json::value rpc(const std::string &session, std::string_view method,
                    json::value params = json::object()) {
      const auto r = handle(post({{"jsonrpc", "2.0"},
                                  {"id", 7},
                                  {"method", method},
                                  {"params", std::move(params)}},
                                 session));
      REQUIRE(r.status == 200);
      CHECK(r.contentType == "application/json");
      return json::parse(r.body);
    }

    // A tool's result (a CallToolResult).
    json::object tool(std::string_view name, json::object arguments = {}) {
      if (session.empty())
        session = initialize();
      const auto reply =
          rpc(session, "tools/call",
              {{"name", name}, {"arguments", std::move(arguments)}});
      REQUIRE(reply.as_object().contains("result"));
      return reply.at("result").as_object();
    }

    std::string session;
  };

  // Every text block of a tool result, one after the other.
  std::string text(const json::object &result) {
    std::string out;
    for (const auto &block : result.at("content").as_array())
      out += std::string(block.at("text").as_string()) + "\n";
    return out;
  }

  bool isError(const json::object &result) {
    return result.at("isError").as_bool();
  }

}  // namespace

TEST_CASE("mcp: initialize gives a session, the server's name and tools") {
  Fixture    f;
  const auto r =
      f.handle(f.post({{"jsonrpc", "2.0"},
                       {"id", 1},
                       {"method", "initialize"},
                       {"params", {{"protocolVersion", "2025-06-18"}}}}));
  CHECK(r.status == 200);
  const std::string session = r.header("Mcp-Session-Id");
  CHECK(session.size() == 32);
  for (const char c : session)
    CHECK((c >= 0x21 && c <= 0x7e));
  const auto result = json::parse(r.body).at("result");
  CHECK(result.at("protocolVersion") == "2025-06-18");
  CHECK(result.at("serverInfo").at("name") == "telnetica");
  CHECK(result.at("serverInfo").at("version") == "9.9.9");
  CHECK(result.at("capabilities").as_object().contains("tools"));
  CHECK(json::parse(r.body).at("id") == 1);
}

TEST_CASE("mcp: the protocol version is the client's when supported") {
  Fixture    f;
  const auto ask = [&f](std::string version) {
    const auto r =
        f.handle(f.post({{"jsonrpc", "2.0"},
                         {"id", 1},
                         {"method", "initialize"},
                         {"params", {{"protocolVersion", version}}}}));
    return std::string(
        json::parse(r.body).at("result").at("protocolVersion").as_string());
  };
  CHECK(ask("2025-03-26") == "2025-03-26");
  CHECK(ask("2025-06-18") == "2025-06-18");
  CHECK(ask("2099-01-01") == "2025-06-18");
}

TEST_CASE("mcp: a request needs the token") {
  Fixture f;
  auto    request = f.post({{"jsonrpc", "2.0"}, {"id", 1}, {"method", "ping"}});
  request.authorization.clear();
  auto r = f.handle(request);
  CHECK(r.status == 401);
  CHECK(r.header("WWW-Authenticate") == "Bearer");
  request.authorization = "Bearer " + std::string(64, 'b');
  CHECK(f.handle(request).status == 401);
  request.authorization = "Bearer " + kToken.substr(1);
  CHECK(f.handle(request).status == 401);
  request.authorization = "Basic " + kToken;
  CHECK(f.handle(request).status == 401);
  // The scheme's case does not matter.
  const std::string session = f.initialize();
  auto              ping =
      f.post({{"jsonrpc", "2.0"}, {"id", 2}, {"method", "ping"}}, session);
  ping.authorization = "bearer " + kToken;
  CHECK(f.handle(ping).status == 200);
}

TEST_CASE("mcp: a new token ends the sessions") {
  Fixture           f;
  const std::string session = f.initialize();
  f.server->setToken(std::string(64, 'c'));
  auto ping =
      f.post({{"jsonrpc", "2.0"}, {"id", 2}, {"method", "ping"}}, session);
  CHECK(f.handle(ping).status == 401);
  ping.authorization = "Bearer " + std::string(64, 'c');
  CHECK(f.handle(ping).status == 404);
}

TEST_CASE("mcp: pages from other sites are refused") {
  Fixture f;
  auto    request =
      f.post({{"jsonrpc", "2.0"}, {"id", 1}, {"method", "initialize"}});
  request.origin = "https://evil.example";
  CHECK(f.handle(request).status == 403);
  request.origin = "http://localhost.evil.example";
  CHECK(f.handle(request).status == 403);
  request.origin = "null";
  CHECK(f.handle(request).status == 403);
  request.origin = "http://localhost:3000";
  CHECK(f.handle(request).status == 200);
  request.origin = "http://127.0.0.1";
  CHECK(f.handle(request).status == 200);
  request.origin = "http://[::1]:8080";
  CHECK(f.handle(request).status == 200);
  // DNS rebinding: the page's own name in Host.
  request.origin = {};
  request.host   = "evil.example:5155";
  CHECK(f.handle(request).status == 403);
  request.host = "localhost:5155";
  CHECK(f.handle(request).status == 200);
}

TEST_CASE("mcp: the origin is checked before the token") {
  Fixture f;
  auto    request =
      f.post({{"jsonrpc", "2.0"}, {"id", 1}, {"method", "initialize"}});
  request.origin        = "https://evil.example";
  request.authorization = {};
  CHECK(f.handle(request).status == 403);
}

TEST_CASE("mcp: messages after initialize need their session") {
  Fixture    f;
  const auto ping =
      json::object{{"jsonrpc", "2.0"}, {"id", 2}, {"method", "ping"}};
  CHECK(f.handle(f.post(ping)).status == 400);
  CHECK(f.handle(f.post(ping, "nope")).status == 404);
  const std::string session = f.initialize();
  const auto        r       = f.handle(f.post(ping, session));
  CHECK(r.status == 200);
  CHECK(json::parse(r.body).at("result").as_object().empty());
  // DELETE ends it.
  auto end   = f.post(ping, session);
  end.method = "DELETE";
  end.body.clear();
  CHECK(f.handle(end).status == 204);
  CHECK(f.handle(f.post(ping, session)).status == 404);
  CHECK(f.handle(end).status == 404);
}

TEST_CASE("mcp: GET is not allowed (no SSE) and only /mcp exists") {
  Fixture f;
  auto    get = f.post(json::object());
  get.method  = "GET";
  get.body.clear();
  const auto r = f.handle(get);
  CHECK(r.status == 405);
  CHECK(r.header("Allow") == "POST, DELETE");
  auto other =
      f.post({{"jsonrpc", "2.0"}, {"id", 1}, {"method", "initialize"}});
  other.target = "/";
  CHECK(f.handle(other).status == 404);
  other.target = "/mcp?x=1";
  CHECK(f.handle(other).status == 200);
}

TEST_CASE("mcp: broken messages get JSON-RPC errors") {
  Fixture           f;
  const std::string session = f.initialize();
  auto              bad     = f.post(json::object(), session);
  bad.body                  = "{not json";
  auto r                    = f.handle(bad);
  CHECK(r.status == 400);
  CHECK(json::parse(r.body).at("error").at("code") == -32700);
  bad.body = R"([{"jsonrpc":"2.0","id":1,"method":"ping"}])";
  r        = f.handle(bad);
  CHECK(r.status == 400);
  CHECK(json::parse(r.body).at("error").at("code") == -32600);
  bad.body = R"({"id":1,"method":"ping"})";
  CHECK(f.handle(bad).status == 400);
  const auto unknown = f.rpc(session, "resources/list");
  CHECK(unknown.at("error").at("code") == -32601);
  CHECK(unknown.at("id") == 7);
}

TEST_CASE("mcp: notifications and responses are accepted with 202") {
  Fixture           f;
  const std::string session = f.initialize();
  auto              r       = f.handle(f.post(
      {{"jsonrpc", "2.0"}, {"method", "notifications/initialized"}}, session));
  CHECK(r.status == 202);
  CHECK(r.body.empty());
  r = f.handle(f.post(
      {{"jsonrpc", "2.0"}, {"id", 3}, {"result", json::object()}}, session));
  CHECK(r.status == 202);
}

TEST_CASE("mcp: an unsupported protocol version header is refused") {
  Fixture           f;
  const std::string session = f.initialize();
  auto              request =
      f.post({{"jsonrpc", "2.0"}, {"id", 2}, {"method", "ping"}}, session);
  request.protocolVersion = "1999-01-01";
  CHECK(f.handle(request).status == 400);
  request.protocolVersion = "2025-03-26";
  CHECK(f.handle(request).status == 200);
  request.protocolVersion = "2025-06-18";
  CHECK(f.handle(request).status == 200);
}

TEST_CASE("mcp: tools/list describes every tool with an input schema") {
  Fixture           f;
  const std::string session = f.initialize();
  const auto        tools =
      f.rpc(session, "tools/list").at("result").at("tools").as_array();
  std::vector<std::string> names;
  for (const auto &tool : tools) {
    names.emplace_back(tool.at("name").as_string());
    CHECK(tool.at("inputSchema").at("type") == "object");
    CHECK_FALSE(tool.at("description").as_string().empty());
  }
  CHECK(names == std::vector<std::string>{"status", "list_muds", "connect",
                                          "disconnect", "send", "read_output"});
}

TEST_CASE("mcp: an unknown tool is a JSON-RPC error") {
  Fixture           f;
  const std::string session = f.initialize();
  const auto reply = f.rpc(session, "tools/call", {{"name", "type_password"}});
  CHECK(reply.at("error").at("code") == -32602);
}

TEST_CASE("mcp: status") {
  Fixture f;
  f.host->current   = {.state     = SessionState::Connected,
                       .mud       = "Test MUD",
                       .host      = "127.0.0.1",
                       .port      = 4111,
                       .transport = telnetica::TransportKind::Tls,
                       .encoding  = "iso-8859-1"};
  const auto result = f.tool("status");
  CHECK_FALSE(isError(result));
  const auto &s = result.at("structuredContent");
  CHECK(s.at("state") == "connected");
  CHECK(s.at("mud") == "Test MUD");
  CHECK(s.at("port") == 4111);
  CHECK(s.at("transport") == "tls");
  CHECK(s.at("encoding") == "iso-8859-1");
  CHECK(s.at("password_mode") == false);
  CHECK(json::parse(result.at("content").at(0).at("text").as_string()) == s);
}

TEST_CASE("mcp: list_muds gives names and characters, never passwords") {
  Fixture f;
  f.host->saved      = {{.name       = "Test MUD",
                         .host       = "127.0.0.1",
                         .port       = 4111,
                         .encoding   = "utf-8",
                         .characters = {"Mira", "Oren"}}};
  const auto  result = f.tool("list_muds");
  const auto &muds   = result.at("structuredContent").at("muds").as_array();
  REQUIRE(muds.size() == 1);
  CHECK(muds[0].at("name") == "Test MUD");
  CHECK(muds[0].at("characters") == json::array{"Mira", "Oren"});
  CHECK(muds[0].at("transport") == "telnet");
}

TEST_CASE("mcp: connect waits for the connection and returns the first lines") {
  Fixture f;
  // Connected on the third look, with a banner.
  f.host->onStatus = [&f](mcp::AgentStatus &s) {
    if (s.state == SessionState::Connecting && f.host->statusCalls >= 3) {
      f.host->connectNow();
      f.transcript->append("Welcome to the test MUD");
      f.transcript->setPartial("Name: ");
    }
  };
  const auto result = f.tool("connect", {{"mud", "Test MUD"}});
  CHECK_FALSE(isError(result));
  CHECK(result.at("structuredContent").at("state") == "connected");
  const std::string out = text(result);
  CHECK(out.find("Connected to Test MUD.") != std::string::npos);
  CHECK(out.find("Welcome to the test MUD\nName: ") != std::string::npos);
  REQUIRE(f.host->connects.size() == 1);
  CHECK(f.host->connects[0].mud == "Test MUD");
  CHECK(f.host->replaced[0] == false);
}

TEST_CASE("mcp: connect reports a failure") {
  Fixture f;
  f.host->onStatus = [](mcp::AgentStatus &s) {
    s.state   = SessionState::Disconnected;
    s.failure = "refused";
  };
  const auto result =
      f.tool("connect", {{"host", "127.0.0.1"}, {"port", 4129}});
  CHECK(isError(result));
  CHECK(text(result).find("Could not connect (refused).") != std::string::npos);
  REQUIRE(f.host->connects.size() == 1);
  CHECK(f.host->connects[0].host == "127.0.0.1");
  CHECK(f.host->connects[0].port == 4129);
}

TEST_CASE("mcp: connect refuses a live session unless asked to replace it") {
  Fixture f;
  f.host->connectNow();
  auto result = f.tool("connect", {{"mud", "Test MUD"}});
  CHECK(isError(result));
  CHECK(text(result).find("replace") != std::string::npos);
  f.host->onStatus = [&f](mcp::AgentStatus &) { f.host->connectNow(); };
  result = f.tool("connect", {{"mud", "Test MUD"}, {"replace", true}});
  CHECK_FALSE(isError(result));
  CHECK(f.host->replaced.back() == true);
}

TEST_CASE("mcp: connect checks its arguments") {
  Fixture    f;
  const auto refused = [&f](json::object args) {
    const auto result = f.tool("connect", std::move(args));
    return isError(result);
  };
  CHECK(refused({}));
  CHECK(refused({{"mud", "Test MUD"}, {"host", "example.org"}}));
  CHECK(refused({{"host", "example.org"}, {"port", 0}}));
  CHECK(refused({{"host", "example.org"}, {"port", 70000}}));
  CHECK(refused({{"host", "example.org"}, {"port", "23"}}));
  CHECK(refused({{"host", "user@example.org"}}));
  CHECK(refused({{"host", "example.org"}, {"transport", "gopher"}}));
  CHECK(refused({{"host", "example.org"}, {"encoding", "klingon"}}));
  CHECK(refused({{"host", "example.org"}, {"character", "Mira"}}));
  CHECK(refused({{"mud", "Test MUD"}, {"port", 23}}));
  CHECK(refused({{"mud", "Nowhere"}}));
  CHECK(refused({{"mud", "Test MUD"}, {"replace", "yes"}}));
  // None of those reached the app but the unknown name.
  REQUIRE(f.host->connects.size() == 1);
  CHECK(f.host->connects[0].mud == "Nowhere");
}

TEST_CASE("mcp: connect canonicalises the encoding and the path") {
  Fixture f;
  f.host->onStatus = [&f](mcp::AgentStatus &) { f.host->connectNow(); };
  f.tool("connect", {{"host", "example.org"},
                     {"port", 4080},
                     {"transport", "ws"},
                     {"path", "ws"},
                     {"encoding", "Latin1"}});
  REQUIRE(f.host->connects.size() == 1);
  CHECK(f.host->connects[0].transport == telnetica::TransportKind::Ws);
  CHECK(f.host->connects[0].path == "/ws");
  CHECK(f.host->connects[0].encoding == "iso-8859-1");
}

TEST_CASE("mcp: disconnect") {
  Fixture f;
  CHECK(isError(f.tool("disconnect")));
  f.host->connectNow();
  const auto result = f.tool("disconnect");
  CHECK_FALSE(isError(result));
  CHECK(f.host->current.state == SessionState::Disconnected);
}

TEST_CASE("mcp: send returns what arrives until wait_for matches") {
  Fixture f;
  f.host->connectNow();
  f.transcript->setPartial("> ");
  boost::asio::steady_timer later(f.io);
  f.host->onSend = [&f, &later](const std::string &command) {
    f.transcript->append("> " + command);
    f.transcript->append("A small room.");
    // The prompt comes a moment later.
    later.expires_after(20ms);
    later.async_wait([&f](const boost::system::error_code &) {
      f.transcript->append("Exits: north");
      f.transcript->setPartial("HP 10> ");
    });
  };
  const auto result = f.tool(
      "send",
      {{"command", "look"}, {"wait_for", "^HP \\d+>"}, {"timeout_ms", 3000}});
  CHECK_FALSE(isError(result));
  CHECK(f.host->sent == std::vector<std::string>{"look"});
  CHECK(result.at("structuredContent").at("matched") == true);
  const std::string out = text(result);
  CHECK(out.find("wait_for matched") != std::string::npos);
  CHECK(out.find("> look\nA small room.\nExits: north\nHP 10> ") !=
        std::string::npos);
}

TEST_CASE("mcp: send stops waiting at the timeout") {
  Fixture f;
  f.host->connectNow();
  f.host->onSend = [&f](const std::string &) { f.transcript->append("Huh?"); };
  const auto start = std::chrono::steady_clock::now();
  const auto result =
      f.tool("send",
             {{"command", "xyzzy"}, {"wait_for", "never"}, {"timeout_ms", 60}});
  CHECK(std::chrono::steady_clock::now() - start >= 60ms);
  CHECK_FALSE(isError(result));
  CHECK(result.at("structuredContent").at("matched") == false);
  CHECK(text(result).find("did not match within 60 ms") != std::string::npos);
  CHECK(text(result).find("Huh?") != std::string::npos);
}

TEST_CASE("mcp: send stops waiting when the connection ends") {
  Fixture f;
  f.host->connectNow();
  f.host->onSend = [&f](const std::string &) {
    f.transcript->append("Bye.");
    f.transcript->setConnected(false);
  };
  const auto start  = std::chrono::steady_clock::now();
  const auto result = f.tool(
      "send",
      {{"command", "quit"}, {"wait_for", "never"}, {"timeout_ms", 5000}});
  CHECK(std::chrono::steady_clock::now() - start < 2s);
  CHECK(text(result).find("The connection has ended.") != std::string::npos);
}

TEST_CASE("mcp: wait_for looks at the start of long lines, a little at a "
          "time") {
  // std::regex takes time quadratic in a line's length for patterns as
  // plain as ".*x": on the MUD's longest lines that would hold the server's
  // thread (and the window, which waits for it to stop) for minutes.
  Fixture f;
  f.host->connectNow();
  const std::string head(mcp::kMaxMatchBytes, 'a');
  f.host->onSend = [&f, &head](const std::string &) {
    for (int i = 0; i < 3; ++i)
      f.transcript->append(head + std::string(15000, 'b'));
    for (int i = 0; i < 8; ++i)
      f.transcript->append(head);
    f.transcript->append("done x");
  };
  const std::string                session = f.initialize();
  std::optional<mcp::HttpResponse> out;
  f.server->handle(f.post({{"jsonrpc", "2.0"},
                           {"id", 7},
                           {"method", "tools/call"},
                           {"params",
                            {{"name", "send"},
                             {"arguments",
                              {{"command", "look"},
                               {"wait_for", ".*x"},
                               {"timeout_ms", 30000}}}}}},
                          session),
                   [&out](mcp::HttpResponse r) { out = std::move(r); });
  // Each step of the wait is short, however long the lines.
  auto longest = std::chrono::steady_clock::duration::zero();
  f.io.restart();
  while (!out) {
    const auto start = std::chrono::steady_clock::now();
    if (f.io.run_one_for(5s) == 0)
      break;
    longest = std::max(longest, std::chrono::steady_clock::now() - start);
  }
  REQUIRE(out);
  CHECK(longest < 1500ms);
  const auto result = json::parse(out->body).at("result").as_object();
  CHECK(result.at("structuredContent").at("matched") == true);
  CHECK(text(result).find("done x") != std::string::npos);
}

TEST_CASE("mcp: a number too large for a whole number is refused") {
  // Converting it would be undefined behaviour (caught by UBSan builds).
  Fixture f;
  f.host->connectNow();
  for (const double n : {1e300, -1e300, 9.3e18}) {
    CHECK(isError(f.tool("send", {{"command", "look"}, {"timeout_ms", n}})));
    CHECK(isError(f.tool("read_output", {{"lines", n}})));
  }
  CHECK(f.host->sent.empty());
}

TEST_CASE("mcp: a wait_for that is not a regular expression is refused") {
  Fixture f;
  f.host->connectNow();
  const auto result = f.tool("send", {{"command", "look"}, {"wait_for", "(("}});
  CHECK(isError(result));
  CHECK(f.host->sent.empty());
}

TEST_CASE("mcp: send is bounded") {
  Fixture f;
  f.host->connectNow();
  CHECK(isError(f.tool("send", {{"command", std::string(2001, 'x')}})));
  CHECK(isError(f.tool("send", {{"command", "look\nquit"}})));
  CHECK(isError(f.tool("send", {{"command", "a\x1b[0m"}})));
  CHECK(isError(f.tool("send", {{"command", "look"}, {"timeout_ms", 30001}})));
  CHECK(isError(f.tool("send", {{"command", "look"}, {"timeout_ms", -1}})));
  CHECK(isError(f.tool("send", {{"command", 5}})));
  CHECK(isError(f.tool(
      "send", {{"command", "look"}, {"wait_for", std::string(1001, 'a')}})));
  CHECK(f.host->sent.empty());
  CHECK_FALSE(isError(f.tool(
      "send", {{"command", std::string(2000, 'x')}, {"timeout_ms", 0}})));
  CHECK(f.host->sent.size() == 1);
}

TEST_CASE("mcp: at most ten sends a second") {
  Fixture f;
  f.host->connectNow();
  for (int i = 0; i < 10; ++i)
    CHECK_FALSE(isError(f.tool("send", {{"command", "n"}, {"timeout_ms", 0}})));
  const auto refused = f.tool("send", {{"command", "n"}, {"timeout_ms", 0}});
  CHECK(isError(refused));
  CHECK(text(refused).find("at most 10 a second") != std::string::npos);
  CHECK(f.host->sent.size() == 10);
  f.offset += 1s;
  CHECK_FALSE(isError(f.tool("send", {{"command", "n"}, {"timeout_ms", 0}})));
}

TEST_CASE("mcp: send is refused while the MUD asks for a password") {
  Fixture f;
  f.host->connectNow();
  f.host->current.passwordMode = true;
  const auto result            = f.tool("send", {{"command", "hunter2"}});
  CHECK(isError(result));
  CHECK(text(result).find("password") != std::string::npos);
  CHECK(f.host->sent.empty());
}

TEST_CASE("mcp: send is refused when not connected") {
  Fixture    f;
  const auto result = f.tool("send", {{"command", "look"}});
  CHECK(isError(result));
  CHECK(text(result).find("Not connected") != std::string::npos);
}

TEST_CASE("mcp: read_output gives the last lines, the prompt last") {
  Fixture f;
  for (int i = 1; i <= 10; ++i)
    f.transcript->append("line " + std::to_string(i));
  f.transcript->setPartial("> ");
  const auto result = f.tool("read_output", {{"lines", 3}});
  CHECK(text(result).find("line 9\nline 10\n> ") != std::string::npos);
  CHECK(text(result).find("line 8") == std::string::npos);
  CHECK(isError(f.tool("read_output", {{"lines", 0}})));
  CHECK(isError(f.tool("read_output", {{"lines", 501}})));
  CHECK_FALSE(isError(f.tool("read_output", {{"lines", 500}})));
}

TEST_CASE("mcp: replies stay under 64 KB") {
  Fixture f;
  f.host->connectNow();
  // Quotes and controls are longer once escaped.
  const std::string wide(300, '"');
  for (int i = 0; i < 2000; ++i)
    f.transcript->append(wide + std::to_string(i));
  f.session    = f.initialize();
  const auto r = f.handle(f.post(
      {{"jsonrpc", "2.0"},
       {"id", 9},
       {"method", "tools/call"},
       {"params", {{"name", "read_output"}, {"arguments", {{"lines", 500}}}}}},
      f.session));
  CHECK(r.body.size() <= mcp::kMaxReplyBytes);
  const auto result = json::parse(r.body).at("result").as_object();
  // The last lines are the ones kept.
  CHECK(text(result).find(wide + "1999") != std::string::npos);
  CHECK(text(result).find("[earlier lines left out]") != std::string::npos);

  f.host->onSend = [&f, &wide](const std::string &) {
    for (int i = 0; i < 1000; ++i)
      f.transcript->append(wide);
  };
  const auto sent = f.handle(
      f.post({{"jsonrpc", "2.0"},
              {"id", 10},
              {"method", "tools/call"},
              {"params",
               {{"name", "send"},
                {"arguments", {{"command", "flood"}, {"timeout_ms", 10}}}}}},
             f.session));
  CHECK(sent.body.size() <= mcp::kMaxReplyBytes);
}

TEST_CASE("mcp: an agent counts as present for a minute after a request") {
  Fixture f;
  CHECK_FALSE(f.server->agentActive());
  f.initialize();
  CHECK(f.server->agentActive());
  f.offset += 59s;
  CHECK(f.server->agentActive());
  f.offset += 2s;
  CHECK_FALSE(f.server->agentActive());
}

TEST_CASE("mcp: the debug log names each tool call, never what is sent") {
  auto capture = std::make_shared<Capture>();
  telnetica::log::setSink(capture);
  {
    Fixture f;
    f.host->connectNow();
    f.tool("send", {{"command", "say secret plans"}, {"timeout_ms", 0}});
    f.tool("status");
  }
  telnetica::log::setSink(nullptr);
  bool send = false, status = false;
  for (const auto &line : capture->lines) {
    CHECK(line.find("secret plans") == std::string::npos);
    send   = send || line.ends_with("mcp: tool send");
    status = status || line.ends_with("mcp: tool status");
  }
  CHECK(send);
  CHECK(status);
}
