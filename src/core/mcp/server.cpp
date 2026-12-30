#include "core/mcp/server.hpp"

#include <algorithm>
#include <regex>
#include <utility>

#include <boost/asio/steady_timer.hpp>
#include <boost/json.hpp>

#include "core/config/mud.hpp"
#include "core/encoding/encoding.hpp"
#include "core/log/debug_log.hpp"
#include "core/mcp/token.hpp"

namespace telnetica::mcp {

  namespace json = boost::json;
  namespace asio = boost::asio;

  std::string failureId(Failure failure) {
    switch (failure) {
    case Failure::None:
      return {};
    case Failure::HostNotFound:
      return "host_not_found";
    case Failure::Refused:
      return "refused";
    case Failure::TimedOut:
      return "timed_out";
    case Failure::HostUnreachable:
      return "host_unreachable";
    case Failure::NetworkUnreachable:
      return "network_unreachable";
    case Failure::ClosedByServer:
      return "closed_by_server";
    case Failure::Reset:
      return "reset";
    case Failure::Compression:
      return "compression";
    case Failure::TlsHandshake:
      return "tls_handshake";
    case Failure::CertificateChanged:
      return "certificate_changed";
    case Failure::CertificateRejected:
      return "certificate_rejected";
    case Failure::WebSocketNotFound:
      return "websocket_not_found";
    case Failure::WebSocketForbidden:
      return "websocket_forbidden";
    case Failure::NotWebSocket:
      return "not_websocket";
    case Failure::Other:
      return "network_error";
    }
    return "network_error";
  }

  std::string HttpResponse::header(std::string_view name) const {
    for (const auto &[key, value] : headers)
      if (key == name)
        return value;
    return {};
  }

  namespace {

    // JSON-RPC error codes.
    constexpr int kParseError     = -32700;
    constexpr int kInvalidRequest = -32600;
    constexpr int kMethodNotFound = -32601;
    constexpr int kInvalidParams  = -32602;

    // What a reply's output may take, leaving room for the rest of it.
    constexpr std::size_t kOutputBudget = kMaxReplyBytes - 4 * 1024;

    // What the agent is told about the server at initialize.
    constexpr std::string_view kInstructions =
        "Telnetica is a MUD client. These tools drive the one session its "
        "window shows: the person at the computer sees every command you "
        "send and every line the MUD sends back, and can type too. Many MUDs "
        "forbid automated play or bots: follow the rules of the MUD you "
        "connect to. Passwords are never sent or shown to agents: when the "
        "MUD asks for one, the person types it, or a saved character logs in "
        "by itself. Use send with wait_for (a regular expression) to wait "
        "for the MUD's answer instead of fixed delays.";

