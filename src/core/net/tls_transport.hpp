#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ssl/context.hpp>
#include <boost/asio/ssl/stream.hpp>

#include "core/net/transport.hpp"

// TLS 1.2 or later over OpenSSL 3, only in builds with the `tls` option
// (TELNETICA_TLS defined).

typedef struct ssl_ctx_st SSL_CTX;  // NOLINT: OpenSSL's own declaration
typedef struct ssl_st     SSL;      // NOLINT
typedef struct x509_st    X509;     // NOLINT

namespace telnetica::net {

  // Telnet inside TLS: SNI and the host name checked against the
  // certificate; the chain verified against the system's trusted
  // authorities. A certificate that does not verify still completes the
  // connection: certificate() lists its problems, and the session decides
  // (trust on first use) before anything is read or sent.
  std::shared_ptr<Transport> makeTlsTransport(boost::asio::io_context &io);

  // The context every client connection uses: TLS 1.2 or later, the
  // system's trusted roots loaded the first time it is asked for.
  boost::asio::ssl::context &clientTlsContext();

  // The client side of the TLS handshake, shared by TLS and wss. Problems
  // are noted, never enforced: the handshake completes, and the session
  // decides (trust on first use) before anything is read or sent.
  class TlsVerifier {
  public:
    // SNI and the host name check (an IP address is checked against the
    // certificate's addresses and never sent as SNI, RFC 6066), and a
    // verification callback that notes each problem. The verifier must
    // outlive the handshake.
    void prepare(boost::asio::ssl::stream<boost::asio::ip::tcp::socket> &stream,
                 const std::string                                      &host);
    // After a handshake that succeeded: the server's certificate for
    // host:port, with the problems noted; nothing when the server sent none
    // (anonymous TLS, refused as there is nothing to verify or pin).
    std::optional<CertificateInfo> finish(SSL *ssl, const std::string &host,
                                          std::uint16_t port) const;

  private:
    std::vector<CertificateProblem> problems_;
  };

  // Adds the operating system's trusted root certificates to `context`:
  // the macOS system roots (Security framework), the Windows ROOT store, or
  // OpenSSL's default locations (Linux, and SSL_CERT_FILE / SSL_CERT_DIR
  // everywhere). Returns how many certificates were added from the
  // system's own store (0 on Linux, where OpenSSL reads them as needed).
  int loadSystemTrust(SSL_CTX *context);

  // The fields of `certificate` the user is shown, and its key's
  // fingerprint. `problems` are left empty.
  CertificateInfo describeCertificate(X509 *certificate);

}  // namespace telnetica::net
