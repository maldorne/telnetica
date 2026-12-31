#include "core/model/launch_options.hpp"

#include <algorithm>
#include <array>
#include <charconv>

namespace telnetica {

  namespace {
    constexpr std::array<std::string_view, 15> scenes = {
        "connect-form",   "new-connection", "edit-mud",       "ansi",
        "palette",        "settings",       "password",       "flood",
        "theme",          "characters",     "theme-editor",   "agents",
        "agent-settings", "directory",      "software-update"};
  }  // namespace

  std::span<const std::string_view> demoScenes() {
    return scenes;
  }

  std::expected<LaunchOptions, std::string>
  parseLaunchOptions(std::span<const std::string_view> args) {
    LaunchOptions o;
    for (std::size_t i = 0; i < args.size(); ++i) {
      const std::string_view arg = args[i];
      if (arg.starts_with("-psn_"))
        continue;  // added by older macOS launchers
      // A macOS user default for this launch ("-Name value"), read by the
      // system.
      if (arg.size() > 1 && arg[0] == '-' && arg[1] != '-' &&
          i + 1 < args.size()) {
        ++i;
        continue;
      }
      const auto value = [&]() -> std::expected<std::string_view, std::string> {
        if (i + 1 >= args.size())
          return std::unexpected(std::string(arg) + " needs a value");
        return args[++i];
      };
      if (arg == "--demo-scene") {
        const auto v = value();
        if (!v)
          return std::unexpected(v.error());
        if (std::ranges::find(scenes, *v) == scenes.end())
          return std::unexpected("unknown demo scene: " + std::string(*v));
        o.demoScene = *v;
      } else if (arg == "--demo-port") {
        const auto v = value();
        if (!v)
          return std::unexpected(v.error());
        unsigned port = 0;
        const auto [end, ec] = std::from_chars(v->data(), v->data() + v->size(), port);
        if (ec != std::errc() || end != v->data() + v->size() || port == 0 || port > 65535)
          return std::unexpected("--demo-port must be 1 to 65535");
        o.demoPort = static_cast<std::uint16_t>(port);
      } else if (arg == "--screenshot") {
        const auto v = value();
        if (!v)
          return std::unexpected(v.error());
        o.screenshot = std::filesystem::path(std::u8string(v->begin(), v->end()));
      } else if (arg == "--config-dir") {
        const auto v = value();
        if (!v)
          return std::unexpected(v.error());
        o.configDir = std::filesystem::path(std::u8string(v->begin(), v->end()));
      } else if (arg == "--exit-after-paint") {
        o.exitAfterPaint = true;
      } else {
        return std::unexpected("unknown option: " + std::string(arg));
      }
    }
    if (!o.screenshot.empty() && o.demoScene.empty())
      return std::unexpected("--screenshot needs --demo-scene");
    return o;
  }

}  // namespace telnetica
