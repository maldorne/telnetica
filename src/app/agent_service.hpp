#pragma once

#include <atomic>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <boost/system/error_code.hpp>

#include "core/config/settings.hpp"
#include "core/mcp/agent_host.hpp"
#include "core/mcp/http_server.hpp"
#include "core/mcp/transcript.hpp"
#include "core/secrets/secret_store.hpp"

namespace telnetica::app {

  // The app's side of the agents' server (Settings > Agents): starts and
  // stops it as the settings say, keeps its token, and answers its calls on
  // the UI thread through `Actions`. Lives in the main window; used on the
  // UI thread.
  class AgentService {
  public:
    // What the window does for an agent; each runs on the UI thread.
    struct Actions {
      std::function<mcp::AgentStatus()>             status;
      std::function<std::vector<mcp::MudSummary>()> muds;
      std::function<std::expected<void, mcp::HostError>(
          const mcp::ConnectTarget &, bool replace)>
                                                           connect;
      std::function<std::expected<void, mcp::HostError>()> disconnect;
      std::function<std::expected<void, mcp::HostError>(const std::string &)>
          send;
    };

    // Why the server is not running while turned on.
    enum class Problem : std::uint8_t {
      None,
      PortInUse,
      Network,  // see networkError()
      Token,    // the token could not be read or saved
    };

    AgentService(config::SettingsStore &settings, secrets::SecretStore &secrets,
                 std::filesystem::path tokenFile, Actions actions);
    ~AgentService();
    AgentService(const AgentService &)            = delete;
    AgentService &operator=(const AgentService &) = delete;

    // What agents read: the window's output, fed by the window.
    mcp::Transcript &transcript() {
      return *transcript_;
    }

    // The token, made the first time; empty when it cannot be read or
    // saved. Reading it may make the system ask the user for the
    // keychain.
    std::string token();
    // A new token; agents set up with the old one are refused. False when
    // it could not be made or saved.
    bool regenerateToken();

    bool running() const {
      return server_.running();
    }
    // An agent made a request in the last minute.
    bool agentActive() const {
      return server_.agentActive();
    }
    Problem problem() const {
      return problem_;
    }
    int networkError() const {
      return networkError_;
    }
    // The port it listens on (or tried to).
    int port() const {
      return port_;
    }

    // Calls `changed` (on the UI thread) when running(), problem() or the
    // token change.
    int  subscribe(std::function<void()> changed);
    void unsubscribe(int token);
    // Expires with the service: a window that may outlive it (the Settings
    // window, destroyed after the main one at quit) checks it before
    // unsubscribing.
    std::weak_ptr<const int> lifetime() const {
      return alive_;
    }

    // Stops the server for good; calls waiting for the window give up.
    void shutdown();

  private:
    class Host;

    void apply(const config::Settings &settings);
    void stopServer();
    void notify();

    config::SettingsStore                             &settings_;
    secrets::SecretStore                              &secrets_;
    std::filesystem::path                              tokenFile_;
    std::shared_ptr<mcp::Transcript>                   transcript_;
    std::shared_ptr<Host>                              host_;
    mcp::HttpServer                                    server_;
    std::optional<std::string>                         token_;
    Problem                                            problem_ = Problem::None;
    int                                                networkError_  = 0;
    int                                                port_          = 0;
    int                                                settingsToken_ = 0;
    int                                                nextToken_     = 1;
    std::vector<std::pair<int, std::function<void()>>> listeners_;
    bool                                               closed_ = false;
    std::shared_ptr<const int> alive_ = std::make_shared<const int>(0);
  };

}  // namespace telnetica::app
