#pragma once

#include <chrono>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>

#include <toml++/toml.hpp>

#include "core/config/problem.hpp"

namespace telnetica::config {

  // The parsed file; an empty optional when the file does not exist; a
  // problem when it cannot be checked, read or parsed.
  std::expected<std::optional<toml::table>, ConfigProblem>
  readToml(const std::filesystem::path &file);

  // TOML text for a table, ending in a newline.
  std::string formatToml(const toml::table &table);

  // A time as a TOML offset date-time in UTC, to the second.
  toml::date_time toTomlTime(std::chrono::system_clock::time_point t);
  // Only a full time with its offset: a local time cannot be placed.
  std::optional<std::chrono::system_clock::time_point>
  fromTomlTime(const toml::date_time &dt);

}  // namespace telnetica::config
