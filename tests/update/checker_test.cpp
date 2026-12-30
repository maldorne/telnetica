#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>

#include "core/update/checker.hpp"

using namespace telnetica;
using namespace telnetica::update;
using namespace std::chrono_literals;
using directory::FetchError;
using directory::FetchResult;
using std::chrono::system_clock;

namespace {

  class FakeFetcher final : public directory::Fetcher {
  public:
    FetchResult result;
    std::string url;
    int         calls = 0;

    FetchResult fetch(const std::string &u,
                      const std::atomic<bool> &) override {
      ++calls;
      url = u;
      return result;
    }
  };

  FetchResult ok(std::string body) {
    return {.kind = FetchResult::Kind::Ok, .body = std::move(body)};
  }

  FetchResult failed(FetchError error) {
    return {.kind = FetchResult::Kind::Failed, .error = error};
  }

  const std::string kList = R"([
    {"tag_name": "v0.2.0", "prerelease": true, "draft": false,
     "html_url": "https://github.com/maldorne/telnetica/releases/tag/v0.2.0"},
    {"tag_name": "v0.1.1", "prerelease": true, "draft": false}])";

  const Version                  kCurrent = *parseVersion("0.1.1");
  const std::atomic<bool>        kGoOn{false};
  const system_clock::time_point kNow{std::chrono::seconds(1'800'000'000)};

}  // namespace

TEST_CASE("a newer release on GitHub is found") {
  FakeFetcher fetcher;
  fetcher.result    = ok(kList);
  const auto result = check(fetcher, kCurrent, kGoOn);
  CHECK(fetcher.url == std::string(kReleasesUrl));
  CHECK(result.outcome == Outcome::Newer);
  REQUIRE(result.release);
  CHECK(result.release->tag == "v0.2.0");
}

TEST_CASE("nothing newer: up to date") {
  FakeFetcher fetcher;
  fetcher.result = ok(kList);
  CHECK(check(fetcher, *parseVersion("0.2.0"), kGoOn).outcome ==
        Outcome::UpToDate);
  fetcher.result = ok("[]");
  CHECK(check(fetcher, kCurrent, kGoOn).outcome == Outcome::UpToDate);
}

TEST_CASE("a failed check says why") {
  FakeFetcher fetcher;
  const std::pair<FetchResult, Failure> cases[] = {
      {failed(FetchError::Network), Failure::Network},
      {failed(FetchError::Certificate), Failure::Certificate},
      {failed(FetchError::Timeout), Failure::Timeout},
      {failed(FetchError::Cancelled), Failure::Cancelled},
      {failed(FetchError::BadStatus), Failure::Unexpected},
      {failed(FetchError::TooLarge), Failure::Unexpected},
      {failed(FetchError::BadRedirect), Failure::Unexpected},
      {{.kind = FetchResult::Kind::NotFound}, Failure::Unexpected},
      {ok("{\"message\": \"API rate limit exceeded\"}"), Failure::Unexpected},
      {ok("<html>"), Failure::Unexpected},
  };
  for (const auto &[answer, why] : cases) {
    fetcher.result    = answer;
    const auto result = check(fetcher, kCurrent, kGoOn);
    CHECK(result.outcome == Outcome::Failed);
    CHECK(result.failure == why);
    CHECK_FALSE(result.release);
  }
}

TEST_CASE("the time of a check is kept only when it got an answer") {
  const UpdateState before{.lastChecked    = kNow - 48h,
                           .skippedVersion = "0.2.0"};
  auto              after =
      afterCheck(before, CheckResult{.outcome = Outcome::UpToDate}, kNow);
  CHECK(after.lastChecked == kNow);
  CHECK(after.skippedVersion == "0.2.0");
  after = afterCheck(before, CheckResult{.outcome = Outcome::Newer}, kNow);
  CHECK(after.lastChecked == kNow);
  // Offline: tried again at the next start.
  after = afterCheck(before,
                     CheckResult{.outcome = Outcome::Failed,
                                 .failure = Failure::Network},
                     kNow);
  CHECK(after.lastChecked == kNow - 48h);
}

TEST_CASE("the checker runs on its own thread and hands back the result") {
  auto fetcher    = std::make_shared<FakeFetcher>();
  fetcher->result = ok(kList);
  std::mutex                 m;
  std::condition_variable    cv;
  std::optional<CheckResult> got;
  Checker                    checker(fetcher, kCurrent);  // stopped first
  CHECK(checker.start([&](CheckResult r) {
    std::lock_guard lock(m);
    got = std::move(r);
    cv.notify_one();
  }));
  std::unique_lock lock(m);
  REQUIRE(cv.wait_for(lock, 5s, [&] { return got.has_value(); }));
  CHECK(got->outcome == Outcome::Newer);
}

TEST_CASE("a checker without a fetcher (no TLS) cannot check") {
  Checker checker(nullptr, kCurrent);
  CHECK_FALSE(checker.available());
  CHECK_FALSE(checker.start([](CheckResult) {}));
}
