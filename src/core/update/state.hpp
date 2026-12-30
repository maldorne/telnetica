#pragma once

#include <chrono>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include "core/update/version.hpp"

// What the update check remembers between runs (not a setting: the data
// folder's update-check.toml), and when it runs.
namespace telnetica::update {

  // Checked at start at most this often.
  inline constexpr std::chrono::hours kCheckEvery{24};

  struct UpdateState {
    // The last check that got an answer, to the second.
    std::optional<std::chrono::system_clock::time_point> lastChecked{};
    // The release the user chose to skip ("0.2.0"), or empty.
    std::string skippedVersion{};
  };

  // A missing or broken file, or values of the wrong type, give the
  // defaults: the state is only a convenience.
  UpdateState loadUpdateState(const std::filesystem::path &file);

  // False when the file could not be written.
  bool saveUpdateState(const std::filesystem::path &file,
                       const UpdateState           &state);

  // Whether to check at start: the setting is on and the last check is a
  // day old or more (or never happened, or is in the future: the clock was
  // wrong).
  bool shouldCheckAtStartup(
      bool                                                 enabled,
      std::optional<std::chrono::system_clock::time_point> lastChecked,
      std::chrono::system_clock::time_point                now);

  // Whether a newer release is shown: always when the user asked, else
  // unless it is the version skipped.
  bool shouldAnnounce(const Version &release, std::string_view skippedVersion,
                      bool manual);

}  // namespace telnetica::update
