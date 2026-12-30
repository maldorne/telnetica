#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>

#include "core/config/mud.hpp"
#include "core/session/session.hpp"

namespace telnetica {

  // The port used when the field is left empty, for telnet and for TLS.
  inline constexpr std::uint16_t kDefaultPort    = 4000;
  inline constexpr std::uint16_t kDefaultTlsPort = 4443;

  std::uint16_t defaultPort(TransportKind transport);

  // The port field after the connection type changes from `from` to `to`:
  // a port that is the usual one for `from` becomes the usual one for `to`
  // (23 and 992, the registered telnet and telnets ports, or 4000 and 4443,
  // the form's defaults); anything else the user typed is kept.
  std::string portAfterSwitch(std::string_view port, TransportKind from,
                              TransportKind to);

  // The connection form as typed. `encoding` is an encoding id or alias.
  struct FormFields {
    std::string name;
    std::string host;
    std::string port;
    std::string encoding;
    TransportKind transport                            = TransportKind::Telnet;
    bool operator==(const FormFields &) const = default;
  };

  enum class FormError : std::uint8_t {
    MissingHost,
    BadHost,
    BadPort,
    MissingName
  };

  // Host and port trimmed; an empty port is the transport's default; an unknown
  // encoding is UTF-8. The name is not needed to connect. Host and port
  // follow the same rules as a saved MUD (config::checkAddress).
  std::expected<ConnectOptions, FormError> connectOptionsFrom(const FormFields &fields);

  // A MUD to save, with an empty id: needs a name as well.
  std::expected<config::Mud, FormError> mudFrom(const FormFields &fields);

  FormFields fieldsFrom(const config::Mud &mud);

  // True when saving the fields over `mud` would change it (an invalid field
  // counts as a change).
  bool differs(const FormFields &fields, const config::Mud &mud);

}  // namespace telnetica
