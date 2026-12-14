#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace telnetica::config {

  // Who may read what a write creates. Shared follows the process umask
  // (0666 files, 0777 directories before it); Private is for the owner only
  // (0600 files, 0700 directories), for history and the debug log. New files
  // and directories get it; an existing file replaced as Private becomes 0600
  // too, while existing directories keep their permissions. Windows ignores
  // it.
  enum class FileAccess : std::uint8_t {
    Shared,
    Private
  };

  // The whole file, or nothing when it is missing or cannot be read.
  std::optional<std::string> readFile(const std::filesystem::path &file);

  // Replaces `file` with `content` in one step: writes a new temporary file
  // with a unique name next to it, flushes it to disk, then renames it over
  // the original, so a crash never leaves half a file. Creates missing
  // directories. A Shared replacement keeps the old file's permissions; a
  // Private one is always 0600. A symlink is written through to the file it
  // points at, keeping the link. On failure the old file is untouched, no
  // temporary file is left, the result is false and `error`, when given, says
  // why. The directories created for the file get `access`.
  bool writeFileAtomic(const std::filesystem::path &file,
                       std::string_view content, std::string *error = nullptr,
                       FileAccess access = FileAccess::Shared);

  // Creates `file` empty, and its missing directories, with `access` when it
  // does not exist yet; an existing file keeps its content. For files that
  // are then opened for appending, such as the debug log. With Private (not
  // on Windows) an existing file must be a regular file, never a symlink,
  // and is made 0600 when its permissions are looser. False, with `error`
  // when given, when it cannot be created or is refused.
  bool ensureFile(const std::filesystem::path &file, FileAccess access,
                  std::string *error = nullptr);

}  // namespace telnetica::config
