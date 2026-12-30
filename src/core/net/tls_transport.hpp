#pragma once

#include <memory>

#include <boost/asio/io_context.hpp>

#include "core/net/transport.hpp"

// TLS 1.2 or later over OpenSSL 3, only in builds with the `tls` option
// (TELNETICA_TLS defined).

typedef struct ssl_ctx_st SSL_CTX;  // NOLINT: OpenSSL's own declaration
typedef struct x509_st    X509;     // NOLINT

namespace telnetica::net {

  // Telnet inside TLS: SNI and the host name checked against the
  // certificate; the chain verified against the system's trusted
  // authorities. A certificate that does not verify still completes the
  // connection: certificate() lists its problems, and the session decides
  // (trust on first use) before anything is read or sent.
  std::shared_ptr<Transport> makeTlsTransport(boost::asio::io_context &io);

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
