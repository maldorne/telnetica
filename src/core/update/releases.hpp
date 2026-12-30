#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/update/version.hpp"

// Telnetica's releases as GitHub lists them, to tell whether a newer one is
// out.
namespace telnetica::update {

  // Every release, pre-releases included (/releases/latest leaves them out,
  // and for now every release is one). GitHub lists the newest first.
  inline constexpr std::string_view kReleasesUrl =
      "https://api.github.com/repos/maldorne/telnetica/releases?per_page=30";

  // Release pages are only ever linked under here.
  inline constexpr std::string_view kRepositoryUrl =
      "https://github.com/maldorne/telnetica/";

  // Longest release notes kept, in bytes; longer ones are cut with "…".
  inline constexpr std::size_t kMaxNotes = 20'000;

  struct Release {
    std::string tag;  // as published: "v0.2.0"
    Version     version;
    std::string name{};   // empty when it has none
    std::string url;      // its page on GitHub, always under kRepositoryUrl
    std::string notes{};  // plain text, trimmed, "\n" line ends
    bool        prerelease = false;
  };

  enum class ReleasesError : std::uint8_t {
    NotJson,   // not JSON at all
    BadShape,  // not a list
  };

  // Reads GitHub's list of releases. Drafts, and tags that are not versions
  // ("v1.2.3", "1.2.3-rc.1"), are left out, as are entries without a tag;
  // optional fields of the wrong type count as missing. A page that is not
  // one of the repository's (see kRepositoryUrl) is replaced with the tag's
  // own page. Never throws: what arrives from the network may be anything.
  std::expected<std::vector<Release>, ReleasesError>
  parseReleases(std::string_view json);

  // The highest release above `current`, if any.
  std::optional<Release> newestNewer(const std::vector<Release> &releases,
                                     const Version              &current);

}  // namespace telnetica::update
