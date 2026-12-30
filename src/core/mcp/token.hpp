#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>

#include "core/secrets/secret_store.hpp"

// The secret an AI agent shows to use Telnetica (see server.hpp).
namespace telnetica::mcp {

  // Fills `out` from the system's cryptographic random source: OpenSSL's
  // RAND_bytes in a TLS build, else arc4random_buf (macOS), BCryptGenRandom
  // (Windows) or getrandom (Linux). False when the source failed.
  bool randomBytes(std::span<unsigned char> out);

  // `bytes` random bytes as lowercase hex; empty when the source failed.
  std::string randomHex(std::size_t bytes);

  // Whether two secrets are equal, in a time that depends only on their
  // lengths, never on where they first differ.
  bool secretsEqual(std::string_view a, std::string_view b);

  // A token: 32 random bytes, 64 hex digits.
  inline constexpr std::size_t kTokenBytes = 32;

  // Where the token is kept: in the password store under this account
  // (an id no saved MUD can have: theirs are lowercase letters, digits and
  // dashes), or, on a system without a store, in `file`, readable by the
  // owner only.
  inline constexpr std::string_view kTokenStoreId   = "_agents";
  inline constexpr std::string_view kTokenStoreName = "token";

  enum class TokenError : std::uint8_t {
    Random,  // the random source failed
    Store,   // the password store or the file could not be read or written
  };

  // The token kept, or a new one, kept for next time.
  std::expected<std::string, TokenError>
  loadOrCreateToken(secrets::SecretStore        &store,
                    const std::filesystem::path &file);

  // A new token, replacing the one kept.
  std::expected<std::string, TokenError>
  regenerateToken(secrets::SecretStore        &store,
                  const std::filesystem::path &file);

}  // namespace telnetica::mcp
