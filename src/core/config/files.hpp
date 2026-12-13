#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace telnetica::config {

  // The whole file, or nothing when it is missing or cannot be read.
  std::optional<std::string> readFile(const std::filesystem::path &file);

  // Replaces `file` with `content` in one step: writes a temporary file next
  // to it, then renames it over the original, so a crash never leaves half a
  // file. Creates missing directories. On failure the old file is untouched,
  // the result is false and `error`, when given, says why.
  bool writeFileAtomic(const std::filesystem::path &file,
                       std::string_view content, std::string *error = nullptr);

}  // namespace telnetica::config
