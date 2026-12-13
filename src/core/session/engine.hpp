#pragma once

#include <memory>
#include <thread>

#include <boost/asio/executor_work_guard.hpp>
#include <boost/asio/io_context.hpp>

#include "core/session/session.hpp"

namespace telnetica {

  // The engine thread. Networking and text processing run here; nothing on
  // it ever waits for the UI. Sessions must be disconnected and released
  // before the engine is destroyed.
  class Engine {
  public:
    Engine();
    ~Engine();
    Engine(const Engine &)            = delete;
    Engine &operator=(const Engine &) = delete;

    std::shared_ptr<Session>
    createSession(std::shared_ptr<SessionListener> listener);

  private:
    boost::asio::io_context io_;
    boost::asio::executor_work_guard<boost::asio::io_context::executor_type>
                work_;
    std::thread thread_;
  };

}  // namespace telnetica
