#include <doctest/doctest.h>

#include <set>

#include "telnet/options.hpp"
#include "telnet/protocol.hpp"

TEST_CASE("every option constant has a name and a specification") {
  for (const std::uint8_t code :
       {telnet::opt::Binary, telnet::opt::Echo, telnet::opt::SuppressGoAhead,
        telnet::opt::TerminalType, telnet::opt::EndOfRecord, telnet::opt::WindowSize,
        telnet::opt::NewEnviron, telnet::opt::Charset, telnet::opt::Msdp, telnet::opt::Mssp,
        telnet::opt::Mccp2, telnet::opt::Mccp3, telnet::opt::Gmcp}) {
    CAPTURE(int(code));
    const auto *info = telnet::findOption(code);
    REQUIRE(info);
    CHECK_FALSE(info->name.empty());
    CHECK(info->spec.starts_with("https://"));
  }
}

TEST_CASE("known options are listed once, in code order") {
  std::set<int> seen;
  int           last = -1;
  for (const auto &o : telnet::knownOptions()) {
    CHECK(seen.insert(o.code).second);
    CHECK(int(o.code) > last);
    last = o.code;
  }
  CHECK(telnet::findOption(200) == nullptr);
}
