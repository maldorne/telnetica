#pragma once

#include <ctime>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>

#include "core/text/style.hpp"

// Session logs: the game text of a session as plain text, for the player to
// keep. UTF-8, LF line ends, no colours.
namespace telnetica::log {

  // `name` made usable as a file name on Windows, macOS and Linux: the
  // characters none of them allow (\ / : * ? " < > | and control characters)
  // become '_', leading and trailing spaces and dots are dropped, and it is
  // cut to at most 80 bytes on a character boundary. "session" when nothing
  // is left.
  std::string safeFileName(std::string_view name);

  // "<name> <YYYY-MM-DD HHMMSS>.txt", with `name` made safe; `time` is the
  // local time the session started.
  std::string sessionLogName(std::string_view name, const std::tm &time);

  // What a line leaves in the log, each line ended by LF; empty when it
  // leaves nothing. A line carrying a sent command gives the text before
  // the command, when there is any, then "> " and the command.
  std::string logText(const StyledLine &line);

  // One session's log file. Lines are kept in memory until flush(). A
  // partial line (a prompt waiting for more) is written only once it is
  // complete: when a line replaces it or commitPartial() ends it as it is.
  class SessionLog {
  public:
    SessionLog() = default;
    ~SessionLog();
    SessionLog(const SessionLog &)            = delete;
    SessionLog &operator=(const SessionLog &) = delete;

    // Starts writing to `file`, created with its folders (private to the
    // user) when missing and appended to otherwise. False when it cannot be
    // opened, with the reason in `error` when given.
    bool open(const std::filesystem::path &file, std::string *error = nullptr);

    bool isOpen() const {
      return file_.has_value();
    }

    // The file being written; empty when closed.
    std::filesystem::path file() const {
      return file_.value_or(std::filesystem::path());
    }

    // A completed line. Drops the partial line: the session sends it again,
    // whole, as one of these.
    void append(const StyledLine &line);
    // Replaces the partial line; an empty one removes it.
    void setPartial(StyledLine line);
    // The partial line is complete as it is (a system line follows it, or
    // the connection ended).
    void commitPartial();

    // Writes what is kept in memory. False when the write failed: the log
    // is closed then and what was not written is dropped.
    bool flush();
    // Flushes and closes; a partial line is left out. False when the last
    // write failed.
    bool close();

  private:
    std::optional<std::filesystem::path> file_;
    std::ofstream                        out_;
    std::string                          pending_;
    std::optional<StyledLine>            partial_;
  };

}  // namespace telnetica::log
