#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/config/problem.hpp"
#include "core/net/transport_kind.hpp"

namespace telnetica::config {

  inline constexpr int         kMinFontSize       = 9;
  inline constexpr int         kMaxFontSize       = 32;
  inline constexpr int         kDefaultFontSize   = 13;
  inline constexpr std::size_t kMinScrollback     = 1000;
  inline constexpr std::size_t kMaxScrollback     = 200000;
  inline constexpr std::size_t kDefaultScrollback = 20000;
  // The agents' server (Settings > Agents): a port outside the privileged
  // range.
  inline constexpr int kMinAgentPort     = 1024;
  inline constexpr int kMaxAgentPort     = 65535;
  inline constexpr int kDefaultAgentPort = 5155;

  // Increased contrast for every theme: as macOS says (its "Increase
  // contrast" accessibility setting; off elsewhere), always or never.
  enum class Contrast : std::uint8_t {
    System,
    On,
    Off
  };

  // Whether the themes are drawn with increased contrast.
  constexpr bool contrastIncreased(Contrast contrast, bool systemIncreases) {
    return contrast == Contrast::On || (contrast == Contrast::System && systemIncreases);
  }

  // The connection made last, to prefill the form. `mudId` is empty when it
  // was not a saved MUD.
  struct LastConnection {
    std::string   mudId;
    std::string   host;
    std::uint16_t port = 0;
    std::string   encoding;
    TransportKind transport = TransportKind::Telnet;
    std::string   path      = "/";  // WebSocket only
    std::string   character{};      // a saved MUD's, empty for none
    bool operator==(const LastConnection &) const = default;
  };

  struct Settings {
    std::string                   preset;      // empty: chosen at first launch
    std::string                   fontFamily;  // empty: the platform's monospace
    int                           fontSize        = kDefaultFontSize;
    std::string                   language;    // empty: follow the system; "en", "es"
    bool                          localEcho       = true;
    bool                          announceLines   = true;
    Contrast                      contrast        = Contrast::System;
    std::size_t                   scrollbackLines = kDefaultScrollback;
    std::string                   defaultEncoding = "utf-8";
    bool logSessions = false;  // a log file for every session
    // AI agents may use Telnetica through its MCP server on 127.0.0.1.
    bool agentsEnabled = false;
    int  agentPort     = kDefaultAgentPort;
    // The warning that many MUDs forbid automated play was accepted.
    bool                          agentsNoticeShown = false;
    // Telnetica asks GitHub once a day, at start, whether a newer release
    // is out.
    bool                          checkUpdates = true;
    std::optional<LastConnection> last;
    bool operator==(const Settings &) const = default;
  };

  struct SettingsLoad {
    Settings                   settings;
    std::vector<ConfigProblem> problems;  // for the caller to report
    bool                       broken = false;  // the file could not be used
  };

  // A missing file gives the defaults. A file that cannot be checked, read or
  // parsed gives the defaults, a problem and `broken`. Unknown keys are
  // ignored; values of the wrong type, and words a key does not know, fall
  // back to their defaults and are each reported as a problem; numbers are
  // clamped to their range. The retired preset "high-contrast" loads as
  // Night with increased contrast.
  SettingsLoad loadSettings(const std::filesystem::path &file);

  std::string formatSettings(const Settings &settings);

  // The settings in memory and on disk. Every change is written at once and
  // then announced to the listeners, on the calling thread. A file that
  // failed to load is never written: changes stay in memory until quit.
  class SettingsStore {
  public:
    using Listener = std::function<void(const Settings &)>;

    explicit SettingsStore(std::filesystem::path file);

    // Reads the file; the problems, if any, for the caller to report.
    std::vector<ConfigProblem> load();

    const Settings &get() const {
      return settings_;
    }

    // Applies `change`. False only when writing the file failed (the change
    // is kept in memory either way).
    bool update(const std::function<void(Settings &)> &change);

    int  subscribe(Listener listener);
    void unsubscribe(int token);

  private:
    std::filesystem::path                 file_;
    Settings                              settings_;
    bool                                  broken_ = false;
    int                                   nextToken_ = 1;
    std::vector<std::pair<int, Listener>> listeners_;
  };

}  // namespace telnetica::config
