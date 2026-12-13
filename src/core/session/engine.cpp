#include "core/session/engine.hpp"

#include <cstdio>
#include <exception>

namespace telnetica {

  Engine::Engine()
      : work_(boost::asio::make_work_guard(io_)), thread_([this] {
          // A handler that throws must not take the engine down with it.
          for (;;) {
            try {
              io_.run();
              return;
            } catch (const std::exception &e) {
              std::fprintf(stderr, "telnetica engine: %s\n", e.what());
            }
          }
        }) {}

  Engine::~Engine() {
    work_.reset();
    io_.stop();
    thread_.join();
  }

  std::shared_ptr<Session>
  Engine::createSession(std::shared_ptr<SessionListener> listener) {
    return std::make_shared<Session>(io_, std::move(listener));
  }

}  // namespace telnetica
