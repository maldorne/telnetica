#pragma once

#include <cstdint>
#include <expected>
#include <string>

#include "core/config/mud.hpp"
#include "core/session/session.hpp"

namespace telnetica {

  // The port used when the field is left empty.
  inline constexpr std::uint16_t kDefaultPort = 4000;

  // The connection form as typed. `encoding` is an encoding id or alias.
  struct FormFields {
    std::string name;
    std::string host;
    std::string port;
    std::string encoding;
    bool operator==(const FormFields &) const = default;
  };

  enum class FormError : std::uint8_t {
    MissingHost,
    BadHost,
    BadPort,
    MissingName
  };

  // Host and port trimmed; an empty port is kDefaultPort; an unknown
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
