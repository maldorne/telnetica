#pragma once

#include <filesystem>
#include <string>

namespace telnetica::config {

  // A configuration file that could not be used. `line` is 1-based; 0 when
  // the problem is not tied to a line (an unreadable file).
  struct ConfigProblem {
    std::filesystem::path file;
    int                   line = 0;
    std::string           message;
    bool operator==(const ConfigProblem &) const = default;
  };

}  // namespace telnetica::config
