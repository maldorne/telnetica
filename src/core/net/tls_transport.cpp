#include "core/net/tls_transport.hpp"

#include <algorithm>
#include <array>
#include <ctime>
#include <format>
#include <string>
#include <utility>
#include <vector>

#include <boost/asio/connect.hpp>
#include <boost/asio/ip/address.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ssl.hpp>
#include <boost/asio/write.hpp>
#include <openssl/evp.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

#include "core/log/debug_log.hpp"

namespace telnetica::net {

  namespace asio = boost::asio;
  namespace ssl  = asio::ssl;
  using tcp      = asio::ip::tcp;
  using boost::system::error_code;

  namespace {

    CertificateProblem problemFor(int error) {
      switch (error) {
      case X509_V_ERR_DEPTH_ZERO_SELF_SIGNED_CERT:
      case X509_V_ERR_SELF_SIGNED_CERT_IN_CHAIN:
        return CertificateProblem::SelfSigned;
      case X509_V_ERR_UNABLE_TO_GET_ISSUER_CERT:
      case X509_V_ERR_UNABLE_TO_GET_ISSUER_CERT_LOCALLY:
      case X509_V_ERR_UNABLE_TO_VERIFY_LEAF_SIGNATURE:
        return CertificateProblem::UnknownIssuer;
      case X509_V_ERR_HOSTNAME_MISMATCH:
      case X509_V_ERR_IP_ADDRESS_MISMATCH:
        return CertificateProblem::NameMismatch;
      case X509_V_ERR_CERT_HAS_EXPIRED:
        return CertificateProblem::Expired;
      case X509_V_ERR_CERT_NOT_YET_VALID:
        return CertificateProblem::NotYetValid;
      default:
        return CertificateProblem::Other;
      }
    }

    std::string commonName(const X509_NAME *name) {
      if (!name)
        return {};
      const int at = X509_NAME_get_index_by_NID(name, NID_commonName, -1);
      if (at < 0)
        return {};
      const ASN1_STRING *data =
          X509_NAME_ENTRY_get_data(X509_NAME_get_entry(name, at));
      unsigned char *utf8 = nullptr;
      const int      n    = ASN1_STRING_to_UTF8(&utf8, data);
      if (n < 0)
        return {};
      std::string out(reinterpret_cast<const char *>(utf8),
                      static_cast<std::size_t>(n));
      OPENSSL_free(utf8);
      return out;
    }

    std::string dateOf(const ASN1_TIME *time) {
      std::tm tm{};
      if (!time || ASN1_TIME_to_tm(time, &tm) != 1)
        return {};
      return std::format("{:04}-{:02}-{:02}", tm.tm_year + 1900, tm.tm_mon + 1,
                         tm.tm_mday);
    }

    class TlsTransport final
        : public Transport,
          public std::enable_shared_from_this<TlsTransport> {
    public:
      explicit TlsTransport(asio::io_context &io)
          : resolver_(io), stream_(io, clientTlsContext()) {}

      void asyncConnect(std::string host, std::uint16_t port,
                        ConnectHandler handler) override {
        host_ = std::move(host);
        port_ = port;
        resolver_.async_resolve(
            host_, std::to_string(port),
            [self = shared_from_this(), handler = std::move(handler)](
                const error_code &ec, tcp::resolver::results_type results) {
              if (ec) {
                handler(ec, ConnectStep::Resolve);
                return;
              }
              asio::async_connect(
                  self->stream_.lowest_layer(), results,
                  [self, handler](const error_code &ec, const tcp::endpoint &) {
                    if (ec) {
                      handler(ec, ConnectStep::Connect);
                      return;
                    }
                    self->handshake(handler);
                  });
            });
      }

      void asyncRead(asio::mutable_buffer buffer, IoHandler handler) override {
        stream_.async_read_some(
            buffer,
            [self = shared_from_this(), handler = std::move(handler)](
                const error_code &ec, std::size_t n) { handler(ec, n); });
      }

      void asyncWrite(asio::const_buffer buffer, IoHandler handler) override {
        asio::async_write(
            stream_, buffer,
            [self = shared_from_this(), handler = std::move(handler)](
                const error_code &ec, std::size_t n) { handler(ec, n); });
      }

      // No close_notify: the connection is dropped, as a telnet one is.
      void close() override {
        error_code ec;
        resolver_.cancel();
        stream_.lowest_layer().close(ec);
      }

      const CertificateInfo *certificate() const override {
        return certificate_ ? &*certificate_ : nullptr;
      }

    private:
      void handshake(const ConnectHandler &handler) {
        verifier_.prepare(stream_, host_);
        stream_.async_handshake(
            ssl::stream_base::client,
            [self = shared_from_this(), handler](const error_code &ec) {
              if (ec) {
                handler(ec, ConnectStep::Handshake);
                return;
              }
              self->certificate_ = self->verifier_.finish(
                  self->stream_.native_handle(), self->host_, self->port_);
              if (!self->certificate_) {
                handler(
                    asio::error::make_error_code(asio::error::no_permission),
                    ConnectStep::Handshake);
                return;
              }
              handler({}, ConnectStep::Done);
            });
      }

      tcp::resolver                  resolver_;
      ssl::stream<tcp::socket>       stream_;
      std::string                    host_;
      std::uint16_t                  port_ = 0;
      TlsVerifier                    verifier_;
      std::optional<CertificateInfo> certificate_;
    };

  }  // namespace

