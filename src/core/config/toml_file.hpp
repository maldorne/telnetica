#pragma once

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

}  // namespace telnetica::config
