#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace telnetica::config {

  // The whole file, or nothing when it is missing or cannot be read.
  std::optional<std::string> readFile(const std::filesystem::path &file);

  // Replaces `file` with `content` in one step: writes a new temporary file
  // with a unique name next to it, flushes it to disk, then renames it over
  // the original, so a crash never leaves half a file. Creates missing
  // directories. The replacement keeps the old file's permissions, and a
  // symlink is written through to the file it points at, keeping the link.
  // On failure the old file is untouched, no temporary file is left, the
  // result is false and `error`, when given, says why.
  bool writeFileAtomic(const std::filesystem::path &file,
                       std::string_view content, std::string *error = nullptr);

}  // namespace telnetica::config
