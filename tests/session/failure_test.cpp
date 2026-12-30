#include <doctest/doctest.h>

#include <boost/asio/error.hpp>
#include <boost/beast/websocket/error.hpp>

#include "core/session/session.hpp"

using telnetica::Failure;
using telnetica::failureFor;
using telnetica::NetworkError;
using telnetica::networkErrorFor;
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

TEST_CASE("only the system's error numbers are meant for the user") {
  const boost::system::error_code refused = e::connection_refused;
  CHECK(networkErrorFor(refused) == NetworkError{.code = refused.value(), .system = true});
  CHECK_FALSE(networkErrorFor(e::eof).system);
#if defined(_WIN32)
  // Winsock's WSAHOST_NOT_FOUND: a system number there, unlike the netdb
  // codes POSIX resolvers give.
  CHECK(networkErrorFor(e::host_not_found).system);
#else
  CHECK_FALSE(networkErrorFor(e::host_not_found).system);
#endif
  CHECK_FALSE(networkErrorFor(e::already_open).system);
  CHECK(networkErrorFor({}) == NetworkError{});
}

TEST_CASE("a WebSocket close frame means the server closed the connection") {
  CHECK(failureFor(boost::beast::websocket::error::closed) ==
        Failure::ClosedByServer);
}

TEST_CASE("WebSocket handshake errors map to their failures") {
  using telnetica::upgradeFailureFor;
  using telnetica::net::UpgradeError;
  using telnetica::net::upgradeErrorFor;
  CHECK(upgradeErrorFor(404) == UpgradeError::NotFound);
  CHECK(upgradeErrorFor(410) == UpgradeError::NotFound);
  CHECK(upgradeErrorFor(403) == UpgradeError::Forbidden);
  CHECK(upgradeErrorFor(401) == UpgradeError::Forbidden);
  CHECK(upgradeErrorFor(200) == UpgradeError::NotWebSocket);
  CHECK(upgradeErrorFor(500) == UpgradeError::NotWebSocket);
  CHECK(upgradeFailureFor(UpgradeError::NotFound) ==
        Failure::WebSocketNotFound);
  CHECK(upgradeFailureFor(UpgradeError::Forbidden) ==
        Failure::WebSocketForbidden);
  CHECK(upgradeFailureFor(UpgradeError::NotWebSocket) == Failure::NotWebSocket);
  // Network errors on the way stay network errors.
  CHECK(upgradeFailureFor(e::connection_reset) == Failure::Reset);
  CHECK_FALSE(networkErrorFor(UpgradeError::NotFound).system);
}

#ifdef TELNETICA_TLS
#include <boost/asio/ssl/error.hpp>

TEST_CASE(
    "a TLS connection dropped without a goodbye was closed by the server") {
  CHECK(failureFor(boost::asio::ssl::error::stream_truncated) ==
        Failure::ClosedByServer);
}
#endif
