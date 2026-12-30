#pragma once

#include <memory>

#include <boost/asio/awaitable.hpp>

#include "testmud/stream.hpp"

namespace testmud {

  // What a connection starts with: the scenario menu, or a login first (a
  // name, then a password asked with the echo turned off or left on) and
  // the menu after it.
  enum class Greeting {
    Menu,
    Login,
    LoginWithoutEcho
  };

  // Serves one client until it quits or disconnects.
  boost::asio::awaitable<void>
  runConnection(std::unique_ptr<Stream> stream,
                Greeting                greeting = Greeting::Menu);

}  // namespace testmud
