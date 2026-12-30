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
                      NetworkError error) override {
      post([state, failure, error](Target &t) {
        t.onState(state, failure, error);
      });
    }

    void echoModeChanged(bool hidden) override {
      post([hidden](Target &t) { t.onEcho(hidden); });
    }

    void encodingChanged(std::string id) override {
      post([id = std::move(id)](Target &t) mutable {
        t.onEncodingChanged(std::move(id));
      });
    }

    void certificateNeedsTrust(net::CertificateInfo certificate) override {
      post([certificate = std::move(certificate)](Target &t) mutable {
        t.onCertificateNeedsTrust(std::move(certificate));
      });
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
