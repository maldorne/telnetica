#pragma once

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>

#include "core/config/mud.hpp"
#include "core/config/settings.hpp"
#include "core/session/session.hpp"

namespace telnetica {

  // The port used when the field is left empty: for telnet and TLS, the
  // form's own; for WebSocket, the web's (wss 443, ws 80).
  inline constexpr std::uint16_t kDefaultPort    = 4000;
  inline constexpr std::uint16_t kDefaultTlsPort = 4443;
  inline constexpr std::uint16_t kDefaultWssPort = 443;
  inline constexpr std::uint16_t kDefaultWsPort  = 80;

  std::uint16_t defaultPort(TransportKind transport);

  // The port field after the connection type changes from `from` to `to`:
  // a port that is the usual one for `from` becomes the usual one for `to`
  // (between telnet and TLS: 23 and 992, the registered telnet and telnets
  // ports, or 4000 and 4443, the form's defaults; to or from WebSocket, the
  // default ports); anything else the user typed is kept.
  std::string portAfterSwitch(std::string_view port, TransportKind from,
                              TransportKind to);

  // The connection form as typed. `encoding` is an encoding id or alias.
  struct FormFields {
    std::string name;
    std::string host;
    std::string port;
    std::string encoding;
    TransportKind transport                            = TransportKind::Telnet;
    std::string   path{};  // WebSocket only; "/" when empty
    std::string   preset{};  // a saved MUD's theme; empty for the global one
    bool operator==(const FormFields &) const = default;
  };

  // A WebSocket URL typed or pasted in the host field
  // ("wss://host:port/path", scheme in any case, an IPv6 address in
  // brackets) spread over the fields: connection type, host, port (empty
  // when the URL has none) and path. Nothing when the host field holds no
  // such URL, or the URL has no host.
  std::optional<FormFields> spreadUrl(const FormFields &fields);

  enum class FormError : std::uint8_t {
    MissingHost,
    BadHost,
    BadPort,
    BadPath,
    MissingName
  };

  // Host and port trimmed; an empty port is the transport's default; an unknown
  // encoding is UTF-8. The name is not needed to connect. Host and port
  // follow the same rules as a saved MUD (config::checkAddress).
  std::expected<ConnectOptions, FormError> connectOptionsFrom(const FormFields &fields);

  // A MUD to save, with an empty id: needs a name as well.
  std::expected<config::Mud, FormError> mudFrom(const FormFields &fields);

  FormFields fieldsFrom(const config::Mud &mud);

  // The character the form offers for `mud`: the one last connected with
  // when the last connection was to this MUD (none if it was none, or is
  // gone); for another MUD, its only character when it has just one.
  std::string characterFor(const config::Mud                           &mud,
                           const std::optional<config::LastConnection> &last);

  // True when saving the fields over `mud` would change it (an invalid field
  // counts as a change).
  bool differs(const FormFields &fields, const config::Mud &mud);

}  // namespace telnetica
