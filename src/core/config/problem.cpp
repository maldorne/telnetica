#include "core/config/problem.hpp"

namespace telnetica::config {

  std::string describe(const ConfigProblem &p) {
    const auto withError = [&p](std::string text) {
      return p.error ? text + ": " + p.error.message() : text;
    };
    switch (ProblemCode{p.code}) {
    case ProblemCode::NoHomeDirectory:
      return "no home directory; using a temporary one";
    case ProblemCode::FolderUnreadable:
      return withError("the folder cannot be read");
    case ProblemCode::FileUnchecked:
      return withError("the file cannot be checked");
    case ProblemCode::FileUnreadable:
      return "the file cannot be read";
    case ProblemCode::Parse:
      return p.detail;
    case ProblemCode::MissingHost:
      return "host is missing";
    case ProblemCode::BadHost:
      return "host must be a name or address, without a user name or path";
    case ProblemCode::BadPort:
      return "port must be a number from 1 to 65535";
    case ProblemCode::DuplicateName:
      return "a MUD named " + p.detail + " already exists";
    case ProblemCode::WrongType:
      switch (p.expected) {
      case ValueType::Boolean:
        return p.detail + " must be a boolean (true or false); ignored";
      case ValueType::Integer:
        return p.detail + " must be an integer; ignored";
      case ValueType::String:
        return p.detail + " must be a string; ignored";
      }
      return p.detail + " has the wrong type; ignored";
    case ProblemCode::BadValue:
      return p.detail + " has a value that is not known; ignored";
    case ProblemCode::UnknownTransport:
      return "transport " + p.detail + " is not known; MUD left out";
    case ProblemCode::BadColour:
      return p.detail + " is missing or not a #RRGGBB colour; theme left out";
    case ProblemCode::BadBase:
      return "base must be \"dark\" or \"light\"; theme left out";
    case ProblemCode::DuplicateThemeName:
      return "a theme named " + p.detail + " already exists";
    }
    return "unknown problem";
  }

}  // namespace telnetica::config
