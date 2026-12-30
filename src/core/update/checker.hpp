#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

#include "core/directory/fetch.hpp"
#include "core/directory/fetch_thread.hpp"
#include "core/update/releases.hpp"
#include "core/update/state.hpp"
#include "core/update/version.hpp"

namespace telnetica::update {

  enum class Outcome : std::uint8_t {
    Newer,     // `release` is newer than the one running
    UpToDate,  // nothing newer is published
    Failed,    // no usable answer: see `failure`
  };

  enum class Failure : std::uint8_t {
    None,
    Network,      // no answer
    Certificate,  // the server's certificate did not verify
    Timeout,
    Unexpected,  // GitHub answered something that is not the release list
    Cancelled,
  };

  struct CheckResult {
    Outcome                outcome = Outcome::Failed;
    Failure                failure = Failure::None;
    std::optional<Release> release{};
  };

  // Asks GitHub (kReleasesUrl) for the releases and looks for one above
  // `current`. Blocking.
  CheckResult check(directory::Fetcher &fetcher, const Version &current,
                    const std::atomic<bool> &cancel);

  // The state after a check at `now`: a check that got an answer is
  // remembered; a failed one is not, so the next start tries again.
  UpdateState afterCheck(UpdateState state, const CheckResult &result,
                         std::chrono::system_clock::time_point now);

  // Runs `check` on a thread of its own. Destroying it cancels the check
  // and waits for the thread.
  class Checker {
  public:
    // A null fetcher (a build without TLS): it cannot check.
    Checker(std::shared_ptr<directory::Fetcher> fetcher, Version current);

    bool available() const {
      return fetcher_ != nullptr;
    }

    // `done` is called on the checker's thread with the result. False, and
    // nothing happens, while a check is running or when it cannot check.
    bool start(std::function<void(CheckResult)> done);

  private:
    std::shared_ptr<directory::Fetcher> fetcher_;
    Version                             current_;
    directory::FetchThread              thread_;  // last: stopped first
  };

}  // namespace telnetica::update