  std::shared_ptr<Transport> makeTlsTransport(asio::io_context &io) {
    return std::make_shared<TlsTransport>(io);
  }

  // One client context for every connection: the system's roots are loaded
  // once, the first time TLS is used.
  ssl::context &clientTlsContext() {
    static ssl::context context = [] {
      ssl::context c(ssl::context::tls_client);
      SSL_CTX_set_min_proto_version(c.native_handle(), TLS1_2_VERSION);
      c.set_options(ssl::context::default_workarounds |
                    ssl::context::no_compression);
      const int added = loadSystemTrust(c.native_handle());
      log::write("tls", "trusted roots loaded (" + std::to_string(added) +
                            " from the system store)");
      return c;
    }();
    return context;
  }

  void TlsVerifier::prepare(ssl::stream<tcp::socket> &stream,
                            const std::string        &host) {
    problems_.clear();
    SSL       *ssl = stream.native_handle();
    error_code ipError;
    asio::ip::make_address(host, ipError);
    X509_VERIFY_PARAM *param = SSL_get0_param(ssl);
    X509_VERIFY_PARAM_set_hostflags(param,
                                    X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS);
    if (!ipError) {
      X509_VERIFY_PARAM_set1_ip_asc(param, host.c_str());
    } else {
      SSL_set_tlsext_host_name(ssl, host.c_str());
      X509_VERIFY_PARAM_set1_host(param, host.c_str(), 0);
    }
    stream.set_verify_mode(ssl::verify_peer);
    stream.set_verify_callback(
        [this](bool preverified, ssl::verify_context &context) {
          if (!preverified) {
            const auto problem =
                problemFor(X509_STORE_CTX_get_error(context.native_handle()));
            if (std::ranges::find(problems_, problem) == problems_.end())
              problems_.push_back(problem);
          }
          return true;
        });
  }

  std::optional<CertificateInfo> TlsVerifier::finish(SSL               *ssl,
                                                     const std::string &host,
                                                     std::uint16_t port) const {
    X509 *peer = SSL_get1_peer_certificate(ssl);
    if (!peer)
      return std::nullopt;
    CertificateInfo info = describeCertificate(peer);
    X509_free(peer);
    info.host     = host;
    info.port     = port;
    info.problems = problems_;
    if (info.problems.empty() && SSL_get_verify_result(ssl) != X509_V_OK)
      info.problems.push_back(CertificateProblem::Other);
    const char *version = SSL_get_version(ssl);
    const char *cipher  = SSL_get_cipher_name(ssl);
    log::write("tls", std::string("handshake done: ") +
                          (version ? version : "?") + ", " +
                          (cipher ? cipher : "?"));
    return info;
  }

  CertificateInfo describeCertificate(X509 *certificate) {
    CertificateInfo info;
    info.subject    = commonName(X509_get_subject_name(certificate));
    info.issuer     = commonName(X509_get_issuer_name(certificate));
    info.validFrom  = dateOf(X509_get0_notBefore(certificate));
    info.validUntil = dateOf(X509_get0_notAfter(certificate));
    // The whole SubjectPublicKeyInfo, as HPKP and `openssl pkey -pubout |
    // openssl dgst -sha256` hash it.
    unsigned char *der    = nullptr;
    const int      length = i2d_PUBKEY(X509_get0_pubkey(certificate), &der);
    if (length > 0) {
      std::array<std::uint8_t, EVP_MAX_MD_SIZE> digest{};
      unsigned int                              size = 0;
      if (EVP_Digest(der, static_cast<std::size_t>(length), digest.data(),
                     &size, EVP_sha256(), nullptr) == 1)
        info.fingerprint = colonHex(std::span(digest.data(), size));
      OPENSSL_free(der);
    }
    return info;
  }

}  // namespace telnetica::net
