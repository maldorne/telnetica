#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace telnetica {

  // How a connection reaches the MUD: plain telnet over TCP, telnet inside
  // TLS, or the telnet stream carried by WebSocket messages over TLS (wss)
  // or plain TCP (ws), as MUD web clients connect.
  enum class TransportKind : std::uint8_t {
    Telnet,
    Tls,
    Wss,
    Ws
  };

  // The word saved MUDs and settings use: "telnet", "tls", "wss", "ws".
  std::string_view transportId(TransportKind kind);

  // The kind for a saved word, ignoring ASCII case; nothing when unknown.
  std::optional<TransportKind> transportFromId(std::string_view id);

  // Whether this build can make TLS connections (the `tls` build option).
  bool tlsAvailable();

  // WebSocket, encrypted or not: the address has a path.
  constexpr bool isWebSocket(TransportKind kind) {
    return kind == TransportKind::Wss || kind == TransportKind::Ws;
  }

  // Over TLS: needs the `tls` build option, and certificates are checked.
  constexpr bool usesTls(TransportKind kind) {
    return kind == TransportKind::Tls || kind == TransportKind::Wss;
  }

  // Whether this build can connect over `kind`.
  inline bool transportAvailable(TransportKind kind) {
    return !usesTls(kind) || tlsAvailable();
  }

}  // namespace telnetica
