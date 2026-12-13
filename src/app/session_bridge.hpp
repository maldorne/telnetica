#pragma once

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <wx/app.h>

#include "core/session/session.hpp"

namespace telnetica::app {

  // Receives session events on the engine thread and replays them on the
  // UI thread. Events that arrive after the target is gone (`alive`
  // expired) are dropped.
  template <typename Target>
  class SessionBridge final : public SessionListener {
  public:
    SessionBridge(Target *target, std::weak_ptr<void> alive)
        : target_(target), alive_(std::move(alive)) {}

    void linesAppended(std::vector<StyledLine> lines) override {
      post([lines = std::move(lines)](Target &t) mutable {
        t.onLines(std::move(lines));
      });
    }

    void partialLineChanged(StyledLine line) override {
      post([line = std::move(line)](Target &t) mutable {
        t.onPartial(std::move(line));
      });
    }

    void stateChanged(SessionState state, Failure failure,
                      std::string detail) override {
      post([state, failure, detail = std::move(detail)](Target &t) {
        t.onState(state, failure, detail);
      });
    }

    void echoModeChanged(bool hidden) override {
      post([hidden](Target &t) { t.onEcho(hidden); });
    }

  private:
    template <typename F>
    void post(F f) {
      wxTheApp->CallAfter(
          [target = target_, alive = alive_, f = std::move(f)]() mutable {
            if (!alive.expired())
              f(*target);
          });
    }

    Target             *target_;
    std::weak_ptr<void> alive_;
  };

}  // namespace telnetica::app
