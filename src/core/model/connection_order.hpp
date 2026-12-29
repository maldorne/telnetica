#pragma once

#include <deque>
#include <optional>
#include <utility>

namespace telnetica {

  // Which connection the session's events are about. A connection is asked
  // for at once but starts on the engine thread, and the events of the one
  // before can still arrive in between: they must be worded with the old
  // host. Every request starts in order, each with one Connecting event.
  template <typename Request>
  class ConnectionOrder {
  public:
    void requested(Request request) {
      pending_.push_back(std::move(request));
    }

    // On a Connecting event: the oldest request is the one now running.
    void started() {
      if (pending_.empty())
        return;
      current_ = std::move(pending_.front());
      pending_.pop_front();
    }

    // Whether another connection was asked for after the current one: its
    // end then comes from being replaced.
    bool replaced() const {
      return !pending_.empty();
    }

    // The connection the latest events are about; none before the first.
    const Request *current() const {
      return current_ ? &*current_ : nullptr;
    }

  private:
    std::deque<Request>    pending_;
    std::optional<Request> current_;
  };

}  // namespace telnetica
