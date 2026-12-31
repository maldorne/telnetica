#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "core/config/mud.hpp"

namespace telnetica {

  // The saved MUDs as the start screen lists them: those connected before,
  // most recent first; then the others by name, ignoring case and accents.
  std::vector<const config::Mud *>
  byRecentUse(std::span<const config::Mud> muds);

  enum class AgoUnit : std::uint8_t {
    Never,
    Today,
    Yesterday,
    Days,
    Weeks,
    Months,
    Years
  };

  struct Ago {
    AgoUnit  unit  = AgoUnit::Never;
    unsigned count = 0;  // for Days, Weeks, Months and Years
  };

  // How long ago `when` was, by calendar days in the local time zone: today,
  // yesterday, 2–6 days, 1–4 weeks (up to 29 days), then months of 30 days
  // up to 364 days, then years of 365. A time ahead of `now` is today.
  Ago ago(std::optional<std::chrono::system_clock::time_point> when,
          std::chrono::system_clock::time_point                now);
  // The same for a clock `utcOffset` ahead of UTC.
  Ago ago(std::optional<std::chrono::system_clock::time_point> when,
          std::chrono::system_clock::time_point                now,
          std::chrono::seconds                                 utcOffset);

  // The character Connect offers for `mud`: the one last connected with
  // (none if that was none) while it still exists; otherwise, and when it
  // was never connected, its first character; none when it has none.
  std::string defaultCharacter(const config::Mud &mud);

  // "host:port", the WebSocket path when not "/", then " · TLS", " · wss"
  // or " · ws".
  std::string addressText(const config::Mud &mud);

}  // namespace telnetica
