#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <thread>

#include "core/directory/directory.hpp"
#include "core/directory/fetch.hpp"

namespace telnetica::directory {

  // A copy fetched less than this long ago is used without asking again.
  inline constexpr std::chrono::hours kRefetchAfter{24};

  enum class Status : std::uint8_t {
    Current,       // fetched now, or a copy from the last day
    NotPublished,  // nothing at the address yet (404)
    Offline,       // could not update: the last copy fetched is shown
    Failed,        // could not get it, and there is no copy
    Unavailable,   // this build cannot fetch it (no TLS)
  };

  struct State {
    Status    status = Status::Failed;
    Directory directory{};
    // When the copy shown was fetched (Current and Offline).
    std::optional<std::chrono::system_clock::time_point> fetched{};
    // Why it could not be updated (Offline and Failed): the fetch failed,
    // or what it got was not a directory.
    FetchError                   error = FetchError::None;
    std::optional<DocumentError> documentError{};
  };

  // The directory as the browser shows it at `now`: the copy in `cacheFile`
  // when it was fetched less than a day ago; else fetched with `fetcher`
  // (null: Unavailable) and, when it is a directory, saved in `cacheFile`
  // with the time. A 404 removes the copy (the directory was taken down).
  // Blocking.
  State load(const std::filesystem::path &cacheFile, Fetcher *fetcher,
             std::chrono::system_clock::time_point now,
             const std::atomic<bool>              &cancel);

  // Runs `load` on a thread of its own. Destroying it cancels the fetch
  // and waits for the thread.
  class Loader {
  public:
    Loader(std::filesystem::path cacheFile, std::shared_ptr<Fetcher> fetcher);
    ~Loader();
    Loader(const Loader &)            = delete;
    Loader &operator=(const Loader &) = delete;

    // `done` is called on the loader's thread with the result. Ignored
    // while a load is running.
    void start(std::function<void(State)> done);

  private:
    std::filesystem::path    cacheFile_;
    std::shared_ptr<Fetcher> fetcher_;
    std::atomic<bool>        cancel_{false};
    std::atomic<bool>        running_{false};
    std::thread              thread_;
  };

}  // namespace telnetica::directory