    // The tools and their input schemas (JSON Schema).
    constexpr std::string_view kTools = R"([
{"name":"status","title":"Connection status",
 "description":"The state of the session in the Telnetica window: disconnected, connecting or connected; the MUD, host, port, connection type and encoding; whether the MUD is asking for a password (password_mode, when send is refused); and why the last connection ended.",
 "inputSchema":{"type":"object","properties":{},"additionalProperties":false},
 "annotations":{"readOnlyHint":true,"openWorldHint":false}},
{"name":"list_muds","title":"Saved MUDs",
 "description":"The MUDs saved in Telnetica: name, host, port, connection type, encoding and the names of their characters. Pass a name to connect.",
 "inputSchema":{"type":"object","properties":{},"additionalProperties":false},
 "annotations":{"readOnlyHint":true,"openWorldHint":false}},
{"name":"connect","title":"Connect",
 "description":"Connects the session in the Telnetica window to a saved MUD (by name, with one of its characters, which logs in by itself as in the window) or to an address. Waits until the connection is made or fails, then a moment for the MUD's first lines, and returns them. Refused while a session is live unless replace is true.",
 "inputSchema":{"type":"object","properties":{
   "mud":{"type":"string","description":"A saved MUD's name, as list_muds gives it. Leave out to connect to host and port."},
   "character":{"type":"string","description":"One of the saved MUD's characters. Left out: the one used last with that MUD."},
   "host":{"type":"string","description":"A host name or IP address, when not connecting to a saved MUD."},
   "port":{"type":"integer","minimum":1,"maximum":65535,"description":"The port (default 23)."},
   "transport":{"type":"string","enum":["telnet","tls","wss","ws"],"description":"How to connect (default telnet)."},
   "encoding":{"type":"string","description":"The MUD's text encoding, e.g. utf-8 or iso-8859-1 (default: the one in Settings)."},
   "path":{"type":"string","description":"WebSocket only: the path, e.g. /ws (default /)."},
   "replace":{"type":"boolean","description":"Drop the live session to connect (default false)."}},
  "additionalProperties":false},
 "annotations":{"destructiveHint":false,"openWorldHint":true}},
{"name":"disconnect","title":"Disconnect",
 "description":"Disconnects the session in the Telnetica window.",
 "inputSchema":{"type":"object","properties":{},"additionalProperties":false},
 "annotations":{"destructiveHint":true,"idempotentHint":true,"openWorldHint":true}},
{"name":"send","title":"Send a command",
 "description":"Sends one command to the MUD, as if typed in the Telnetica window (shown there as the person's own), and returns the lines received after it: until wait_for matches a line, or for timeout_ms. At most 2000 bytes, no line breaks, 10 sends a second. Refused while the MUD asks for a password.",
 "inputSchema":{"type":"object","properties":{
   "command":{"type":"string","maxLength":2000,"description":"The command, e.g. look."},
   "wait_for":{"type":"string","maxLength":1000,"description":"A regular expression (ECMAScript) to wait for in each line received, the prompt included; returns as soon as one matches. Only the first 1024 bytes of a line are looked at."},
   "timeout_ms":{"type":"integer","minimum":0,"maximum":30000,"description":"How long to wait: for wait_for to match (default 5000), or for lines when there is no wait_for (default 1000)."}},
  "required":["command"],"additionalProperties":false},
 "annotations":{"destructiveHint":true,"openWorldHint":true}},
{"name":"read_output","title":"Read the output",
 "description":"The last lines of the output in the Telnetica window, as plain text, the prompt last when there is one.",
 "inputSchema":{"type":"object","properties":{
   "lines":{"type":"integer","minimum":1,"maximum":500,"description":"How many lines (default 50)."}},
  "additionalProperties":false},
 "annotations":{"readOnlyHint":true,"openWorldHint":false}}
])";

    const json::array &toolList() {
      static const json::array tools = json::parse(kTools).as_array();
      return tools;
    }

    HttpResponse jsonResponse(int status, const json::value &value) {
      return {.status      = status,
              .contentType = "application/json",
              .body        = json::serialize(value),
              .headers     = {}};
    }

    HttpResponse plain(int status, std::string text) {
      return {.status      = status,
              .contentType = "text/plain; charset=utf-8",
              .body        = std::move(text) + "\n",
              .headers     = {}};
    }

    json::object rpcError(const json::value &id, int code,
                          std::string_view message) {
      return {{"jsonrpc", "2.0"},
              {"id", id},
              {"error", {{"code", code}, {"message", message}}}};
    }

    json::object rpcResult(const json::value &id, json::value result) {
      return {{"jsonrpc", "2.0"}, {"id", id}, {"result", std::move(result)}};
    }

    std::string lower(std::string_view text) {
      std::string out(text);
      for (char &c : out)
        if (c >= 'A' && c <= 'Z')
          c = static_cast<char>(c - 'A' + 'a');
      return out;
    }

    // "localhost", "127.0.0.1" or "[::1]", with or without a port.
    bool loopbackAuthority(std::string_view authority) {
      std::string text = lower(authority);
      std::string host;
      if (text.starts_with("[")) {
        const auto close = text.find(']');
        if (close == std::string::npos)
          return false;
        host = text.substr(1, close - 1);
        text = text.substr(close + 1);
        if (!text.empty() && !text.starts_with(":"))
          return false;
      } else {
        const auto colon = text.find(':');
        host             = text.substr(0, colon);
      }
      return host == "localhost" || host == "127.0.0.1" || host == "::1";
    }

    // An Origin header from a page served on this computer.
    bool loopbackOrigin(std::string_view origin) {
      const std::string text = lower(origin);
      std::string_view  rest;
      if (text.starts_with("http://"))
        rest = std::string_view(text).substr(7);
      else if (text.starts_with("https://"))
        rest = std::string_view(text).substr(8);
      else
        return false;
      if (rest.find('/') != std::string_view::npos)
        return false;
      return loopbackAuthority(rest);
    }

    bool supportedVersion(std::string_view version) {
      return version == kProtocolVersion || version == kOlderProtocolVersion;
    }

    json::object toolText(std::string text, bool error = false) {
      json::array content;
      content.push_back({{"type", "text"}, {"text", std::move(text)}});
      return {{"content", std::move(content)}, {"isError", error}};
    }

    json::object toolError(std::string text) {
      return toolText(std::move(text), true);
    }

    // `sentence`, then `output` (its end, as much as fits in a reply) as a
    // second text block when there is any.
    json::object withOutput(std::string sentence, const std::string &output,
                            bool error = false, json::object structured = {}) {
      std::size_t budget = kOutputBudget;
      for (;;) {
        bool        cut  = false;
        std::string tail = keepTail(output, budget, &cut);
        json::array content;
        content.push_back({{"type", "text"}, {"text", sentence}});
        if (!tail.empty())
          content.push_back(
              {{"type", "text"},
               {"text", (cut ? "[earlier lines left out]\n" : "") + tail}});
        json::object result{{"content", std::move(content)},
                            {"isError", error}};
        if (!structured.empty())
          result["structuredContent"] = structured;
        // Escapes can make the JSON longer than the text.
        if (json::serialize(result).size() <= kOutputBudget || budget < 1024)
          return result;
        budget = budget * 3 / 4;
      }
    }

    std::string joined(const Transcript::Snapshot &s) {
      std::string out;
      for (const auto &line : s.lines) {
        if (!out.empty())
          out += '\n';
        out += line;
      }
      if (!s.partial.empty()) {
        if (!out.empty())
          out += '\n';
        out += s.partial;
      }
      return out;
    }

    std::string_view stateId(SessionState state) {
      switch (state) {
      case SessionState::Connected:
        return "connected";
      case SessionState::Connecting:
        return "connecting";
      case SessionState::Disconnected:
        break;
      }
      return "disconnected";
    }

    json::object statusObject(const AgentStatus &s) {
      json::object o{{"state", stateId(s.state)}};
      if (!s.mud.empty() || !s.host.empty()) {
        o["mud"]       = s.mud;
        o["host"]      = s.host;
        o["port"]      = s.port;
        o["transport"] = transportId(s.transport);
        o["encoding"]  = s.encoding;
      }
      o["password_mode"] = s.passwordMode;
      o["local_echo"]    = s.localEcho;
      if (!s.failure.empty())
        o["failure"] = s.failure;
      return o;
    }

    std::string hostErrorText(HostError error) {
      switch (error) {
      case HostError::Unavailable:
        return "Telnetica did not answer in time. Try again.";
      case HostError::NotConnected:
        return "Not connected. Use connect first.";
      case HostError::PasswordMode:
        return "Telnetica will not send this: the MUD is asking for a "
               "password (it turned its echo off, or its prompt asks for "
               "one). Agents never type passwords. Ask the person at the "
               "computer to type it in the Telnetica window, or connect with "
               "a saved character that logs in by itself.";
      case HostError::UnknownMud:
        return "There is no saved MUD with that name. list_muds gives "
               "their names.";
      case HostError::UnknownCharacter:
        return "That MUD has no character with that name. list_muds gives "
               "their names.";
      case HostError::Busy:
        return "A session is live in the Telnetica window. Pass replace: "
               "true to drop it and connect, or disconnect first.";
      }
      return "Telnetica could not do that.";
    }

    // An optional integer argument within [low, high].
    std::optional<std::int64_t> integerArgument(const json::value *v) {
      if (!v)
        return std::nullopt;
      if (v->is_int64())
        return v->as_int64();
      if (v->is_uint64() && v->as_uint64() <= INT64_MAX)
        return static_cast<std::int64_t>(v->as_uint64());
      if (v->is_double()) {
        const double d = v->as_double();
        // Out of range, the conversion below is undefined.
        if (!(d > -9.0e18 && d < 9.0e18))
          return std::nullopt;
        if (d == static_cast<double>(static_cast<std::int64_t>(d)))
          return static_cast<std::int64_t>(d);
      }
      return std::nullopt;
    }

    // Looks at something again and again until it says it is done or the
    // time is up; then `finish(timedOut)`.
    class Poll : public std::enable_shared_from_this<Poll> {
    public:
      Poll(asio::any_io_executor executor, std::chrono::milliseconds every,
           Clock::time_point deadline, std::function<Clock::time_point()> now,
           std::function<bool()> check, std::function<void(bool)> finish)
          : timer_(executor), every_(every), deadline_(deadline),
            now_(std::move(now)), check_(std::move(check)),
            finish_(std::move(finish)) {}

      void start() {
        tick();
      }

    private:
      void tick() {
        if (check_()) {
          finish_(false);
          return;
        }
        if (now_() >= deadline_) {
          finish_(true);
          return;
        }
        timer_.expires_after(every_);
        timer_.async_wait(
            [self = shared_from_this()](const boost::system::error_code &ec) {
              if (!ec)
                self->tick();
            });
      }

      asio::steady_timer                 timer_;
      std::chrono::milliseconds          every_;
      Clock::time_point                  deadline_;
      std::function<Clock::time_point()> now_;
      std::function<bool()>              check_;
      std::function<void(bool)>          finish_;
    };

    void startPoll(asio::any_io_executor     executor,
                   std::chrono::milliseconds every, Clock::time_point deadline,
                   std::function<Clock::time_point()> now,
                   std::function<bool()>              check,
                   std::function<void(bool)>          finish) {
      std::make_shared<Poll>(std::move(executor), every, deadline,
                             std::move(now), std::move(check),
                             std::move(finish))
          ->start();
    }

    // How long one look at the lines received may take; the rest waits for
    // the next one, so the server's thread is never held for long.
    constexpr auto kMatchBudget = std::chrono::milliseconds(50);

    // Whether `pattern` is found in the first kMaxMatchBytes of `text`
    // (whole characters). A pattern too costly for the library to run on a
    // line counts as no match.
    bool found(const std::regex &pattern, std::string_view text) {
      auto flags = std::regex_constants::match_default;
      if (text.size() > kMaxMatchBytes) {
        std::size_t end = kMaxMatchBytes;
        // Never inside a character: continuation bytes are 10xxxxxx.
        while (end > 0 &&
               (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80)
          --end;
        text = text.substr(0, end);
        flags |= std::regex_constants::match_not_eol;  // not the line's end
      }
      try {
        return std::regex_search(text.begin(), text.end(), pattern, flags);
      } catch (const std::regex_error &) {
        return false;
      }
    }

  }  // namespace

  Server::Server(asio::any_io_executor       executor,
                 std::shared_ptr<AgentHost>  host,
                 std::shared_ptr<Transcript> transcript, ServerOptions options)
      : executor_(std::move(executor)), host_(std::move(host)),
        transcript_(std::move(transcript)), options_(std::move(options)),
        token_(options_.token) {
    if (!options_.now)
      options_.now = [] { return Clock::now(); };
  }

  Clock::time_point Server::now() const {
    return options_.now();
  }

  void Server::setToken(std::string token) {
    const std::lock_guard lock(mutex_);
    token_ = std::move(token);
    sessions_.clear();
  }

  bool Server::agentActive() const {
    const auto            at = now();
    const std::lock_guard lock(mutex_);
    return std::ranges::any_of(sessions_, [at](const auto &entry) {
      return at - entry.second.seen < kActiveWindow;
    });
  }

  bool Server::authorized(const HttpRequest &request) const {
    const std::string_view value = request.authorization;
    if (value.size() < 7 || lower(value.substr(0, 7)) != "bearer ")
      return false;
    std::string_view given = value.substr(7);
    while (given.starts_with(' '))
      given.remove_prefix(1);
    const std::lock_guard lock(mutex_);
    return !token_.empty() && secretsEqual(given, token_);
  }

  void Server::handle(HttpRequest                       request,
                      std::function<void(HttpResponse)> done) {
    // Only the endpoint; a query string is ignored.
    const std::string_view target =
        std::string_view(request.target).substr(0, request.target.find('?'));
    if (target != kEndpoint) {
      done(plain(404, "Not found. The MCP endpoint is /mcp."));
      return;
    }
    // Pages on other sites (DNS rebinding) never get in, whatever they
    // know.
    if ((!request.origin.empty() && !loopbackOrigin(request.origin)) ||
        (!request.host.empty() && !loopbackAuthority(request.host))) {
      log::write("mcp", "refused a request from another origin");
      done(plain(403, "Forbidden: only clients on this computer may connect."));
      return;
    }
    if (!authorized(request)) {
      log::write("mcp", "refused a request without the right token");
      HttpResponse response =
          plain(401, "Unauthorized: send the token from Telnetica's Settings, "
                     "Agents, as \"Authorization: Bearer <token>\".");
      response.headers.emplace_back("WWW-Authenticate", "Bearer");
      done(std::move(response));
      return;
    }
    if (request.method == "DELETE") {
      if (request.sessionId.empty()) {
        done(plain(400, "Bad request: no Mcp-Session-Id."));
        return;
      }
      const std::lock_guard lock(mutex_);
      if (sessions_.erase(request.sessionId) == 0) {
        done(plain(404, "No such session."));
        return;
      }
      log::write("mcp", "agent session ended");
      done({.status = 204, .contentType = {}, .body = {}, .headers = {}});
      return;
    }
    if (request.method != "POST") {
      HttpResponse response =
          plain(405, "Method not allowed: this server takes POST only (no "
                     "SSE streams).");
      response.headers.emplace_back("Allow", "POST, DELETE");
      done(std::move(response));
      return;
    }
    if (!request.protocolVersion.empty() &&
        !supportedVersion(request.protocolVersion)) {
      done(jsonResponse(400, rpcError(nullptr, kInvalidRequest,
                                      "Unsupported MCP-Protocol-Version: " +
                                          request.protocolVersion)));
      return;
    }
    boost::system::error_code ec;
    json::value               message = json::parse(request.body, ec);
    if (ec) {
      done(jsonResponse(400, rpcError(nullptr, kParseError, "Parse error")));
      return;
    }
    if (message.is_array()) {
      done(jsonResponse(400, rpcError(nullptr, kInvalidRequest,
                                      "Batches are not supported")));
      return;
    }
    const json::object *object = message.if_object();
    if (!object || !object->contains("jsonrpc") ||
        object->at("jsonrpc") != "2.0") {
      done(jsonResponse(400, rpcError(nullptr, kInvalidRequest,
                                      "Not a JSON-RPC 2.0 message")));
      return;
    }
    const json::value *method = object->if_contains("method");
    const json::value *id     = object->if_contains("id");
    if (method && !method->is_string()) {
      done(jsonResponse(400, rpcError(id ? *id : json::value(nullptr),
                                      kInvalidRequest, "Invalid method")));
      return;
    }
    const bool initialize = method && id && *method == "initialize";
    // Every message but initialize belongs to a session.
    if (!initialize) {
      if (request.sessionId.empty()) {
        done(plain(400, "Bad request: no Mcp-Session-Id. Send initialize "
                        "first."));
        return;
      }
      const std::lock_guard lock(mutex_);
      const auto            it = sessions_.find(request.sessionId);
      if (it == sessions_.end()) {
        done(plain(404, "No such session: initialize again."));
        return;
      }
      it->second.seen = now();
    }
    // Notifications and responses: accepted, nothing to answer.
    if (!method || !id) {
      done({.status = 202, .contentType = {}, .body = {}, .headers = {}});
      return;
    }
    bool         waiting  = false;
    HttpResponse response = answer(*object, &waiting, done);
    if (!waiting)
      done(std::move(response));
  }

  HttpResponse Server::answer(const json::object &message, bool *waiting,
                              std::function<void(HttpResponse)> &done) {
    const json::value   id = message.at("id");
    const std::string   method(message.at("method").as_string());
    const json::value  *paramsValue = message.if_contains("params");
    const json::object  empty;
    const json::object *params = paramsValue && paramsValue->is_object()
                                     ? &paramsValue->as_object()
                                     : &empty;
    if (method == "initialize") {
      std::string version(kProtocolVersion);
      if (const auto *asked = params->if_contains("protocolVersion");
          asked && asked->is_string() && supportedVersion(asked->as_string()))
        version = std::string(asked->as_string());
      std::string newId = randomHex(16);
      if (newId.empty())
        return jsonResponse(
            500, rpcError(id, -32603, "No random source for a session id"));
      {
        const std::lock_guard lock(mutex_);
        if (sessions_.size() >= kMaxSessions) {
          const auto oldest = std::ranges::min_element(
              sessions_, {}, [](const auto &e) { return e.second.seen; });
          sessions_.erase(oldest);
        }
        sessions_[newId] = Session{now()};
      }
      log::write("mcp", "agent session started");
      json::object result{
          {"protocolVersion", version},
          {"capabilities", {{"tools", {{"listChanged", false}}}}},
          {"serverInfo",
           {{"name", "telnetica"},
            {"title", "Telnetica"},
            {"version", options_.version}}},
          {"instructions", kInstructions}};
      HttpResponse response =
          jsonResponse(200, rpcResult(id, std::move(result)));
      response.headers.emplace_back("Mcp-Session-Id", newId);
      return response;
    }
    if (method == "ping")
      return jsonResponse(200, rpcResult(id, json::object()));
    if (method == "tools/list")
      return jsonResponse(200, rpcResult(id, {{"tools", toolList()}}));
    if (method == "tools/call") {
      const json::value *name = params->if_contains("name");
      if (!name || !name->is_string())
        return jsonResponse(
            200, rpcError(id, kInvalidParams, "tools/call needs a tool name"));
      const json::value *args = params->if_contains("arguments");
      if (args && !args->is_object() && !args->is_null())
        return jsonResponse(
            200, rpcError(id, kInvalidParams, "arguments must be an object"));
      const json::object &arguments =
          args && args->is_object() ? args->as_object() : empty;
      // The reply may come now or after a wait. The state is shared, not
      // on this frame: a later reply runs after answer() has returned.
      struct Pending {
        std::optional<json::object> immediate;
        bool                        sync = true;
      };
      auto pending = std::make_shared<Pending>();
      auto later   = std::make_shared<std::function<void(HttpResponse)>>(done);
      const bool known = callTool(
          name->as_string(), arguments,
          [pending, later, id](json::object result) {
            if (pending->sync)
              pending->immediate = std::move(result);
            else
              (*later)(jsonResponse(200, rpcResult(id, std::move(result))));
          });
      pending->sync = false;
      if (!known)
        return jsonResponse(
            200, rpcError(id, kInvalidParams,
                          "Unknown tool: " + std::string(name->as_string())));
      if (pending->immediate)
        return jsonResponse(200, rpcResult(id, std::move(*pending->immediate)));
      *waiting = true;
      return {};
    }
    return jsonResponse(
        200, rpcError(id, kMethodNotFound, "Method not found: " + method));
  }

  bool Server::callTool(std::string_view name, const json::object &arguments,
                        Reply reply) {
    if (name == "status")
      status(reply);
    else if (name == "list_muds")
      muds(reply);
    else if (name == "connect")
      connect(arguments, std::move(reply));
    else if (name == "disconnect")
      disconnect(reply);
    else if (name == "send")
      send(arguments, std::move(reply));
    else if (name == "read_output")
      readOutput(arguments, reply);
    else
      return false;
    // The name only: never what was sent.
    log::write("mcp", "tool " + std::string(name));
    return true;
  }

  void Server::status(const Reply &reply) {
    const auto s = host_->status();
    if (!s) {
      reply(toolError(hostErrorText(s.error())));
      return;
    }
    json::object o              = statusObject(*s);
    json::object result         = toolText(json::serialize(o));
    result["structuredContent"] = std::move(o);
    reply(std::move(result));
  }

  void Server::muds(const Reply &reply) {
    const auto list = host_->muds();
    if (!list) {
      reply(toolError(hostErrorText(list.error())));
      return;
    }
    json::array muds;
    for (const auto &m : *list) {
      json::array characters;
      for (const auto &c : m.characters)
        characters.emplace_back(c);
      muds.push_back({{"name", m.name},
                      {"host", m.host},
                      {"port", m.port},
                      {"transport", transportId(m.transport)},
                      {"encoding", m.encoding},
                      {"characters", std::move(characters)}});
    }
    json::object o{{"muds", std::move(muds)}};
    json::object result         = toolText(json::serialize(o));
    result["structuredContent"] = std::move(o);
    reply(std::move(result));
  }

  void Server::connect(const json::object &args, Reply reply) {
    ConnectTarget target;
    const auto    text = [&args](std::string_view key, std::string &out) {
      const json::value *v = args.if_contains(key);
      if (!v)
        return true;
      if (!v->is_string())
        return false;
      out = std::string(v->as_string());
      return true;
    };
    std::string transport;
    if (!text("mud", target.mud) || !text("character", target.character) ||
        !text("host", target.host) || !text("transport", transport) ||
        !text("encoding", target.encoding) || !text("path", target.path)) {
      reply(toolError("mud, character, host, transport, encoding and path "
                      "must be text."));
      return;
    }
    const json::value *replaceValue = args.if_contains("replace");
    if (replaceValue && !replaceValue->is_bool()) {
      reply(toolError("replace must be true or false."));
      return;
    }
    const bool replace = replaceValue && replaceValue->as_bool();
    if (target.mud.empty() == target.host.empty()) {
      reply(
          toolError("Give either mud (a saved MUD's name) or host, not both."));
      return;
    }
    if (target.mud.empty()) {
      if (!target.character.empty()) {
        reply(
            toolError("character goes with a saved MUD (mud), not with host."));
        return;
      }
      const json::value *portValue = args.if_contains("port");
      const auto         port      = integerArgument(portValue);
      if (portValue && (!port || *port < 1 || *port > 65535)) {
        reply(toolError("port must be a whole number from 1 to 65535."));
        return;
      }
      if (port)
        target.port = static_cast<std::uint16_t>(*port);
      if (!config::checkAddress(target.host, target.port)) {
        reply(toolError("host must be a host name or an IP address, without "
                        "a user name or a path."));
        return;
      }
      if (!transport.empty()) {
        const auto kind = transportFromId(transport);
        if (!kind) {
          reply(toolError("transport must be telnet, tls, wss or ws."));
          return;
        }
        target.transport = *kind;
      }
      if (!transportAvailable(target.transport)) {
        reply(
            toolError("This build of Telnetica cannot make TLS connections."));
        return;
      }
      if (isWebSocket(target.transport)) {
        const auto path = config::normalizePath(target.path);
        if (!path) {
          reply(toolError("path must be a URL path without spaces or '#'."));
          return;
        }
        target.path = *path;
      }
      if (!target.encoding.empty()) {
        const auto *info = encoding::findEncoding(target.encoding);
        if (!info) {
          reply(toolError("Telnetica does not know the encoding " +
                          target.encoding + "."));
          return;
        }
        target.encoding = std::string(info->id);
      }
    } else if (args.contains("port") || !transport.empty() ||
               !target.encoding.empty() || args.contains("path")) {
      reply(toolError("A saved MUD is connected as it is saved: leave out "
                      "port, transport, encoding and path."));
      return;
    }
    const std::uint64_t mark   = transcript_->end();
    const auto          result = host_->connect(target, replace);
    if (!result) {
      reply(toolError(hostErrorText(result.error())));
      return;
    }
    auto       self  = shared_from_this();
    auto       last  = std::make_shared<std::optional<AgentStatus>>();
    const auto check = [self, last] {
      auto s = self->host_->status();
      if (!s)
        return false;
      *last = *s;
      return s->state != SessionState::Connecting;
    };
    const auto end = [self, last, mark, reply] {
      const std::string output = joined(self->transcript_->since(mark));
      const AgentStatus s      = last->value_or(AgentStatus{});
      std::string       sentence;
      bool              error = false;
      switch (s.state) {
      case SessionState::Connected:
        sentence = "Connected to " + s.mud + ".";
        break;
      case SessionState::Connecting:
        sentence = "Still connecting. If the MUD's certificate is new, the "
                   "person at the computer is being asked whether to trust "
                   "it. Check again with status.";
        break;
      case SessionState::Disconnected:
        error = true;
        sentence =
            "Could not connect" +
            (s.failure.empty() ? std::string(".") : " (" + s.failure + ").");
        break;
      }
      reply(withOutput(sentence, output, error, statusObject(s)));
    };
    startPoll(
        executor_, std::chrono::milliseconds(200), now() + options_.connectWait,
        options_.now, check, [self, last, end](bool) {
          if (!*last || (*last)->state != SessionState::Connected) {
            end();
            return;
          }
          // A moment for the MUD's first lines.
          startPoll(
              self->executor_, self->options_.poll,
              self->now() + self->options_.connectSettle, self->options_.now,
              [self] { return !self->transcript_->connected(); },
              [end](bool) { end(); });
        });
  }

  void Server::disconnect(const Reply &reply) {
    const auto result = host_->disconnect();
    if (!result) {
      reply(toolError(hostErrorText(result.error())));
      return;
    }
    reply(toolText("Disconnected."));
  }

  bool Server::takeSend() {
    const auto at = now();
    while (!sends_.empty() && at - sends_.front() >= std::chrono::seconds(1))
      sends_.pop_front();
    if (sends_.size() >= kMaxSendsPerSecond)
      return false;
    sends_.push_back(at);
    return true;
  }

  void Server::send(const json::object &args, Reply reply) {
    const json::value *commandValue = args.if_contains("command");
    if (!commandValue || !commandValue->is_string()) {
      reply(toolError("send needs command: the text to send."));
      return;
    }
    const std::string command(commandValue->as_string());
    if (command.size() > kMaxCommandBytes) {
      reply(toolError("The command is " + std::to_string(command.size()) +
                      " bytes long; at most " +
                      std::to_string(kMaxCommandBytes) + " are sent at once."));
      return;
    }
    if (command.find_first_of("\r\n") != std::string::npos) {
      reply(toolError("Send one command at a time, without line breaks."));
      return;
    }
    if (std::ranges::any_of(command, [](char c) {
          const auto u = static_cast<unsigned char>(c);
          return (u < 0x20 && c != '\t') || u == 0x7f;
        })) {
      reply(toolError("The command has control characters: send plain text."));
      return;
    }
    std::optional<std::regex> pattern;
    if (const json::value *v = args.if_contains("wait_for")) {
      if (!v->is_string()) {
        reply(toolError("wait_for must be text: a regular expression."));
        return;
      }
      if (v->as_string().size() > kMaxPatternBytes) {
        reply(toolError("wait_for is too long: at most " +
                        std::to_string(kMaxPatternBytes) + " bytes."));
        return;
      }
      try {
        pattern.emplace(std::string(v->as_string()),
                        std::regex::ECMAScript | std::regex::optimize);
      } catch (const std::regex_error &) {
        reply(toolError("wait_for is not a valid regular expression "
                        "(ECMAScript syntax)."));
        return;
      }
    }
    std::chrono::milliseconds timeout(pattern ? 5000 : 1000);
    if (const json::value *v = args.if_contains("timeout_ms")) {
      const auto ms = integerArgument(v);
      if (!ms || *ms < 0 || *ms > kMaxWait.count()) {
        reply(toolError("timeout_ms must be a whole number from 0 to " +
                        std::to_string(kMaxWait.count()) + "."));
        return;
      }
      timeout = std::chrono::milliseconds(*ms);
    }
    if (!takeSend()) {
      reply(toolError("Too many commands: at most " +
                      std::to_string(kMaxSendsPerSecond) +
                      " a second. Wait a moment and send again."));
      return;
    }
    const std::uint64_t mark = transcript_->end();
    if (const auto sent = host_->send(command); !sent) {
      reply(toolError(hostErrorText(sent.error())));
      return;
    }
    struct Seen {
      std::uint64_t checked = 0;  // lines before this were looked at
      std::string   partial;
      bool          matched = false;
    };
    auto       seen  = std::make_shared<Seen>(Seen{mark, {}, false});
    auto       self  = shared_from_this();
    const auto check = [self, seen, pattern] {
      if (pattern) {
        const auto s     = self->transcript_->since(seen->checked);
        const auto start = std::chrono::steady_clock::now();
        seen->checked    = s.first;  // lines dropped meanwhile are gone
        for (const auto &line : s.lines) {
          if (found(*pattern, line)) {
            seen->matched = true;
            return true;
          }
          ++seen->checked;
          if (std::chrono::steady_clock::now() - start >= kMatchBudget)
            return !self->transcript_->connected();
        }
        seen->checked = s.end;
        if (!s.partial.empty() && s.partial != seen->partial) {
          seen->partial = s.partial;
          if (found(*pattern, s.partial)) {
            seen->matched = true;
            return true;
          }
        }
      }
      return !self->transcript_->connected();
    };
    startPoll(
        executor_, options_.poll, now() + timeout, options_.now, check,
        [self, seen, mark, pattern, timeout, reply](bool timedOut) {
          const std::string output = joined(self->transcript_->since(mark));
          std::string       sentence;
          if (pattern && seen->matched)
            sentence = "Sent. wait_for matched.";
          else if (!self->transcript_->connected())
            sentence = "Sent. The connection has ended.";
          else if (pattern && timedOut)
            sentence = "Sent. wait_for did not match within " +
                       std::to_string(timeout.count()) + " ms.";
          else
            sentence = "Sent.";
          if (output.empty())
            sentence += " Nothing received.";
          reply(withOutput(sentence, output, false,
                           {{"matched", seen->matched},
                            {"connected", self->transcript_->connected()}}));
        });
  }

  void Server::readOutput(const json::object &args, const Reply &reply) {
    std::size_t count = 50;
    if (const json::value *v = args.if_contains("lines")) {
      const auto n = integerArgument(v);
      if (!n || *n < 1 || *n > static_cast<std::int64_t>(kMaxReadLines)) {
        reply(toolError("lines must be a whole number from 1 to " +
                        std::to_string(kMaxReadLines) + "."));
        return;
      }
      count = static_cast<std::size_t>(*n);
    }
    const std::string output = joined(transcript_->last(count));
    reply(withOutput(output.empty() ? "No output yet." : "The last lines:",
                     output));
  }

}  // namespace telnetica::mcp
