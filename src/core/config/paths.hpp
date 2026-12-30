#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace telnetica::config {

  enum class Platform : std::uint8_t {
    MacOS,
    Windows,
    Linux
  };

  // Where Telnetica keeps its files. Configuration: settings, saved MUDs, user
  // themes and trusted certificates.
  // Data: command history, session logs, the debug log, the MUD
  // directory's copy and the update check's state. The same directory
  // except on Linux.
  struct Paths {
    std::filesystem::path config;
    std::filesystem::path data;

    std::filesystem::path settingsFile() const {
      return config / "settings.toml";
    }
    std::filesystem::path mudsDir() const {
      return config / "muds";
    }
    // The user's own themes, one TOML file each.
    std::filesystem::path themesDir() const {
      return config / "themes";
    }
    // Certificates trusted on first use (TLS).
    std::filesystem::path knownHostsFile() const {
      return config / "known_hosts.toml";
    }
    // The agents' token on a system without a password store (owner only).
    std::filesystem::path agentTokenFile() const {
      return config / "agent-token";
    }
    std::filesystem::path historyDir() const {
      return data / "history";
    }
    std::filesystem::path sessionLogsDir() const {
      return data / "logs";
    }
    std::filesystem::path logFile() const {
      return data / "telnetica.log";
    }
    // The last copy of the MUD directory fetched, with the time.
    std::filesystem::path directoryCacheFile() const {
      return data / "muds-directory.json";
    }
    // When updates were last checked for, and the release skipped.
    std::filesystem::path updateStateFile() const {
      return data / "update-check.toml";
    }
  };

  // Reads one environment variable; nothing when it is not set.
  using EnvLookup =
      std::function<std::optional<std::string>(std::string_view name)>;

  // Nothing when the variables that locate the home directory are missing.
  std::optional<Paths> pathsFor(Platform platform, const EnvLookup &env);

  // The paths on this machine, from the real environment.
  std::optional<Paths> defaultPaths();

  // A path as UTF-8 text, for anything shown, logged or stored, and back.
  // path::string() goes through the ANSI code page on Windows and loses
  // names outside it.
  std::string           pathToUtf8(const std::filesystem::path &p);
  std::filesystem::path pathFromUtf8(std::string_view text);

}  // namespace telnetica::config
