#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/config/problem.hpp"

namespace telnetica::config {

  // A server whose certificate the user trusted the first time (trust on
  // first use): its key's fingerprint is pinned for host and port.
  struct KnownHost {
    std::string   host;  // lower case
    std::uint16_t port = 0;
    std::string   fingerprint;  // net::CertificateInfo::fingerprint
    std::string   firstSeen;    // YYYY-MM-DD
    bool          operator==(const KnownHost &) const = default;
  };

  // known_hosts.toml in the configuration folder:
  //
  //   [[server]]
  //   host = "mud.example.org"
  //   port = 4443
  //   fingerprint = "AB:CD:…"
  //   first_seen = 2026-12-30
  //
  // Thread-safe: the session reads and adds pins on the engine thread, the
  // Settings window lists and removes them on the UI thread. Every change is
  // written at once (atomically) and then announced to the listeners, on the
  // thread that made it. A file that failed to load is never written.
  class KnownHosts {
  public:
    using Listener = std::function<void()>;

    explicit KnownHosts(std::filesystem::path file);

    // Reads the file; entries that cannot be used are left out and
    // reported, and so is a file that cannot be read or parsed.
    std::vector<ConfigProblem> load();

    // Host names match ignoring ASCII case.
    std::optional<KnownHost> find(std::string_view host,
                                  std::uint16_t    port) const;
    // Sorted by host, then port.
    std::vector<KnownHost> all() const;

    // Pins a fingerprint, replacing any for the same host and port; an
    // empty `firstSeen` is today. False when the file could not be written
    // (the pin is kept in memory all the same, until quit).
    bool add(KnownHost host);
    // False when there was nothing to remove or the file could not be
    // written.
    bool remove(std::string_view host, std::uint16_t port);

    int  subscribe(Listener listener);
    void unsubscribe(int token);

  private:
    bool write() const;  // with mutex_ held
    void notify();       // without it

    std::filesystem::path                 file_;
    mutable std::mutex                    mutex_;
    std::vector<KnownHost>                hosts_;
    bool                                  broken_    = false;
    int                                   nextToken_ = 1;
    std::vector<std::pair<int, Listener>> listeners_;
  };

  // Today's date, YYYY-MM-DD, in local time.
  std::string today();

}  // namespace telnetica::config
