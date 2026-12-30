#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <boost/asio/any_io_executor.hpp>
#include <boost/json/fwd.hpp>

#include "core/mcp/agent_host.hpp"
#include "core/mcp/transcript.hpp"

// The in-app MCP server (https://modelcontextprotocol.io): lets an AI agent
// drive the session the window shows. This part is the protocol, without
// sockets (see http_server.hpp): MCP's Streamable HTTP transport, JSON-RPC
// 2.0 over POST on one endpoint, answered as application/json (no SSE
// streams: GET is 405).
namespace telnetica::mcp {

  inline constexpr std::string_view kEndpoint        = "/mcp";
  inline constexpr std::uint16_t    kDefaultPort     = 5155;
  inline constexpr std::string_view kProtocolVersion = "2025-06-18";
  // Also accepted when a client asks for it.
  inline constexpr std::string_view kOlderProtocolVersion = "2025-03-26";

  // Limits on what an agent may do.
  inline constexpr std::size_t               kMaxCommandBytes   = 2000;
  inline constexpr std::size_t               kMaxSendsPerSecond = 10;
  inline constexpr std::size_t               kMaxReplyBytes     = 64 * 1024;
  inline constexpr std::size_t               kMaxReadLines      = 500;
  inline constexpr std::size_t               kMaxPatternBytes   = 1000;
  // wait_for looks at most at this much of the start of each line:
  // std::regex can take time quadratic in the length of what it searches.
  inline constexpr std::size_t               kMaxMatchBytes = 1024;
  inline constexpr std::chrono::milliseconds kMaxWait{30000};
  // An agent counts as present while it made a request this recently.
  inline constexpr std::chrono::seconds kActiveWindow{60};
  // Sessions kept at once; the one heard from least recently goes first.
  inline constexpr std::size_t kMaxSessions = 8;

  // An HTTP request, with the headers the server looks at (empty when
  // absent).
  struct HttpRequest {
    std::string method;  // "POST", "GET", ...
    std::string target;  // "/mcp", maybe with a query
    std::string host;
    std::string origin;
    std::string authorization;
    std::string sessionId;        // Mcp-Session-Id
    std::string protocolVersion;  // MCP-Protocol-Version
    std::string body;
  };

  struct HttpResponse {
    int                                              status = 200;
    std::string                                      contentType;
    std::string                                      body;
    std::vector<std::pair<std::string, std::string>> headers;

    // The value of a header added, or empty.
    std::string header(std::string_view name) const;
  };

  using Clock = std::chrono::steady_clock;

  struct ServerOptions {
    std::string token;
    std::string version;  // Telnetica's, for serverInfo
    // How often a waiting call looks at the output again.
    std::chrono::milliseconds poll{50};
    // connect: how long it waits for the attempt to end, and then for the
    // MUD's first lines.
    std::chrono::milliseconds connectWait{20000};
    std::chrono::milliseconds connectSettle{1000};
    // The time, replaceable for tests.
    std::function<Clock::time_point()> now;
  };

  // Answers requests on one executor (one thread): handle() and the waits
  // it starts run there; setToken() and agentActive() may be called from
  // any thread.
  class Server : public std::enable_shared_from_this<Server> {
  public:
    Server(boost::asio::any_io_executor executor,
           std::shared_ptr<AgentHost>   host,
           std::shared_ptr<Transcript> transcript, ServerOptions options);

    // Answers one request. `done` is called once: before handle returns, or
    // later on the executor (send and connect wait for the MUD).
    void handle(HttpRequest request, std::function<void(HttpResponse)> done);

    // A new token: every session ends.
    void setToken(std::string token);

    // Whether an agent made a request within kActiveWindow.
    bool agentActive() const;

  private:
    struct Session {
      Clock::time_point seen;
    };
    // Answers a tool call with its result (an MCP CallToolResult).
    using Reply = std::function<void(boost::json::object result)>;

    Clock::time_point now() const;
    bool              authorized(const HttpRequest &request) const;
    // The answer to a request (it has an id); `waiting` when it will come
    // later, through `done`.
    HttpResponse answer(const boost::json::object &message, bool *waiting,
                        std::function<void(HttpResponse)> &done);
    // False for a tool that does not exist.
    bool callTool(std::string_view name, const boost::json::object &arguments,
                  Reply reply);
    void status(const Reply &reply);
    void muds(const Reply &reply);
    void connect(const boost::json::object &arguments, Reply reply);
    void disconnect(const Reply &reply);
    void send(const boost::json::object &arguments, Reply reply);
    void readOutput(const boost::json::object &arguments, const Reply &reply);
    // Counts a send against the rate; false when there is no room.
    bool takeSend();

    boost::asio::any_io_executor                executor_;
    std::shared_ptr<AgentHost>                  host_;
    std::shared_ptr<Transcript>                 transcript_;
    ServerOptions                               options_;
    mutable std::mutex                          mutex_;  // token_ and sessions_
    std::string                                 token_;
    std::map<std::string, Session, std::less<>> sessions_;
    std::deque<Clock::time_point> sends_;  // the last sends, for the rate
  };

}  // namespace telnetica::mcp
