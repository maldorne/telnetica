#include "core/config/paths.hpp"

#include <cstdlib>

namespace telnetica::config {

  namespace fs = std::filesystem;

  std::optional<Paths> pathsFor(Platform platform, const EnvLookup &env) {
    const auto get = [&env](std::string_view name) -> std::optional<fs::path> {
      const auto value = env(name);
      if (!value || value->empty())
        return std::nullopt;
      return fs::path(*value);
    };
    switch (platform) {
    case Platform::MacOS: {
      const auto home = get("HOME");
      if (!home)
        return std::nullopt;
      const auto dir = *home / "Library" / "Application Support" / "Telnetica";
      return Paths{dir, dir};
    }
    case Platform::Windows: {
      const auto appData = get("APPDATA");
      if (!appData)
        return std::nullopt;
      const auto dir = *appData / "Telnetica";
      return Paths{dir, dir};
    }
    case Platform::Linux: {
      // The XDG base directory rules ignore relative values.
      const auto xdg = [&get](std::string_view name) -> std::optional<fs::path> {
        auto dir = get(name);
        if (dir && !dir->has_root_directory())
          return std::nullopt;
        return dir;
      };
      const auto home = get("HOME");
      auto       cfg  = xdg("XDG_CONFIG_HOME");
      auto       data = xdg("XDG_DATA_HOME");
      if ((!cfg || !data) && !home)
        return std::nullopt;
      if (!cfg)
        cfg = *home / ".config";
      if (!data)
        data = *home / ".local" / "share";
      return Paths{*cfg / "telnetica", *data / "telnetica"};
    }
    }
    return std::nullopt;
  }

  std::optional<Paths> defaultPaths() {
#if defined(__APPLE__)
    constexpr Platform platform = Platform::MacOS;
#elif defined(_WIN32)
    constexpr Platform platform = Platform::Windows;
#else
    constexpr Platform platform = Platform::Linux;
#endif
    return pathsFor(platform, [](std::string_view name) -> std::optional<std::string> {
      const char *value = std::getenv(std::string(name).c_str());
      if (!value)
        return std::nullopt;
      return std::string(value);
    });
  }

  std::string pathToUtf8(const std::filesystem::path &p) {
    const std::u8string text = p.u8string();
    return std::string(text.begin(), text.end());
  }

  std::filesystem::path pathFromUtf8(std::string_view text) {
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
  }

}  // namespace telnetica::config
