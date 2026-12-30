#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace telnetica {

  // How a connection reaches the MUD: plain telnet over TCP, or telnet
  // inside TLS.
  enum class TransportKind : std::uint8_t {
    Telnet,
    Tls
  };

  // The word saved MUDs and settings use: "telnet", "tls".
  std::string_view transportId(TransportKind kind);

  // The kind for a saved word, ignoring ASCII case; nothing when unknown.
  std::optional<TransportKind> transportFromId(std::string_view id);

  // Whether this build can make TLS connections (the `tls` build option).
  bool tlsAvailable();

}  // namespace telnetica
