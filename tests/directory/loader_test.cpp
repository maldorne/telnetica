#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>

#include "core/config/files.hpp"
#include "core/directory/loader.hpp"
#include "support/temp_dir.hpp"

using namespace telnetica;
using namespace telnetica::directory;
using namespace std::chrono_literals;
using std::chrono::system_clock;

namespace {

  const std::string kDoc = R"({"schema": 1, "muds": [
    {"name": "Ashen Keep", "host": "ashen.example.net", "port": 4000}]})";

  // Answers every fetch with `result`, and counts them.
  class FakeFetcher final : public Fetcher {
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

  const system_clock::time_point kNow{std::chrono::seconds(1'800'000'000)};
  const std::atomic<bool>        kGoOn{false};

}  // namespace

TEST_CASE("the directory is fetched, kept, and not fetched again for a day") {
  test_support::TempDir dir;
  const auto            cache = dir / "muds-directory.json";
  FakeFetcher           fetcher;
  fetcher.result = ok(kDoc);

  State state = load(cache, &fetcher, kNow, kGoOn);
  CHECK(fetcher.calls == 1);
  CHECK(fetcher.url == std::string(kUrl));
  CHECK(state.status == Status::Current);
  CHECK(state.fetched == kNow);
  REQUIRE(state.directory.muds.size() == 1);
  CHECK(std::filesystem::exists(cache));

  // Within the day: the copy, without fetching.
  state = load(cache, &fetcher, kNow + 23h, kGoOn);
  CHECK(fetcher.calls == 1);
  CHECK(state.status == Status::Current);
  CHECK(state.fetched == kNow);
  CHECK(state.directory.muds.size() == 1);

  // A day later: fetched again.
  state = load(cache, &fetcher, kNow + 24h, kGoOn);
  CHECK(fetcher.calls == 2);
  CHECK(state.fetched == kNow + 24h);

  // A copy from the future (the clock went back) is not trusted as recent.
  state = load(cache, &fetcher, kNow, kGoOn);
  CHECK(fetcher.calls == 3);
}

TEST_CASE("offline, the last copy is shown with its age") {
  test_support::TempDir dir;
  const auto            cache = dir / "muds-directory.json";
  FakeFetcher           fetcher;
  fetcher.result = ok(kDoc);
  load(cache, &fetcher, kNow, kGoOn);

  fetcher.result    = {.kind  = FetchResult::Kind::Failed,
                       .error = FetchError::Network};
  const State state = load(cache, &fetcher, kNow + 72h, kGoOn);
  CHECK(fetcher.calls == 2);
  CHECK(state.status == Status::Offline);
  CHECK(state.error == FetchError::Network);
  CHECK(state.fetched == kNow);
  CHECK(state.directory.muds.size() == 1);
}

TEST_CASE("with no copy, a failed fetch is a failure") {
  test_support::TempDir dir;
  FakeFetcher           fetcher;
  fetcher.result    = {.kind  = FetchResult::Kind::Failed,
                       .error = FetchError::Certificate};
  const State state = load(dir / "muds-directory.json", &fetcher, kNow, kGoOn);
  CHECK(state.status == Status::Failed);
  CHECK(state.error == FetchError::Certificate);
  CHECK(state.directory.muds.empty());
}

TEST_CASE("a 404 is a directory not published yet, and drops the copy") {
  test_support::TempDir dir;
  const auto            cache = dir / "muds-directory.json";
  FakeFetcher           fetcher;
  fetcher.result = ok(kDoc);
  load(cache, &fetcher, kNow, kGoOn);

  fetcher.result    = {.kind = FetchResult::Kind::NotFound};
  const State state = load(cache, &fetcher, kNow + 25h, kGoOn);
  CHECK(state.status == Status::NotPublished);
  CHECK(state.directory.muds.empty());
  CHECK_FALSE(std::filesystem::exists(cache));
  // Not remembered: the next opening asks again.
  load(cache, &fetcher, kNow + 26h, kGoOn);
  CHECK(fetcher.calls == 3);
}

TEST_CASE("a document that is not a directory is not kept") {
  test_support::TempDir dir;
  const auto            cache = dir / "muds-directory.json";
  FakeFetcher           fetcher;
  fetcher.result = ok("<html>oops</html>");
  State state    = load(cache, &fetcher, kNow, kGoOn);
  CHECK(state.status == Status::Failed);
  CHECK(state.documentError == DocumentError::NotJson);
  CHECK_FALSE(std::filesystem::exists(cache));

  fetcher.result = ok(kDoc);
  load(cache, &fetcher, kNow, kGoOn);
  fetcher.result = ok(R"({"schema": 2, "muds": []})");
  state          = load(cache, &fetcher, kNow + 25h, kGoOn);
  CHECK(state.status == Status::Offline);
  CHECK(state.documentError == DocumentError::NewerSchema);
  CHECK(state.directory.muds.size() == 1);
}

TEST_CASE("a damaged copy is fetched again") {
  test_support::TempDir dir;
  const auto            cache = dir / "muds-directory.json";
  REQUIRE(config::writeFileAtomic(cache, "{\"fetched\": \"soon\"}"));
  FakeFetcher fetcher;
  fetcher.result    = ok(kDoc);
  const State state = load(cache, &fetcher, kNow, kGoOn);
  CHECK(fetcher.calls == 1);
  CHECK(state.status == Status::Current);
}

TEST_CASE("without a fetcher the directory is unavailable") {
  test_support::TempDir dir;
  const State state = load(dir / "muds-directory.json", nullptr, kNow, kGoOn);
  CHECK(state.status == Status::Unavailable);
}

TEST_CASE("the loader runs the load on a thread of its own") {
  test_support::TempDir dir;
  auto                  fetcher = std::make_shared<FakeFetcher>();
  fetcher->result               = ok(kDoc);
  std::mutex              m;
  std::condition_variable cv;
  std::optional<State>    got;
  {
    Loader loader(dir / "muds-directory.json", fetcher);
    loader.start([&](State s) {
      std::lock_guard lock(m);
      got = std::move(s);
      cv.notify_one();
    });
    std::unique_lock lock(m);
    REQUIRE(cv.wait_for(lock, 5s, [&] { return got.has_value(); }));
  }
  CHECK(got->status == Status::Current);
  CHECK(got->directory.muds.size() == 1);
}
