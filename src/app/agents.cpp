// What AI agents may do in the main window (see AgentService): the same as
// the player, through the same paths, so the window shows all of it.

#include "app/main_frame.hpp"
#include "app/output_view.hpp"
#include "app/text.hpp"
#include "app/title_band.hpp"
#include "core/log/debug_log.hpp"
#include "core/model/connect_form.hpp"

namespace telnetica::app {

  AgentService::Actions MainFrame::agentActions() {
    return {
        .status = [this] { return agentStatus(); },
        .muds =
            [this] {
              std::vector<mcp::MudSummary> out;
              for (const auto &mud : ctx_.muds.muds()) {
                mcp::MudSummary summary{.name       = mud.name,
                                        .host       = mud.host,
                                        .port       = mud.port,
                                        .transport  = mud.transport,
                                        .encoding   = mud.encoding,
                                        .characters = {}};
                for (const auto &character : mud.characters)
                  summary.characters.push_back(character.name);
                out.push_back(std::move(summary));
              }
              return out;
            },
        .connect =
            [this](const mcp::ConnectTarget &target, bool replace) {
              return connectForAgent(target, replace);
            },
        .disconnect = [this]() -> std::expected<void, mcp::HostError> {
          if (!session_ || state_ == SessionState::Disconnected)
            return std::unexpected(mcp::HostError::NotConnected);
          disconnect();
          return {};
        },
        .send =
            [this](const std::string &command) {
              return sendForAgent(command);
            },
    };
  }

  mcp::AgentStatus MainFrame::agentStatus() const {
    mcp::AgentStatus s;
    s.localEcho = ctx_.settings.get().localEcho;
    // A connection asked for starts on the engine thread a moment later:
    // until then it is the one connecting.
    const bool            asked = running_.replaced() && last_;
    const ConnectRequest *r     = asked ? &*last_ : running_.current();
    s.state                     = asked ? SessionState::Connecting : state_;
    if (r) {
      s.mud       = r->name;
      s.host      = r->options.host;
      s.port      = r->options.port;
      s.transport = r->options.transport;
      s.encoding =
          !asked && !encoding_.empty() ? encoding_ : r->options.encoding;
    }
    s.passwordMode = s.state == SessionState::Connected && inputHidden_;
    if (s.state == SessionState::Disconnected)
      s.failure = mcp::failureId(lastFailure_);
    return s;
  }

  std::expected<void, mcp::HostError>
  MainFrame::connectForAgent(const mcp::ConnectTarget &target, bool replace) {
    const bool live =
        state_ != SessionState::Disconnected || running_.replaced();
    ConnectRequest request;
    if (!target.mud.empty()) {
      const config::Mud *mud = ctx_.muds.findByName(target.mud);
      if (!mud)
        return std::unexpected(mcp::HostError::UnknownMud);
      request = requestFor(*mud);
      if (!target.character.empty()) {
        const auto *character = config::findCharacter(*mud, target.character);
        if (!character)
          return std::unexpected(mcp::HostError::UnknownCharacter);
        request.character = character->name;
      }
    } else {
      request.options.host      = target.host;
      request.options.port      = target.port;
      request.options.transport = target.transport;
      request.options.path      = target.path;
      request.options.encoding  = target.encoding.empty()
                                      ? ctx_.settings.get().defaultEncoding
                                      : target.encoding;
      request.name              = target.host;
    }
    if (live && !replace)
      return std::unexpected(mcp::HostError::Busy);
    reconnectAsked_.reset();
    output_->appendSystem(tr("An AI agent asked to connect."));
    connect(request);
    return {};
  }

  std::expected<void, mcp::HostError>
  MainFrame::sendForAgent(const std::string &command) {
    if (!session_ || state_ != SessionState::Connected)
      return std::unexpected(mcp::HostError::NotConnected);
    // Whatever is typed now would be a password.
    if (inputHidden_)
      return std::unexpected(mcp::HostError::PasswordMode);
    session_->sendInput(command, InputKind::Command);
    return {};
  }

  void MainFrame::updateAgentMark() {
    const bool active = agents_ && agents_->agentActive();
    if (active == agentShown_)
      return;
    agentShown_ = active;
    log::write("mcp", active ? "an agent is present" : "no agent present");
    band_->setAgent(active);
    updateTitle();
  }

}  // namespace telnetica::app
