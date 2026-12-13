#include <doctest/doctest.h>

#include "telnet/protocol.hpp"

TEST_CASE("telnet codes follow RFC 854") {
  CHECK(telnet::cmd::Iac == 255);
  CHECK(telnet::cmd::Ga == 249);
  CHECK(telnet::cmd::Eor == 239);
  CHECK(telnet::opt::Echo == 1);
}
