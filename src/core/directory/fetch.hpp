#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace telnetica::directory {

  enum class FetchError : std::uint8_t {
    None,
    Network,      // no answer: name not found, refused, connection lost
    Certificate,  // the server's certificate did not verify
    Timeout,      // no complete answer in time
    TooLarge,     // the body passed the limit
    TooManyRedirects,
    BadRedirect,  // to something that is not https://
    BadStatus,    // an HTTP status other than 200 and 404
    Cancelled,
  };

  struct FetchResult {
    enum class Kind : std::uint8_t {
      Ok,        // `body` is the document
      NotFound,  // 404: nothing published there
      Failed,
    };
    Kind        kind  = Kind::Failed;
    std::string body  = {};
    FetchError  error = FetchError::None;
    std::string detail{};  // for the debug log
  };

  // Gets one document over HTTPS. Blocking: called on a thread of its own.
  // `cancel` set from another thread makes it give up soon after.
  class Fetcher {
  public:
    virtual ~Fetcher()                                         = default;
    virtual FetchResult fetch(const std::string       &url,
                              const std::atomic<bool> &cancel) = 0;
  };

  struct HttpsLimits {
    std::chrono::milliseconds timeout{10'000};  // for the whole fetch
    std::size_t               maxBody      = 2 * 1024 * 1024;
    int                       maxRedirects = 3;
  };

  // The real one: Boost.Beast over OpenSSL, the certificate verified in
  // full against the system's trusted authorities and the host name (no
  // trust on first use), redirects followed to https:// only. Null in a
  // build without TLS: the directory cannot be fetched.
  std::unique_ptr<Fetcher> makeHttpsFetcher(HttpsLimits limits = {});

#ifdef TELNETICA_TLS
  // The same with the authorities in `trusted` (a PEM certificate) instead
  // of the system's: for tests against a local server.
  std::unique_ptr<Fetcher> makeHttpsFetcher(HttpsLimits        limits,
                                            const std::string &trustedPem);
#endif

}  // namespace telnetica::directory
