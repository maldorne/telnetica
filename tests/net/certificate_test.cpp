#include <doctest/doctest.h>

#include <array>
#include <cstdint>
#include <string_view>

#include "core/net/certificate.hpp"
#include "core/net/transport_kind.hpp"

using namespace telnetica::net;

namespace {

  CertificateInfo selfSigned(std::string fingerprint) {
    CertificateInfo c;
    c.host        = "mud.example.org";
    c.port        = 4443;
    c.fingerprint = std::move(fingerprint);
    c.problems    = {CertificateProblem::SelfSigned};
    return c;
  }

}  // namespace

TEST_CASE("fingerprints are upper-case hex pairs joined by colons") {
  const std::array<std::uint8_t, 4> bytes{0x00, 0x0f, 0xa5, 0xff};
  CHECK(colonHex(bytes) == "00:0F:A5:FF");
  CHECK(colonHex({}) == "");
}

TEST_CASE("a certificate the system verifies is accepted whatever is pinned") {
  CertificateInfo verified;
  verified.fingerprint = "AA:BB";
  CHECK(decideTrust(verified, std::nullopt) == TrustDecision::Accept);
  CHECK(decideTrust(verified, std::string_view("CC:DD")) ==
        TrustDecision::Accept);
}

TEST_CASE("an unverified certificate asks first, then must match its pin") {
  const auto c = selfSigned("AA:BB");
  CHECK(decideTrust(c, std::nullopt) == TrustDecision::Ask);
  CHECK(decideTrust(c, std::string_view("AA:BB")) == TrustDecision::Accept);
  CHECK(decideTrust(c, std::string_view("aa:bb")) == TrustDecision::Accept);
  CHECK(decideTrust(c, std::string_view("AA:BC")) == TrustDecision::Changed);
}

TEST_CASE("transports have a saved word") {
  using telnetica::TransportKind;
  CHECK(telnetica::transportId(TransportKind::Telnet) == "telnet");
  CHECK(telnetica::transportId(TransportKind::Tls) == "tls");
  CHECK(telnetica::transportFromId("TLS") == TransportKind::Tls);
  CHECK(telnetica::transportFromId("telnet") == TransportKind::Telnet);
  CHECK_FALSE(telnetica::transportFromId("quic"));
}
