// The system's trusted roots, added to an OpenSSL context. On macOS and
// Windows OpenSSL knows nothing of the system's store, so its roots are
// copied in once, when TLS is first used; on Linux OpenSSL's default
// locations are the system's store.
#ifdef _WIN32
// Before OpenSSL: its headers undo the names wincrypt.h defines. windows.h
// first: wincrypt.h needs its types (two blocks, so the order is kept).
#include <windows.h>

#include <wincrypt.h>
#endif

#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#endif

#include "core/net/tls_transport.hpp"

#include <openssl/ssl.h>
#include <openssl/x509.h>

namespace telnetica::net {

  namespace {

    // Adds one DER-encoded certificate; false when it cannot be parsed.
    [[maybe_unused]] bool addDer(X509_STORE *store, const unsigned char *der,
                                 long size) {
      X509 *certificate = d2i_X509(nullptr, &der, size);
      if (!certificate)
        return false;
      // A duplicate is not an error worth stopping for.
      X509_STORE_add_cert(store, certificate);
      X509_free(certificate);
      return true;
    }

  }  // namespace

  int loadSystemTrust(SSL_CTX *context) {
    // SSL_CERT_FILE and SSL_CERT_DIR, and on Linux the system's bundle.
    SSL_CTX_set_default_verify_paths(context);
    int                          added = 0;
    [[maybe_unused]] X509_STORE *store = SSL_CTX_get_cert_store(context);
#ifdef __APPLE__
    // The roots macOS ships. Roots a user or administrator added to a
    // keychain are not included: such servers go through trust on first
    // use.
    CFArrayRef anchors = nullptr;
    if (SecTrustCopyAnchorCertificates(&anchors) == errSecSuccess && anchors) {
      const CFIndex count = CFArrayGetCount(anchors);
      for (CFIndex i = 0; i < count; ++i) {
        auto certificate = static_cast<SecCertificateRef>(
            const_cast<void *>(CFArrayGetValueAtIndex(anchors, i)));
        CFDataRef data = SecCertificateCopyData(certificate);
        if (!data)
          continue;
        if (addDer(store, CFDataGetBytePtr(data), CFDataGetLength(data)))
          ++added;
        CFRelease(data);
      }
      CFRelease(anchors);
    }
#elif defined(_WIN32)
    // The current user's view of the trusted roots (the machine's and the
    // user's own).
    if (HCERTSTORE roots = CertOpenSystemStoreW(0, L"ROOT")) {
      PCCERT_CONTEXT certificate = nullptr;
      while ((certificate = CertEnumCertificatesInStore(roots, certificate)))
        if (addDer(store, certificate->pbCertEncoded,
                   static_cast<long>(certificate->cbCertEncoded)))
          ++added;
      CertCloseStore(roots, 0);
    }
#endif
    return added;
  }

}  // namespace telnetica::net
