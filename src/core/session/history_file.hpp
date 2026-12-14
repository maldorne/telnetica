#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "core/session/history.hpp"

namespace telnetica {

  // The commands in a history file, oldest first; empty when it is missing.
  std::vector<std::string> loadHistory(const std::filesystem::path &file);

  // Writes the history, one command per line (UTF-8, LF), atomically.
  // Entries containing a line break are left out.
  bool saveHistory(const std::filesystem::path &file, const History &history);

  // File name (without .txt) for a connection's history: the saved MUD's id,
  // or "host-<host>-<port>" for a connection that is not saved.
  std::string historyKey(std::string_view mudId, std::string_view host,
                         std::uint16_t port);

}  // namespace telnetica
