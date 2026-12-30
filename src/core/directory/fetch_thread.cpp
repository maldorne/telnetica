#include "core/directory/fetch_thread.hpp"

#include <utility>

namespace telnetica::directory {

  FetchThread::~FetchThread() {
    cancel_ = true;
    if (thread_.joinable())
      thread_.join();
  }

  bool FetchThread::start(Work work) {
    if (running_.exchange(true))
      return false;
    if (thread_.joinable())
      thread_.join();  // the last one, finished
    thread_ = std::thread([this, work = std::move(work)] {
      work(cancel_);
      running_ = false;
    });
    return true;
  }

}  // namespace telnetica::directory
