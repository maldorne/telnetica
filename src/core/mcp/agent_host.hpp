#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <vector>

#include "core/net/transport_kind.hpp"
#include "core/session/session.hpp"

// What the agents' server needs from the app: the one session the window
// shows, driven as the player drives it.
namespace telnetica::mcp {

  struct AgentStatus {
    SessionState  state = SessionState::Disconnected;
    std::string   mud;  // the saved MUD's name, or the host; empty before any
    std::string   host;
    std::uint16_t port      = 0;
    TransportKind transport = TransportKind::Telnet;
    std::string   encoding;  // the registry's id, after any CHARSET switch
    // What is typed now would be hidden: the server turned its echo off, or
    // asked for a password.
    bool passwordMode = false;
    bool localEcho    = true;  // sent commands are shown in the output
    // Why the last connection ended or never started (failureId), empty
    // while connected or when the player disconnected.
    std::string failure;
    bool        operator==(const AgentStatus &) const = default;
  };

  struct MudSummary {
    std::string              name;
    std::string              host;
    std::uint16_t            port      = 0;
    TransportKind            transport = TransportKind::Telnet;
    std::string              encoding;
    std::vector<std::string> characters;  // names only
    bool                     operator==(const MudSummary &) const = default;
  };

  // A connection asked for: a saved MUD by name (and one of its
  // characters, which logs in as the window does), or an address.
  struct ConnectTarget {
    std::string   mud;
    std::string   character;
    std::string   host;
    std::uint16_t port      = 23;
    TransportKind transport = TransportKind::Telnet;
    std::string   encoding;    // empty: the default one in Settings
    std::string   path = "/";  // WebSocket only
  };

  enum class HostError : std::uint8_t {
    Unavailable,  // the app did not answer in time, or is closing
    NotConnected,
    PasswordMode,  // the MUD is asking for a password
    UnknownMud,
    UnknownCharacter,
    Busy,  // a session is live and `replace` was not asked
  };

  // Implemented by the app, which runs each call on its UI thread; called
  // from the server's thread, one at a time, each returning promptly.
  class AgentHost {
  public:
    virtual ~AgentHost() = default;

    virtual std::expected<AgentStatus, HostError>             status() = 0;
    virtual std::expected<std::vector<MudSummary>, HostError> muds()   = 0;
    // Starts connecting and returns; status() follows the attempt. A live
    // session (connecting or connected) is refused with Busy unless
    // `replace`.
    virtual std::expected<void, HostError> connect(const ConnectTarget &target,
                                                   bool replace) = 0;
    virtual std::expected<void, HostError> disconnect()          = 0;
    // Sends one command as if typed (echoed as the player's are). Refused
    // when not connected or in password mode.
    virtual std::expected<void, HostError> send(const std::string &command) = 0;
  };

  // A word for a failure, for agents: "refused", "timed_out", ...; empty
  // for Failure::None.
  std::string failureId(Failure failure);

}  // namespace telnetica::mcp
