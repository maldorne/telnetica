#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>

namespace telnetica {

  // Command-line options. All are for development, documentation and
  // measurement; a normal launch passes none.
  struct LaunchOptions {
    std::string           demoScene;   // one of demoScenes(), or empty
    std::uint16_t         demoPort = 4000;  // where telnetica-testmud listens
    std::filesystem::path screenshot;  // PNG of the scene's window, then quit
    std::filesystem::path configDir;   // replaces config and data folders
    bool                  exitAfterPaint = false;  // quit once the window shows
  };

  // The scenes, in the order the documentation shows them.
  std::span<const std::string_view> demoScenes();

  // Arguments without the program name. The error is one English line.
  std::expected<LaunchOptions, std::string>
  parseLaunchOptions(std::span<const std::string_view> args);

}  // namespace telnetica
