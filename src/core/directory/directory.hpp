#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/config/mud.hpp"

// The shared MUD directory (maldorne/mud-directory, muds.json): its
// document, version 1, described for authors in
// docs/content/reference/mud-directory.md.
namespace telnetica::directory {

  // The only schema this version reads.
  inline constexpr std::int64_t kSchema = 1;

  // Where the directory is published.
  inline constexpr std::string_view kUrl =
      "https://raw.githubusercontent.com/maldorne/mud-directory/main/"
      "muds.json";

  // One MUD of the directory, checked. Optional text fields are empty when
  // the entry has none (or had one that was not valid).
  struct Entry {
    std::string                  name;
    std::string                  host;
    std::uint16_t                port = 0;
    std::optional<std::uint16_t> tlsPort{};
    std::string                  wssUrl{};    // wss://host[:port][/path]
    std::string                  encoding{};  // a canonical encoding id
    std::string                  language{};  // a BCP 47 tag
    std::string                  website{};   // http:// or https://
    std::string                  description{};
    std::vector<std::string>     tags{};
    bool                         operator==(const Entry &) const = default;
  };

  // Something in the document that was left out: a whole entry (when a
  // required field is missing or wrong) or one field of it. For the debug
  // log and the directory's authors; `index` counts from 0.
  struct Problem {
    std::size_t index = 0;
    std::string name{};  // the entry's name, when it has a usable one
    std::string message;
    bool        operator==(const Problem &) const = default;
  };

  struct Directory {
    std::vector<Entry>   muds;  // sorted by name, ignoring case and accents
    std::vector<Problem> problems;
  };

  enum class DocumentError : std::uint8_t {
    NotJson,      // not JSON at all
    BadShape,     // not {"schema": <integer>, "muds": [...]}
    NewerSchema,  // a schema this version does not know: a newer one
  };

  // Reads a directory document. Entries that cannot be used are skipped and
  // reported in `problems`, as are optional fields that are not valid (the
  // entry is kept without them). Fields this version does not know are
  // ignored, so later versions can add them.
  std::expected<Directory, DocumentError> parse(std::string_view json);

  // Whether `entry` matches what was typed in the search field: every word
  // of `query` appears in its name, tags, language or description, ignoring
  // case and accents. An empty query matches everything.
  bool matches(const Entry &entry, std::string_view query);

  // The saved MUD "Add" makes from `entry`, without an id: WebSocket (wss)
  // when it has a wss_url, else telnet over TLS when it has a tls_port, else
  // telnet; a kind this build cannot use is skipped. `defaultEncoding` is
  // used when the entry names none. The description and website go to its
  // notes.
  config::Mud mudFor(const Entry &entry, std::string_view defaultEncoding);

}  // namespace telnetica::directory
