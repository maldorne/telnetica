#include "core/update/state.hpp"

#include "core/config/files.hpp"
#include "core/config/toml_file.hpp"
#include "core/log/debug_log.hpp"

namespace telnetica::update {

  using std::chrono::system_clock;

  namespace {

    toml::date_time toToml(system_clock::time_point t) {
      const auto seconds = std::chrono::floor<std::chrono::seconds>(t);
      const auto days    = std::chrono::floor<std::chrono::days>(seconds);
      const std::chrono::year_month_day ymd{days};
      const std::chrono::hh_mm_ss       hms{seconds - days};
      return toml::date_time{
          toml::date{static_cast<int>(ymd.year()),
                     static_cast<unsigned>(ymd.month()),
                     static_cast<unsigned>(ymd.day())},
          toml::time{static_cast<unsigned>(hms.hours().count()),
                     static_cast<unsigned>(hms.minutes().count()),
                     static_cast<unsigned>(hms.seconds().count())},
          toml::time_offset{}};
    }

    // Only a full time with its offset: a local time cannot be placed.
    std::optional<system_clock::time_point>
    fromToml(const toml::date_time &dt) {
      if (!dt.offset)
        return std::nullopt;
      const std::chrono::year_month_day ymd{std::chrono::year{dt.date.year},
                                            std::chrono::month{dt.date.month},
                                            std::chrono::day{dt.date.day}};
      if (!ymd.ok())
        return std::nullopt;
      return system_clock::time_point{std::chrono::sys_days{ymd}} +
             std::chrono::hours{dt.time.hour} +
             std::chrono::minutes{dt.time.minute} +
             std::chrono::seconds{dt.time.second} -
             std::chrono::minutes{dt.offset->minutes};
    }

  }  // namespace

  UpdateState loadUpdateState(const std::filesystem::path &file) {
    const auto parsed = config::readToml(file);
    if (!parsed) {
      log::write("update", "the update state could not be read: " +
                               config::describe(parsed.error()));
      return {};
    }
    if (!*parsed)
      return {};
    const toml::table &t = **parsed;
    UpdateState        state;
    if (const auto dt = t["last_checked"].value<toml::date_time>())
      state.lastChecked = fromToml(*dt);
    if (const auto v = t["skipped_version"].value<std::string>();
        v && parseVersion(*v))
      state.skippedVersion = *v;
    return state;
  }

  bool saveUpdateState(const std::filesystem::path &file,
                       const UpdateState           &state) {
    toml::table t;
    if (state.lastChecked)
      t.insert("last_checked", toToml(*state.lastChecked));
    if (!state.skippedVersion.empty())
      t.insert("skipped_version", state.skippedVersion);
    std::string error;
    if (config::writeFileAtomic(file, config::formatToml(t), &error))
      return true;
    log::write("update", "could not keep the update state: " + error);
    return false;
  }

  bool shouldCheckAtStartup(bool                                    enabled,
                            std::optional<system_clock::time_point> lastChecked,
                            system_clock::time_point                now) {
    if (!enabled)
      return false;
    return !lastChecked || *lastChecked > now ||
           now - *lastChecked >= kCheckEvery;
  }

  bool shouldAnnounce(const Version &release, std::string_view skippedVersion,
                      bool manual) {
    if (manual)
      return true;
    const auto skipped = parseVersion(skippedVersion);
    return !skipped || *skipped != release;
  }

}  // namespace telnetica::update
