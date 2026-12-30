#include "core/update/checker.hpp"

#include <string>
#include <utility>

#include "core/log/debug_log.hpp"

namespace telnetica::update {

  using directory::FetchError;
  using directory::FetchResult;

  namespace {

    Failure failureFor(FetchError error) {
      switch (error) {
      case FetchError::Network:
        return Failure::Network;
      case FetchError::Certificate:
        return Failure::Certificate;
      case FetchError::Timeout:
        return Failure::Timeout;
      case FetchError::Cancelled:
        return Failure::Cancelled;
      case FetchError::None:
      case FetchError::TooLarge:
      case FetchError::TooManyRedirects:
      case FetchError::BadRedirect:
      case FetchError::BadStatus:
        break;
      }
      return Failure::Unexpected;
    }

    CheckResult failed(Failure why) {
      return {.outcome = Outcome::Failed, .failure = why};
    }

  }  // namespace

  CheckResult check(directory::Fetcher &fetcher, const Version &current,
                    const std::atomic<bool> &cancel) {
    log::write("update", "checking " + std::string(kReleasesUrl));
    const FetchResult answer = fetcher.fetch(std::string(kReleasesUrl), cancel);
    switch (answer.kind) {
    case FetchResult::Kind::NotFound:
      log::write("update",
                 "could not check: the release list is not there (404)");
      return failed(Failure::Unexpected);
    case FetchResult::Kind::Failed:
      log::write("update", "could not check: " + answer.detail);
      return failed(failureFor(answer.error));
    case FetchResult::Kind::Ok:
      break;
    }
    const auto releases = parseReleases(answer.body);
    if (!releases) {
      log::write("update", "could not check: the answer is not a release list");
      return failed(Failure::Unexpected);
    }
    auto newer = newestNewer(*releases, current);
    if (!newer) {
      log::write("update", "up to date: " + toString(current) +
                               " is the newest of " +
                               std::to_string(releases->size()) + " releases");
      return {.outcome = Outcome::UpToDate};
    }
    log::write("update", "newer release: " + newer->tag);
    return {.outcome = Outcome::Newer, .release = std::move(newer)};
  }

  UpdateState afterCheck(UpdateState state, const CheckResult &result,
                         std::chrono::system_clock::time_point now) {
    if (result.outcome != Outcome::Failed)
      state.lastChecked = now;
    return state;
  }

  Checker::Checker(std::shared_ptr<directory::Fetcher> fetcher, Version current)
      : fetcher_(std::move(fetcher)), current_(std::move(current)) {}

  bool Checker::start(std::function<void(CheckResult)> done) {
    if (!fetcher_)
      return false;
    return thread_.start(
        [this, done = std::move(done)](const std::atomic<bool> &cancel) {
          done(check(*fetcher_, current_, cancel));
        });
  }

}  // namespace telnetica::update
