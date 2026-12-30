#include "testmud/tls_server.hpp"

#include <random>
#include <stdexcept>
#include <utility>

#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/redirect_error.hpp>
#include <boost/asio/ssl/stream.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <openssl/evp.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

#include "core/net/tls_transport.hpp"
#include "testmud/connection.hpp"

namespace testmud {

  namespace asio = boost::asio;
  namespace ssl  = asio::ssl;
  using asio::ip::tcp;

  namespace {

    // A fresh key and a self-signed certificate for it, put in `context`.
    // Returns the key's fingerprint.
    std::string makeCertificate(ssl::context &context) {
      EVP_PKEY *key = EVP_EC_gen("P-256");
      X509     *x   = X509_new();
      if (!key || !x)
        throw std::runtime_error("cannot make the test MUD's key");
      X509_set_version(x, 2);  // v3
      std::random_device random;
      ASN1_INTEGER_set_uint64(X509_get_serialNumber(x),
                              (static_cast<std::uint64_t>(random()) << 31) ^
                                  random());
      X509_gmtime_adj(X509_getm_notBefore(x), -24L * 60 * 60);
      X509_gmtime_adj(X509_getm_notAfter(x), 365L * 24 * 60 * 60);
      X509_set_pubkey(x, key);
      X509_NAME *name = X509_get_subject_name(x);
      X509_NAME_add_entry_by_txt(
          name, "CN", MBSTRING_UTF8,
          reinterpret_cast<const unsigned char *>("Telnetica test MUD"), -1, -1,
          0);
      X509_set_issuer_name(x, name);
      X509V3_CTX v3;
      X509V3_set_ctx(&v3, x, x, nullptr, nullptr, 0);
      if (X509_EXTENSION *san =
              X509V3_EXT_conf_nid(nullptr, &v3, NID_subject_alt_name,
                                  "DNS:localhost,IP:127.0.0.1")) {
        X509_add_ext(x, san, -1);
        X509_EXTENSION_free(san);
      }
      if (X509_sign(x, key, EVP_sha256()) == 0 ||
          SSL_CTX_use_certificate(context.native_handle(), x) != 1 ||
          SSL_CTX_use_PrivateKey(context.native_handle(), key) != 1)
        throw std::runtime_error("cannot make the test MUD's certificate");
      std::string fingerprint =
          telnetica::net::describeCertificate(x).fingerprint;
      X509_free(x);
      EVP_PKEY_free(key);
      return fingerprint;
    }

    asio::awaitable<void> serve(tcp::socket socket, ssl::context &context) {
      ssl::stream<tcp::socket>  stream(std::move(socket), context);
      boost::system::error_code ec;
      co_await stream.async_handshake(
          ssl::stream_base::server,
          asio::redirect_error(asio::use_awaitable, ec));
      if (ec)
        co_return;  // a client that gave up, or does not speak TLS
      co_await runConnection(makeStream(std::move(stream)));
    }

    asio::awaitable<void> acceptLoop(tcp::acceptor &acceptor,
                                     ssl::context  &context) {
      for (;;) {
        tcp::socket socket =
            co_await acceptor.async_accept(asio::use_awaitable);
        asio::co_spawn(acceptor.get_executor(),
                       serve(std::move(socket), context), asio::detached);
      }
    }

  }  // namespace

  TlsServer::TlsServer(asio::io_context &io, const asio::ip::address &address,
                       std::uint16_t port)
      : context_(ssl::context::tls_server),
        fingerprint_(makeCertificate(context_)),
        acceptor_(io, tcp::endpoint(address, port)) {
    SSL_CTX_set_min_proto_version(context_.native_handle(), TLS1_2_VERSION);
    asio::co_spawn(io, acceptLoop(acceptor_, context_), asio::detached);
  }

  std::uint16_t TlsServer::port() const {
    return acceptor_.local_endpoint().port();
  }

}  // namespace testmud
