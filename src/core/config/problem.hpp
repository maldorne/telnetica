#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>

namespace telnetica::config {

  // What went wrong with a configuration file. The user interface puts it
  // into words in the user's language; describe() is for the debug log.
  enum class ProblemCode : std::uint8_t {
    NoHomeDirectory,   // `file` is the temporary folder used instead
    FolderUnreadable,  // `error` says why
    FileUnchecked,     // its existence could not be checked; `error` says why
    FileUnreadable,
    Parse,             // `detail` is the parser's own message (English)
    MissingHost,
    BadHost,
    BadPort,
    DuplicateName,     // `detail` is the name already in use
    WrongType          // `detail` is the key ("section.name"), see `expected`
  };

  // The type a value must have, for WrongType.
  enum class ValueType : std::uint8_t {
    Boolean,
    Integer,
    String
  };

  // A configuration file that could not be used. `line` is 1-based; 0 when
  // the problem is not tied to a line (an unreadable file).
  struct ConfigProblem {
    std::filesystem::path file;
    int                   line = 0;
    ProblemCode           code = ProblemCode::FileUnreadable;
    std::string           detail;
    ValueType             expected = ValueType::String;
    std::error_code       error;
    bool operator==(const ConfigProblem &) const = default;
  };

  // The problem in plain English, without the file and line, for the debug
  // log only.
  std::string describe(const ConfigProblem &problem);

}  // namespace telnetica::config
