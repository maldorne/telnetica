#include "core/model/number_field.hpp"

#include <algorithm>
#include <charconv>
#include <system_error>

namespace telnetica {

  namespace {
    bool isSpace(char c) {
      return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
    }
  }  // namespace

  std::optional<long long> parseClamped(std::string_view text, long long min, long long max) {
    while (!text.empty() && isSpace(text.front()))
      text.remove_prefix(1);
    while (!text.empty() && isSpace(text.back()))
      text.remove_suffix(1);
    bool negative = false;
    if (!text.empty() && (text.front() == '+' || text.front() == '-')) {
      negative = text.front() == '-';
      text.remove_prefix(1);
    }
    if (text.empty() || !std::ranges::all_of(text, [](char c) { return c >= '0' && c <= '9'; }))
      return std::nullopt;

    unsigned long long magnitude = 0;
    // Only digits are left, so the one way to fail is a number too long.
    const auto result = std::from_chars(text.data(), text.data() + text.size(), magnitude);
    if (result.ec == std::errc::result_out_of_range)
      return negative ? min : max;

    if (negative && magnitude != 0) {
      if (min >= 0)
        return min;
      const auto lowest = static_cast<unsigned long long>(-(min + 1)) + 1;  // |min|
      if (magnitude >= lowest)
        return min;
      return std::min(-static_cast<long long>(magnitude), max);
    }
    if (max < 0)
      return max;
    if (magnitude >= static_cast<unsigned long long>(max))
      return max;
    return std::max(static_cast<long long>(magnitude), min);
  }

}  // namespace telnetica
