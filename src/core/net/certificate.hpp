#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace telnetica::net {

  // Why a server's certificate did not verify against the system's trusted
  // authorities. The UI puts each into words.
  enum class CertificateProblem : std::uint8_t {
    SelfSigned,     // signed by itself, or by a root nobody trusts
    UnknownIssuer,  // its issuer is not among the trusted authorities
    NameMismatch,   // issued for another name than the host connected to
    Expired,
    NotYetValid,
    Other  // any other verification error
  };

  // A server's certificate as a TLS connection found it.
  struct CertificateInfo {
    std::string   host;
    std::uint16_t port = 0;
    // SHA-256 of the server's public key (SubjectPublicKeyInfo), as
    // upper-case hex pairs joined by colons. What a pin keeps: a renewed
    // certificate with the same key still matches.
    std::string fingerprint;
    std::string subject;     // common name, may be empty
    std::string issuer;      // common name, may be empty
    std::string validFrom;   // YYYY-MM-DD, UTC
    std::string validUntil;  // YYYY-MM-DD, UTC
    // Empty when the system's trusted authorities vouch for it.
    std::vector<CertificateProblem> problems;

    bool verified() const {
      return problems.empty();
    }
    bool operator==(const CertificateInfo &) const = default;
  };

  // "AB:CD:…" for the bytes.
  std::string colonHex(std::span<const std::uint8_t> bytes);

  // What to do with a certificate, given the fingerprint pinned for its
  // server, if any (trust on first use).
  enum class TrustDecision : std::uint8_t {
    Accept,  // verified by the system, or the pinned key
    Ask,     // not verified and never seen: the user decides
    Changed  // not verified, and not the key pinned: refused
  };

  // A certificate the system's authorities verify is accepted whatever is
  // pinned; pins are only for those it does not.
  TrustDecision decideTrust(const CertificateInfo          &certificate,
                            std::optional<std::string_view> pinned);

}  // namespace telnetica::net
