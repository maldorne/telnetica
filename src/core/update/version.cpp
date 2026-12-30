#include "core/update/version.hpp"

#include <algorithm>
#include <charconv>

namespace telnetica::update {

  namespace {

    bool isDigits(std::string_view s) {
      return !s.empty() && std::ranges::all_of(
                               s, [](char c) { return c >= '0' && c <= '9'; });
    }

    // [0-9A-Za-z-]+
    bool isIdentifier(std::string_view s) {
      return !s.empty() && std::ranges::all_of(s, [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
               (c >= 'a' && c <= 'z') || c == '-';
      });
    }

    // A numeric part: digits, no leading zero, fits in 64 bits.
    std::optional<std::uint64_t> number(std::string_view s) {
      if (!isDigits(s) || (s.size() > 1 && s[0] == '0'))
        return std::nullopt;
      std::uint64_t value = 0;
      const auto [end, ec] =
          std::from_chars(s.data(), s.data() + s.size(), value);
      if (ec != std::errc{} || end != s.data() + s.size())
        return std::nullopt;
      return value;
    }

    // Dot-separated identifiers, each checked with `ok`.
    template <typename Check>
    std::optional<std::vector<std::string>> identifiers(std::string_view s,
                                                        Check            ok) {
      std::vector<std::string> out;
      while (true) {
        const auto dot  = s.find('.');
        const auto part = s.substr(0, dot);
        if (!ok(part))
          return std::nullopt;
        out.emplace_back(part);
        if (dot == std::string_view::npos)
          return out;
        s.remove_prefix(dot + 1);
      }
    }

    std::strong_ordering compareIdentifier(const std::string &a,
                                           const std::string &b) {
      const bool an = isDigits(a);
      const bool bn = isDigits(b);
      if (an && bn) {
        // No leading zeros: the longer number is the bigger one.
        if (a.size() != b.size())
          return a.size() <=> b.size();
        return a.compare(b) <=> 0;
      }
      if (an != bn)
        return an ? std::strong_ordering::less : std::strong_ordering::greater;
      return a.compare(b) <=> 0;
    }

  }  // namespace

  std::strong_ordering operator<=>(const Version &a, const Version &b) {
    if (auto c = a.major <=> b.major; c != 0)
      return c;
    if (auto c = a.minor <=> b.minor; c != 0)
      return c;
    if (auto c = a.patch <=> b.patch; c != 0)
      return c;
    // A release is above its pre-releases.
    if (a.pre.empty() || b.pre.empty())
      return a.pre.empty() <=> b.pre.empty();
    const auto n = std::min(a.pre.size(), b.pre.size());
    for (std::size_t i = 0; i < n; ++i)
      if (auto c = compareIdentifier(a.pre[i], b.pre[i]); c != 0)
        return c;
    return a.pre.size() <=> b.pre.size();
  }

  std::optional<Version> parseVersion(std::string_view text) {
    if (text.starts_with('v'))
      text.remove_prefix(1);
    if (const auto plus = text.find('+'); plus != std::string_view::npos) {
      if (!identifiers(text.substr(plus + 1), isIdentifier))
        return std::nullopt;
      text = text.substr(0, plus);
    }
    std::vector<std::string> pre;
    if (const auto dash = text.find('-'); dash != std::string_view::npos) {
      auto parts = identifiers(text.substr(dash + 1), [](std::string_view s) {
        return isIdentifier(s) && (!isDigits(s) || number(s));
      });
      if (!parts)
        return std::nullopt;
      pre  = std::move(*parts);
      text = text.substr(0, dash);
    }
    const auto core = identifiers(
        text, [](std::string_view s) { return number(s).has_value(); });
    if (!core || core->size() != 3)
      return std::nullopt;
    return Version{*number((*core)[0]), *number((*core)[1]),
                   *number((*core)[2]), std::move(pre)};
  }

  std::string toString(const Version &v) {
    std::string out = std::to_string(v.major) + '.' + std::to_string(v.minor) +
                      '.' + std::to_string(v.patch);
    for (std::size_t i = 0; i < v.pre.size(); ++i)
      out += (i == 0 ? '-' : '.') + v.pre[i];
    return out;
  }

}  // namespace telnetica::update
