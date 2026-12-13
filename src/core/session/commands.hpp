#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace telnetica {

  // Splits an input line into commands at ';'. "\;" is a literal ';'.
  // Empty commands are skipped, but an empty line is one empty command
  // (Enter on an empty input sends a blank line, which MUDs expect).
  std::vector<std::string> splitCommands(std::string_view line);

}  // namespace telnetica
