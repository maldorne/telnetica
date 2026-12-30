#pragma once

#include <compare>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Versions as semver.org (2.0.0) writes them, for the release tags.
namespace telnetica::update {

  struct Version {
    std::uint64_t            major = 0;
    std::uint64_t            minor = 0;
    std::uint64_t            patch = 0;
    std::vector<std::string> pre{};  // the pre-release identifiers

    bool operator==(const Version &) const = default;
    // Precedence (semver.org §11): a pre-release comes before its release;
    // its identifiers compare one by one, numbers by value and below words,
    // words in ASCII order, and a shorter list first when the rest is
    // equal.
    friend std::strong_ordering operator<=>(const Version &a, const Version &b);
  };

  // "MAJOR.MINOR.PATCH[-pre][+build]", with an optional leading "v" (as in
  // the tags). Build metadata is accepted and dropped. Nothing for anything
  // else, leading zeros included.
  std::optional<Version> parseVersion(std::string_view text);

  // "MAJOR.MINOR.PATCH[-pre]": no "v", no build metadata.
  std::string toString(const Version &version);

}  // namespace telnetica::update
