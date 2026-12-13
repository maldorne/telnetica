#include "core/session/commands.hpp"

#include <utility>

namespace telnetica {

  std::vector<std::string> splitCommands(std::string_view line) {
    if (line.empty())
      return {""};
    std::vector<std::string> out;
    std::string              current;
    for (std::size_t i = 0; i < line.size(); ++i) {
      const char c = line[i];
      if (c == '\\' && i + 1 < line.size() && line[i + 1] == ';') {
        current.push_back(';');
        ++i;
      } else if (c == ';') {
        if (!current.empty())
          out.push_back(std::move(current));
        current.clear();
      } else {
        current.push_back(c);
      }
    }
    if (!current.empty())
      out.push_back(std::move(current));
    return out;
  }

}  // namespace telnetica
