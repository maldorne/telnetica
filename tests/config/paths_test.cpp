#include <doctest/doctest.h>

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>

#include "core/config/paths.hpp"

namespace fs = std::filesystem;
using telnetica::config::Platform;
using telnetica::config::pathsFor;

namespace {

  telnetica::config::EnvLookup
  env(std::map<std::string, std::string, std::less<>> values) {
    return [values = std::move(values)](
               std::string_view key) -> std::optional<std::string> {
      if (const auto it = values.find(key); it != values.end())
        return it->second;
      return std::nullopt;
    };
  }

}  // namespace

TEST_CASE("macOS keeps configuration and data in Application Support") {
  const auto p = pathsFor(Platform::MacOS, env({{"HOME", "/Users/ana"}}));
  REQUIRE(p);
  const fs::path dir =
      fs::path("/Users/ana") / "Library" / "Application Support" / "Telnetica";
  CHECK(p->config == dir);
  CHECK(p->data == dir);
  CHECK(p->settingsFile() == dir / "settings.toml");
  CHECK(p->mudsDir() == dir / "muds");
  CHECK(p->knownHostsFile() == dir / "known_hosts.toml");
  CHECK(p->historyDir() == dir / "history");
  CHECK(p->logFile() == dir / "telnetica.log");
  CHECK(p->sessionLogsDir() == dir / "logs");
}

TEST_CASE("Windows keeps everything under APPDATA") {
  const auto p = pathsFor(Platform::Windows,
                          env({{"APPDATA", "C:\\Users\\ana\\AppData\\Roaming"}}));
  REQUIRE(p);
  const fs::path dir = fs::path("C:\\Users\\ana\\AppData\\Roaming") / "Telnetica";
  CHECK(p->config == dir);
  CHECK(p->data == dir);
}

TEST_CASE("Linux follows the XDG variables") {
  const auto p = pathsFor(Platform::Linux, env({{"HOME", "/home/ana"},
                                                {"XDG_CONFIG_HOME", "/xdg/config"},
                                                {"XDG_DATA_HOME", "/xdg/data"}}));
  REQUIRE(p);
  CHECK(p->config == fs::path("/xdg/config") / "telnetica");
  CHECK(p->data == fs::path("/xdg/data") / "telnetica");
}

TEST_CASE("Linux falls back to ~/.config and ~/.local/share") {
  const auto p = pathsFor(Platform::Linux, env({{"HOME", "/home/ana"}}));
  REQUIRE(p);
  CHECK(p->config == fs::path("/home/ana") / ".config" / "telnetica");
  CHECK(p->data == fs::path("/home/ana") / ".local" / "share" / "telnetica");
}

TEST_CASE("relative XDG paths are ignored") {
  const auto p = pathsFor(Platform::Linux, env({{"HOME", "/home/ana"},
                                                {"XDG_CONFIG_HOME", "relative"}}));
  REQUIRE(p);
  CHECK(p->config == fs::path("/home/ana") / ".config" / "telnetica");
}

TEST_CASE("without a home directory there are no paths") {
  CHECK_FALSE(pathsFor(Platform::MacOS, env({})));
  CHECK_FALSE(pathsFor(Platform::Windows, env({})));
  CHECK_FALSE(pathsFor(Platform::Linux, env({})));
}
