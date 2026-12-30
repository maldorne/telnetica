#include <cstddef>
#include <cstdint>
#include <string_view>

#include "core/update/releases.hpp"

namespace update = telnetica::update;

// Any answer from the network is read without a crash; every release kept
// links under the repository, and the one offered is newer than the one
// running.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data,
                                      std::size_t         size) {
  const auto releases = update::parseReleases(
      std::string_view(reinterpret_cast<const char *>(data), size));
  if (!releases)
    return 0;
  for (const auto &r : *releases)
    if (!r.url.starts_with(update::kRepositoryUrl) ||
        r.notes.size() > update::kMaxNotes + 3)
      __builtin_trap();
  const update::Version current{0, 1, 1, {}};
  if (const auto newer = update::newestNewer(*releases, current))
    if (!(newer->version > current))
      __builtin_trap();
  return 0;
}
