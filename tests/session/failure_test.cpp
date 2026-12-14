#include <doctest/doctest.h>

#include <boost/asio/error.hpp>

#include "core/session/session.hpp"

using telnetica::Failure;
using telnetica::failureFor;
namespace e = boost::asio::error;

TEST_CASE("network errors map to the failures the interface words") {
  CHECK(failureFor(e::connection_refused) == Failure::Refused);
  CHECK(failureFor(e::timed_out) == Failure::TimedOut);
  CHECK(failureFor(e::host_unreachable) == Failure::HostUnreachable);
  CHECK(failureFor(e::network_unreachable) == Failure::NetworkUnreachable);
  CHECK(failureFor(e::network_down) == Failure::NetworkUnreachable);
  CHECK(failureFor(e::host_not_found) == Failure::HostNotFound);
  CHECK(failureFor(e::host_not_found_try_again) == Failure::HostNotFound);
  CHECK(failureFor(e::eof) == Failure::ClosedByServer);
  CHECK(failureFor(e::not_connected) == Failure::ClosedByServer);
  CHECK(failureFor(e::connection_reset) == Failure::Reset);
  CHECK(failureFor(e::connection_aborted) == Failure::Reset);
  CHECK(failureFor(e::broken_pipe) == Failure::Reset);
  CHECK(failureFor(e::no_buffer_space) == Failure::Other);
}
