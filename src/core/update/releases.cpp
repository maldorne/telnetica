#include "core/update/releases.hpp"

#include <algorithm>
#include <utility>

#include <boost/json.hpp>

namespace telnetica::update {

  namespace json = boost::json;

  namespace {

    // The string at `key`, or nothing when missing or not a string.
    std::optional<std::string_view> stringAt(const json::object &o,
                                             std::string_view    key) {
      const json::value *v = o.if_contains(key);
      if (!v || !v->is_string())
        return std::nullopt;
      return std::string_view(v->get_string());
    }

    // A link to show: under the repository, printable ASCII without
    // anything a URL cannot hold as it is, and no way up out of it.
    bool isRepositoryPage(std::string_view url) {
      if (!url.starts_with(kRepositoryUrl) ||
          url.find("..") != std::string_view::npos)
        return false;
      return std::ranges::all_of(url, [](char c) {
        constexpr std::string_view unsafe = "\"<>\\^`{|}";
        return c > ' ' && c < 0x7f && unsafe.find(c) == std::string_view::npos;
      });
    }

    // Plain text: "\n" line ends, no control characters but tabs, no space
    // around it, and at most kMaxNotes bytes (cut on a character).
    std::string notesFrom(std::string_view body) {
      std::string out;
      out.reserve(std::min(body.size(), kMaxNotes));
      for (std::size_t i = 0; i < body.size(); ++i) {
        const char c = body[i];
        if (c == '\r') {
          if (i + 1 >= body.size() || body[i + 1] != '\n')
            out += '\n';
        } else if (c == '\n' || c == '\t' ||
                   static_cast<unsigned char>(c) >= 0x20) {
          if (c != 0x7f)
            out += c;
        }
      }
      constexpr std::string_view space = " \t\n";
      const auto                 first = out.find_first_not_of(space);
      if (first == std::string::npos)
        return {};
      out = out.substr(first, out.find_last_not_of(space) - first + 1);
      if (out.size() > kMaxNotes) {
        std::size_t cut = kMaxNotes;
        // Back to the first byte of a UTF-8 character.
        while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xc0) == 0x80)
          --cut;
        out.resize(cut);
        out += "…";
      }
      return out;
    }

    std::optional<Release> releaseFrom(const json::value &v) {
      const json::object *o = v.if_object();
      if (!o)
        return std::nullopt;
      const auto tag = stringAt(*o, "tag_name");
      if (!tag)
        return std::nullopt;
      // A draft is not published; "draft" of another type cannot be told.
      if (const json::value *draft = o->if_contains("draft"))
        if (!draft->is_bool() || draft->get_bool())
          return std::nullopt;
      auto version = parseVersion(*tag);
      if (!version)
        return std::nullopt;
      Release r{.tag = std::string(*tag), .version = std::move(*version)};
      r.name = std::string(stringAt(*o, "name").value_or(""));
      // The tag is a version, so it is safe in a path as it is.
      const auto url = stringAt(*o, "html_url").value_or("");
      r.url   = isRepositoryPage(url)
                    ? std::string(url)
                    : std::string(kRepositoryUrl) + "releases/tag/" + r.tag;
      r.notes = notesFrom(stringAt(*o, "body").value_or(""));
      if (const json::value *pre = o->if_contains("prerelease"))
        r.prerelease = pre->is_bool() && pre->get_bool();
      return r;
    }

  }  // namespace

  std::expected<std::vector<Release>, ReleasesError>
  parseReleases(std::string_view text) {
    boost::system::error_code ec;
    json::value               doc;
    try {
      doc = json::parse(text, ec);
    } catch (const std::exception &) {  // allocation, depth: not JSON to us
      return std::unexpected(ReleasesError::NotJson);
    }
    if (ec)
      return std::unexpected(ReleasesError::NotJson);
    const json::array *list = doc.if_array();
    if (!list)
      return std::unexpected(ReleasesError::BadShape);
    std::vector<Release> out;
    for (const auto &v : *list)
      if (auto r = releaseFrom(v))
        out.push_back(std::move(*r));
    return out;
  }

  std::optional<Release> newestNewer(const std::vector<Release> &releases,
                                     const Version              &current) {
    const Release *best = nullptr;
    for (const auto &r : releases)
      if (r.version > current && (!best || r.version > best->version))
        best = &r;
    if (!best)
      return std::nullopt;
    return *best;
  }

}  // namespace telnetica::update
