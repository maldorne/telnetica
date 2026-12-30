#include <doctest/doctest.h>

#include "core/session/session.hpp"
#include "telnet/protocol.hpp"

using telnet::Side;
namespace opt = telnet::opt;

TEST_CASE("the client accepts NAWS, TTYPE, CHARSET, EOR and MCCP") {
  const auto p = telnetica::clientPolicy();
  CHECK(p.local[opt::WindowSize]);
  CHECK(p.local[opt::TerminalType]);
  CHECK(p.local[opt::Charset]);
  CHECK(p.remote[opt::Charset]);
  CHECK(p.remote[opt::EndOfRecord]);
  CHECK(p.remote[opt::Echo]);
  CHECK(p.local[opt::SuppressGoAhead]);
  CHECK(p.remote[opt::SuppressGoAhead]);
  CHECK_FALSE(p.remote[opt::WindowSize]);
  CHECK_FALSE(p.local[opt::Echo]);
  CHECK_FALSE(p.local[opt::Gmcp]);
  CHECK(p.remote[opt::Mccp2]);
  CHECK(p.remote[opt::Mccp3]);
  CHECK_FALSE(p.local[opt::Mccp2]);
  CHECK_FALSE(p.local[opt::Mccp3]);
}

TEST_CASE("the MTTS bitmask says what the client can do") {
  using telnetica::mttsBitmask;
  // ANSI, 256 colours and truecolour always.
  CHECK(mttsBitmask(false, false, false) == 1 + 8 + 256);
  CHECK(mttsBitmask(true, false, false) == 1 + 4 + 8 + 256);
  CHECK(mttsBitmask(false, true, false) == 1 + 8 + 64 + 256);
  CHECK(mttsBitmask(false, false, true) == 1 + 8 + 256 + 2048);
}

TEST_CASE("the terminal type names follow the MTTS cycle") {
  using telnetica::terminalTypeName;
  CHECK(terminalTypeName(0, 269) == "TELNETICA");
  CHECK(terminalTypeName(1, 269) == "XTERM-TRUECOLOR");
  CHECK(terminalTypeName(2, 269) == "MTTS 269");
  CHECK(terminalTypeName(3, 265) == "MTTS 265");
}
