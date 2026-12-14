#include "core/model/font_size.hpp"

#include <array>

#include "core/config/settings.hpp"

namespace telnetica {

  namespace {
    constexpr std::array steps = {9, 10, 11, 12, 13, 14, 15, 16, 18, 20, 22, 24, 28, 32};
    static_assert(steps.front() == config::kMinFontSize);
    static_assert(steps.back() == config::kMaxFontSize);
  }  // namespace

  int biggerFontSize(int size) {
    for (const int step : steps)
      if (step > size)
        return step;
    return steps.back();
  }

  int smallerFontSize(int size) {
    for (auto it = steps.rbegin(); it != steps.rend(); ++it)
      if (*it < size)
        return *it;
    return steps.front();
  }

}  // namespace telnetica
