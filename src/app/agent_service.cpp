#include "app/agent_service.hpp"

#include <algorithm>
#include <chrono>
#include <future>

#include <wx/app.h>

#include <boost/asio/error.hpp>

#include "core/log/debug_log.hpp"
#include "core/mcp/token.hpp"

namespace telnetica::app {

  namespace {
    // How long a call waits for the window: it is busy only while a modal
    // dialog or a long layout holds it.
    constexpr auto kUiWait = std::chrono::seconds(5);
  }  // namespace

  // The window, as the server sees it: each call runs on the UI thread
  // while the server's thread waits for it.
  class AgentService::Host final : public mcp::AgentHost {
  public:
    explicit Host(Actions actions) : actions_(std::move(actions)) {}

    // From here on every call fails at once.
    void close() {
      closed_ = true;
    }

    // While set, calls fail at once, and those already waiting give up:
    // the UI thread is about to wait for the server's thread to stop.
    void interrupt(bool on) {
      interrupted_ = on;
    }

    std::expected<mcp::AgentStatus, mcp::HostError> status() override {
      return run<mcp::AgentStatus>(
          [this]() -> std::expected<mcp::AgentStatus, mcp::HostError> {
            return actions_.status();
          });
    }

    std::expected<std::vector<mcp::MudSummary>, mcp::HostError>
    muds() override {
      return run<std::vector<mcp::MudSummary>>(
          [this]()
              -> std::expected<std::vector<mcp::MudSummary>, mcp::HostError> {
            return actions_.muds();
          });
    }

    std::expected<void, mcp::HostError>
    connect(const mcp::ConnectTarget &target, bool replace) override {
      return run<void>([this, target, replace] {
        return actions_.connect(target, replace);
      });
    }

    std::expected<void, mcp::HostError> disconnect() override {
      return run<void>([this] { return actions_.disconnect(); });
    }

    std::expected<void, mcp::HostError>
    send(const std::string &command) override {
      return run<void>([this, command] { return actions_.send(command); });
    }

  private:
    template <typename T>
    std::expected<T, mcp::HostError>
    run(std::function<std::expected<T, mcp::HostError>()> f) {
      using Result = std::expected<T, mcp::HostError>;
      if (closed_ || interrupted_)
        return std::unexpected(mcp::HostError::Unavailable);
      // A call runs on the UI thread only if the server is still waiting
      // for it: one given up on (timed out, interrupted) never runs later.
      enum : int {
        Waiting,
        Running,
        Abandoned
      };
      auto state   = std::make_shared<std::atomic<int>>(Waiting);
      auto promise = std::make_shared<std::promise<Result>>();
      auto future  = promise->get_future();
      wxTheApp->CallAfter([this, alive = std::weak_ptr<int>(alive_), state,
                           promise, f  = std::move(f)] {
        int waiting = Waiting;
        if (!state->compare_exchange_strong(waiting, Running))
          return;
        if (alive.expired() || closed_ || interrupted_) {
          promise->set_value(std::unexpected(mcp::HostError::Unavailable));
          return;
        }
        promise->set_value(f());
      });
      const auto deadline = std::chrono::steady_clock::now() + kUiWait;
      while (future.wait_for(std::chrono::milliseconds(20)) !=
             std::future_status::ready) {
        const bool giveUp  = closed_ || interrupted_ ||
                             std::chrono::steady_clock::now() >= deadline;
        int        waiting = Waiting;
        // Once it runs it finishes promptly on the UI thread.
        if (giveUp && state->compare_exchange_strong(waiting, Abandoned))
          return std::unexpected(mcp::HostError::Unavailable);
      }
      return future.get();
    }

    Actions              actions_;
    std::atomic<bool>    closed_{false};
    std::atomic<bool>    interrupted_{false};
    std::shared_ptr<int> alive_ = std::make_shared<int>(0);
  };

  AgentService::AgentService(config::SettingsStore &settings,
                             secrets::SecretStore  &secrets,
                             std::filesystem::path tokenFile, Actions actions)
      : settings_(settings), secrets_(secrets),
        tokenFile_(std::move(tokenFile)),
        transcript_(std::make_shared<mcp::Transcript>()),
        host_(std::make_shared<Host>(std::move(actions))),
        server_(host_, transcript_,
                {.token = {}, .version = TELNETICA_VERSION}) {
    apply(settings_.get());
    settingsToken_ =
        settings_.subscribe([this](const config::Settings &s) { apply(s); });
  }

  AgentService::~AgentService() {
    shutdown();
  }

  void AgentService::shutdown() {
    if (closed_)
      return;
    closed_ = true;
    settings_.unsubscribe(settingsToken_);
    host_->close();  // the server's thread stops waiting for this one
    server_.stop();
    listeners_.clear();
  }

  std::string AgentService::token() {
    if (!token_) {
      auto loaded = mcp::loadOrCreateToken(secrets_, tokenFile_);
      if (!loaded)
        return {};
      token_ = std::move(*loaded);
      server_.setToken(*token_);
    }
    return *token_;
  }

  bool AgentService::regenerateToken() {
    auto made = mcp::regenerateToken(secrets_, tokenFile_);
    if (!made)
      return false;
    token_ = std::move(*made);
    server_.setToken(*token_);
    if (problem_ == Problem::Token)
      apply(settings_.get());
    notify();
    return true;
  }

  void AgentService::apply(const config::Settings &s) {
    if (closed_)
      return;
    const Problem before  = problem_;
    const bool    was     = server_.running();
    const int     wasPort = port_;
    if (!s.agentsEnabled) {
      stopServer();
      problem_ = Problem::None;
    } else if (!server_.running() || port_ != s.agentPort ||
               problem_ != Problem::None) {
      port_ = s.agentPort;
      stopServer();
      problem_ = Problem::None;
      if (token().empty()) {
        problem_ = Problem::Token;
      } else if (const auto started =
                     server_.start(static_cast<std::uint16_t>(s.agentPort));
                 !started) {
        problem_      = started.error() == boost::asio::error::address_in_use
                            ? Problem::PortInUse
                            : Problem::Network;
        networkError_ = started.error().value();
      }
    }
    port_ = s.agentPort;
    if (before != problem_ || was != server_.running() || wasPort != port_)
      notify();
  }

  // Joins the server's thread, which may be waiting for this one: it is
  // told to give up first.
  void AgentService::stopServer() {
    host_->interrupt(true);
    server_.stop();
    host_->interrupt(false);
  }

  int AgentService::subscribe(std::function<void()> changed) {
    const int token = nextToken_++;
    listeners_.emplace_back(token, std::move(changed));
    return token;
  }

  void AgentService::unsubscribe(int token) {
    std::erase_if(listeners_,
                  [token](const auto &entry) { return entry.first == token; });
  }

  void AgentService::notify() {
    // A listener may unsubscribe while being called.
    const auto copy = listeners_;
    for (const auto &[token, changed] : copy)
      if (std::ranges::any_of(listeners_, [token](const auto &entry) {
            return entry.first == token;
          }))
        changed();
  }

}  // namespace telnetica::app
