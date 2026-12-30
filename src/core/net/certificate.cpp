#include "core/net/certificate.hpp"

#include "core/text/fold.hpp"

namespace telnetica::net {

  std::string colonHex(std::span<const std::uint8_t> bytes) {
    static constexpr char kDigits[] = "0123456789ABCDEF";
    std::string           out;
    out.reserve(bytes.size() * 3);
    for (const auto b : bytes) {
      if (!out.empty())
        out += ':';
      out += kDigits[b >> 4];
      out += kDigits[b & 0x0F];
    }
    return out;
  }

  TrustDecision decideTrust(const CertificateInfo          &certificate,
                            std::optional<std::string_view> pinned) {
    if (certificate.verified())
      return TrustDecision::Accept;
    if (!pinned)
      return TrustDecision::Ask;
    return lowerAscii(*pinned) == lowerAscii(certificate.fingerprint)
               ? TrustDecision::Accept
               : TrustDecision::Changed;
  }

}  // namespace telnetica::net
