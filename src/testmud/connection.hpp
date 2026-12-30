#pragma once

#include <memory>

#include <boost/asio/awaitable.hpp>

#include "testmud/stream.hpp"

namespace testmud {

  // Serves one client until it quits or disconnects.
  boost::asio::awaitable<void> runConnection(std::unique_ptr<Stream> stream);

}  // namespace testmud
