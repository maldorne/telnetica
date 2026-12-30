#pragma once

#include <atomic>
#include <functional>
#include <thread>

namespace telnetica::directory {

  // Runs one fetch at a time on a thread of its own (the directory, the
  // update check). Destroying it sets the cancel flag the work is given and
  // waits for the thread.
  class FetchThread {
  public:
    using Work = std::function<void(const std::atomic<bool> &cancel)>;

    FetchThread() = default;
    ~FetchThread();
    FetchThread(const FetchThread &)            = delete;
    FetchThread &operator=(const FetchThread &) = delete;

    // False, and `work` is dropped, while the last one is still running.
    bool start(Work work);

  private:
    std::atomic<bool> cancel_{false};
    std::atomic<bool> running_{false};
    std::thread       thread_;
  };

}  // namespace telnetica::directory
