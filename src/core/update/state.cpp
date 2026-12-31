#include "core/update/state.hpp"

#include "core/config/files.hpp"
#include "core/config/toml_file.hpp"
#include "core/log/debug_log.hpp"

namespace telnetica::update {

  using std::chrono::system_clock;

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
      state.lastChecked = config::fromTomlTime(*dt);
    if (const auto v = t["skipped_version"].value<std::string>();
        v && parseVersion(*v))
      state.skippedVersion = *v;
    return state;
  }

  bool saveUpdateState(const std::filesystem::path &file,
                       const UpdateState           &state) {
    toml::table t;
    if (state.lastChecked)
      t.insert("last_checked", config::toTomlTime(*state.lastChecked));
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
