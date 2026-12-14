#pragma once

#include <optional>
#include <string_view>

namespace telnetica {

  // A whole number typed into a field. Surrounding spaces are ignored and a
  // value out of range is brought to the nearest limit; text that is not a
  // whole number gives nothing.
  std::optional<long long> parseClamped(std::string_view text, long long min, long long max);

}  // namespace telnetica
