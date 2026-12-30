#include "core/mcp/token.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <climits>

#include "core/config/files.hpp"
#include "core/config/paths.hpp"
#include "core/log/debug_log.hpp"

#if defined(TELNETICA_TLS)
#include <openssl/rand.h>
#elif defined(_WIN32)
// windows.h first: bcrypt.h needs its types.
#include <windows.h>

#include <bcrypt.h>
#elif defined(__APPLE__)
#include <stdlib.h>
#else
#include <sys/random.h>
#endif

namespace telnetica::mcp {

  bool randomBytes(std::span<unsigned char> out) {
#if defined(TELNETICA_TLS)
    for (std::size_t at = 0; at < out.size();) {
      const auto n =
          static_cast<int>(std::min<std::size_t>(out.size() - at, INT_MAX));
      if (RAND_bytes(out.data() + at, n) != 1)
        return false;
      at += static_cast<std::size_t>(n);
    }
    return true;
#elif defined(_WIN32)
    for (std::size_t at = 0; at < out.size();) {
      const auto n =
          static_cast<ULONG>(std::min<std::size_t>(out.size() - at, ULONG_MAX));
      if (BCryptGenRandom(nullptr, out.data() + at, n,
                          BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        return false;
      at += n;
    }
    return true;
#elif defined(__APPLE__)
    arc4random_buf(out.data(), out.size());
    return true;
#else
    for (std::size_t at = 0; at < out.size();) {
      const ssize_t n = getrandom(out.data() + at, out.size() - at, 0);
      if (n < 0) {
        if (errno == EINTR)
          continue;
        return false;
      }
      at += static_cast<std::size_t>(n);
    }
    return true;
#endif
  }

  std::string randomHex(std::size_t bytes) {
    std::string              raw(bytes, '\0');
    std::span<unsigned char> view(reinterpret_cast<unsigned char *>(raw.data()),
                                  raw.size());
    if (!randomBytes(view))
      return {};
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string           out;
    out.reserve(bytes * 2);
    for (const unsigned char c : view) {
      out.push_back(kDigits[c >> 4]);
      out.push_back(kDigits[c & 0xf]);
    }
    return out;
  }

  bool secretsEqual(std::string_view a, std::string_view b) {
    if (a.size() != b.size())
      return false;
    // Every byte is looked at; volatile keeps the compiler from stopping
    // at the first difference.
    volatile unsigned char diff = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
      diff = diff | static_cast<unsigned char>(a[i] ^ b[i]);
    return diff == 0;
  }

  namespace {

    bool wellFormed(std::string_view token) {
      return token.size() == kTokenBytes * 2 &&
             token.find_first_not_of("0123456789abcdef") ==
                 std::string_view::npos;
    }

    std::expected<void, TokenError> keep(secrets::SecretStore        &store,
                                         const std::filesystem::path &file,
                                         const std::string           &token) {
      if (store.available()) {
        if (!store.set(kTokenStoreId, kTokenStoreName, token)) {
          log::write("mcp", "could not keep the token in the password store");
          return std::unexpected(TokenError::Store);
        }
        return {};
      }
      std::string error;
      if (!config::writeFileAtomic(file, token + "\n", &error,
                                   config::FileAccess::Private)) {
        log::write("mcp", "could not write " + config::pathToUtf8(file) + ": " +
                              error);
        return std::unexpected(TokenError::Store);
      }
      return {};
    }

  }  // namespace

  std::expected<std::string, TokenError>
  loadOrCreateToken(secrets::SecretStore        &store,
                    const std::filesystem::path &file) {
    if (store.available()) {
      const auto kept = store.get(kTokenStoreId, kTokenStoreName);
      if (!kept) {
        log::write("mcp", "could not read the token from the password store");
        return std::unexpected(TokenError::Store);
      }
      if (*kept && wellFormed(**kept))
        return **kept;
    } else if (auto text = config::readFile(file)) {
      while (!text->empty() && (text->back() == '\n' || text->back() == '\r'))
        text->pop_back();
      if (wellFormed(*text))
        return *text;
    }
    return regenerateToken(store, file);
  }

  std::expected<std::string, TokenError>
  regenerateToken(secrets::SecretStore        &store,
                  const std::filesystem::path &file) {
    std::string token = randomHex(kTokenBytes);
    if (token.empty())
      return std::unexpected(TokenError::Random);
    if (auto kept = keep(store, file, token); !kept)
      return std::unexpected(kept.error());
    log::write("mcp", "new token");
    return token;
  }

}  // namespace telnetica::mcp
