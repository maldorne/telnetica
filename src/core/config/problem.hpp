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
    WrongType,         // `detail` is the key ("section.name"), see `expected`
    BadValue,          // `detail` is the key; its word is not one it knows
    UnknownTransport,  // a saved MUD's; `detail` is the word. The MUD is left
                       // out
    BadColour,         // a user theme's; `detail` is the key, missing or not
                       // "#RRGGBB". The theme is left out
    BadBase,           // a user theme's base is not "dark" or "light"; left out
    DuplicateThemeName  // `detail` is the theme's name already in use
  };

  // The type a value must have, for WrongType.
  enum class ValueType : std::uint8_t {
    Boolean,
    Integer,
    String
  };

  // A value that has to be given: it has no default, so leaving it out of
  // an initializer does not compile.
  template <typename T> struct Required {
    Required(T v) : value(v) {}
    operator T() const { return value; }
    T value;
  };

  // A configuration file that could not be used. `line` is 1-based; 0 when
  // the problem is not tied to a line (an unreadable file). `code` must be
  // given.
  struct ConfigProblem {
    std::filesystem::path file{};
    int                   line = 0;
    Required<ProblemCode> code;
    std::string           detail{};
    ValueType             expected = ValueType::String;
    std::error_code       error{};
    bool operator==(const ConfigProblem &) const = default;
  };

  // The problem in plain English, without the file and line, for the debug
  // log only.
  std::string describe(const ConfigProblem &problem);

}  // namespace telnetica::config
