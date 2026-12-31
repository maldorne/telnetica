#include "core/model/welcome.hpp"

#include <algorithm>
#include <ctime>

#include "core/text/fold.hpp"

namespace telnetica {

  namespace {

    // The local calendar date of `time`. The C library rather than
    // std::chrono::current_zone: libc++ (macOS) has no time zone database.
    std::chrono::sys_days localDay(std::chrono::system_clock::time_point time) {
      const std::time_t seconds = std::chrono::system_clock::to_time_t(
          std::chrono::floor<std::chrono::seconds>(time));
      std::tm local{};
#ifdef _WIN32
      const bool known = localtime_s(&local, &seconds) == 0;
#else
      const bool known = localtime_r(&seconds, &local) != nullptr;
#endif
      if (!known)  // out of the C library's range: the UTC date
        return std::chrono::floor<std::chrono::days>(time);
      return std::chrono::year(local.tm_year + 1900) /
             std::chrono::month(static_cast<unsigned>(local.tm_mon + 1)) /
             std::chrono::day(static_cast<unsigned>(local.tm_mday));
    }

    Ago agoBetween(std::chrono::sys_days when, std::chrono::sys_days now) {
      const auto days = static_cast<unsigned>(
          std::max<std::chrono::days::rep>(0, (now - when).count()));
      if (days == 0)
        return {.unit = AgoUnit::Today};
      if (days == 1)
        return {.unit = AgoUnit::Yesterday};
      if (days < 7)
        return {.unit = AgoUnit::Days, .count = days};
      if (days < 30)
        return {.unit = AgoUnit::Weeks, .count = days / 7};
      if (days < 365)
        return {.unit = AgoUnit::Months, .count = std::max(1U, days / 30)};
      return {.unit = AgoUnit::Years, .count = days / 365};
    }

  }  // namespace

  std::vector<const config::Mud *>
  byRecentUse(std::span<const config::Mud> muds) {
    std::vector<const config::Mud *> sorted;
    sorted.reserve(muds.size());
    for (const auto &mud : muds)
      sorted.push_back(&mud);
    std::ranges::stable_sort(sorted,
                             [](const config::Mud *a, const config::Mud *b) {
                               // An empty optional orders before any time: the
                               // never connected go last.
                               if (a->lastConnected != b->lastConnected)
                                 return a->lastConnected > b->lastConnected;
                               const auto fa = foldForSearch(a->name);
                               const auto fb = foldForSearch(b->name);
                               return fa != fb ? fa < fb : a->id < b->id;
                             });
    return sorted;
  }

  Ago ago(std::optional<std::chrono::system_clock::time_point> when,
          std::chrono::system_clock::time_point                now) {
    if (!when)
      return {};
    return agoBetween(localDay(*when), localDay(now));
  }

  Ago ago(std::optional<std::chrono::system_clock::time_point> when,
          std::chrono::system_clock::time_point                now,
          std::chrono::seconds                                 utcOffset) {
    if (!when)
      return {};
    return agoBetween(std::chrono::floor<std::chrono::days>(*when + utcOffset),
                      std::chrono::floor<std::chrono::days>(now + utcOffset));
  }

  std::string defaultCharacter(const config::Mud &mud) {
    if (mud.lastConnected) {
      if (mud.lastCharacter.empty())
        return {};
      if (const auto *c = config::findCharacter(mud, mud.lastCharacter))
        return c->name;
    }
    return mud.characters.empty() ? std::string() : mud.characters.front().name;
  }

  std::string addressText(const config::Mud &mud) {
    std::string text = mud.host + ":" + std::to_string(mud.port);
    if (isWebSocket(mud.transport) && mud.path != "/")
      text += mud.path;
    switch (mud.transport) {
    case TransportKind::Telnet:
      break;
    case TransportKind::Tls:
      text += " · TLS";
      break;
    case TransportKind::Wss:
    case TransportKind::Ws:
      text += " · ";
      text += transportId(mud.transport);
      break;
    }
    return text;
  }

}  // namespace telnetica
