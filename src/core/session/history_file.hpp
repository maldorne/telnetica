#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "core/session/history.hpp"

namespace telnetica {

  // At most this much of the end of a history file is read.
  inline constexpr std::size_t kHistoryReadLimit = 256 * 1024;

  // The newest `capacity` commands in a history file, oldest first; empty
  // when it is missing. Only the last kHistoryReadLimit bytes are read, a line
  // cut by that limit is dropped, and so are lines that are not valid UTF-8.
  std::vector<std::string> loadHistory(
      const std::filesystem::path &file,
      std::size_t                  capacity = History::kDefaultCapacity);

  // Writes the history, one command per line (UTF-8, LF), atomically, as a
  // file only the owner can read; missing directories are created the same
  // way, and an existing history/ and history/hosts/ are made owner-only.
  // Entries containing a line break are left out.
  bool saveHistory(const std::filesystem::path &file, const History &history);

  // Where a connection's history lives, relative to the history directory:
  // "<id>.txt" for a saved MUD; for one that is not saved,
  // "hosts/<host slug>-<port>-<hash>.txt", where the hash covers the exact
  // host (lowercased) and port, so hosts that slug alike stay apart and a
  // saved MUD's id can never name the same file.
  std::filesystem::path historyFile(std::string_view mudId,
                                    std::string_view host, std::uint16_t port);

}  // namespace telnetica
