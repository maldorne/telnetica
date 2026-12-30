#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "core/mcp/agent_host.hpp"
#include "core/mcp/transcript.hpp"

namespace test_support {

  // The app as the MCP server sees it, scripted by the test.
  class FakeHost final : public telnetica::mcp::AgentHost {
  public:
    using HostError = telnetica::mcp::HostError;
    template <typename T>
    using Result = std::expected<T, HostError>;

    explicit FakeHost(std::shared_ptr<telnetica::mcp::Transcript> transcript)
        : transcript(std::move(transcript)) {}

    Result<telnetica::mcp::AgentStatus> status() override {
      ++statusCalls;
      if (onStatus)
        onStatus(current);
      return current;
    }

    Result<std::vector<telnetica::mcp::MudSummary>> muds() override {
      return saved;
    }

    Result<void> connect(const telnetica::mcp::ConnectTarget &target,
                         bool replace) override {
      connects.push_back(target);
      replaced.push_back(replace);
      if (current.state != telnetica::SessionState::Disconnected && !replace)
        return std::unexpected(HostError::Busy);
      if (!target.mud.empty() && target.mud != "Test MUD")
        return std::unexpected(HostError::UnknownMud);
      current.state = telnetica::SessionState::Connecting;
      current.mud   = target.mud.empty() ? target.host : target.mud;
      return {};
    }

    Result<void> disconnect() override {
      if (current.state == telnetica::SessionState::Disconnected)
        return std::unexpected(HostError::NotConnected);
      current.state = telnetica::SessionState::Disconnected;
      transcript->setConnected(false);
      return {};
    }

    Result<void> send(const std::string &command) override {
      if (current.state != telnetica::SessionState::Connected)
        return std::unexpected(HostError::NotConnected);
      if (current.passwordMode)
        return std::unexpected(HostError::PasswordMode);
      sent.push_back(command);
      if (onSend)
        onSend(command);
      return {};
    }

    // Connected, as after a successful connect.
    void connectNow() {
      current.state = telnetica::SessionState::Connected;
      current.mud   = "Test MUD";
      transcript->setConnected(true);
    }

    std::shared_ptr<telnetica::mcp::Transcript>        transcript;
    telnetica::mcp::AgentStatus                        current;
    std::vector<telnetica::mcp::MudSummary>            saved;
    std::vector<telnetica::mcp::ConnectTarget>         connects;
    std::vector<bool>                                  replaced;
    std::vector<std::string>                           sent;
    int                                                statusCalls = 0;
    std::function<void(telnetica::mcp::AgentStatus &)> onStatus;
    std::function<void(const std::string &)>           onSend;
  };

}  // namespace test_support
