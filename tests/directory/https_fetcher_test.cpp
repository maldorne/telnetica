// The directory's HTTPS fetch against a local server with a certificate of
// its own: never the real network.
#ifdef TELNETICA_TLS

#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>

#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/redirect_error.hpp>
#include <boost/asio/ssl.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509v3.h>

#include "core/directory/fetch.hpp"

namespace asio  = boost::asio;
namespace ssl   = asio::ssl;
namespace beast = boost::beast;
namespace http  = beast::http;
using tcp       = asio::ip::tcp;
using namespace telnetica::directory;
using namespace std::chrono_literals;

namespace {

  // A key and a certificate signed by itself for `san`, put in `context`;
  // returns the certificate as PEM.
  std::string makeCertificate(ssl::context &context, const char *san) {
    EVP_PKEY *key = EVP_EC_gen("P-256");
    X509     *x   = X509_new();
    REQUIRE(key);
    REQUIRE(x);
    X509_set_version(x, 2);
    std::random_device random;
    ASN1_INTEGER_set_uint64(X509_get_serialNumber(x), random());
    X509_gmtime_adj(X509_getm_notBefore(x), -60);
    X509_gmtime_adj(X509_getm_notAfter(x), 24L * 60 * 60);
    X509_set_pubkey(x, key);
    X509_NAME *name = X509_get_subject_name(x);
    X509_NAME_add_entry_by_txt(
        name, "CN", MBSTRING_UTF8,
        reinterpret_cast<const unsigned char *>("directory test"), -1, -1, 0);
    X509_set_issuer_name(x, name);
    X509V3_CTX v3;
    X509V3_set_ctx(&v3, x, x, nullptr, nullptr, 0);
    X509_EXTENSION *ext =
        X509V3_EXT_conf_nid(nullptr, &v3, NID_subject_alt_name, san);
    X509_add_ext(x, ext, -1);
    X509_EXTENSION_free(ext);
    // A CA, so it can be trusted as one.
    ext = X509V3_EXT_conf_nid(nullptr, &v3, NID_basic_constraints,
                              "critical,CA:TRUE");
    X509_add_ext(x, ext, -1);
    X509_EXTENSION_free(ext);
    REQUIRE(X509_sign(x, key, EVP_sha256()) != 0);
    REQUIRE(SSL_CTX_use_certificate(context.native_handle(), x) == 1);
    REQUIRE(SSL_CTX_use_PrivateKey(context.native_handle(), key) == 1);
    BIO *bio = BIO_new(BIO_s_mem());
    PEM_write_bio_X509(bio, x);
    char       *data = nullptr;
    const long  n    = BIO_get_mem_data(bio, &data);
    std::string pem(data, static_cast<std::size_t>(n));
    BIO_free(bio);
    X509_free(x);
    EVP_PKEY_free(key);
    return pem;
  }

  // HTTPS on 127.0.0.1, on a thread of its own, answering by path.
  class Server {
  public:
    explicit Server(const char *san = "IP:127.0.0.1")
        : context_(ssl::context::tls_server),
          pem_(makeCertificate(context_, san)),
          acceptor_(io_,
                    tcp::endpoint(asio::ip::make_address("127.0.0.1"), 0)) {
      asio::co_spawn(io_, accept(), asio::detached);
      thread_ = std::thread([this] { io_.run(); });
    }

    ~Server() {
      io_.stop();
      thread_.join();
    }

    std::string url(const std::string &path) const {
      return "https://127.0.0.1:" +
             std::to_string(acceptor_.local_endpoint().port()) + path;
    }

    const std::string &pem() const {
      return pem_;
    }

  private:
    asio::awaitable<void> accept() {
      for (;;) {
        tcp::socket socket =
            co_await acceptor_.async_accept(asio::use_awaitable);
        asio::co_spawn(io_, serve(std::move(socket)), asio::detached);
      }
    }

    asio::awaitable<void> serve(tcp::socket socket) {
      ssl::stream<tcp::socket>  stream(std::move(socket), context_);
      boost::system::error_code ec;
      co_await stream.async_handshake(
          ssl::stream_base::server,
          asio::redirect_error(asio::use_awaitable, ec));
      if (ec)
        co_return;
      beast::flat_buffer               buffer;
      http::request<http::string_body> request;
      co_await http::async_read(stream, buffer, request,
                                asio::redirect_error(asio::use_awaitable, ec));
      if (ec)
        co_return;
      const std::string                 path = std::string(request.target());
      http::response<http::string_body> response(http::status::ok, 11);
      if (path == "/muds.json") {
        response.body() = R"({"schema": 1, "muds": []})";
      } else if (path == "/missing") {
        response.result(http::status::not_found);
      } else if (path == "/moved") {
        response.result(http::status::found);
        response.set(http::field::location, "/muds.json");
      } else if (path == "/moved-far") {
        response.result(http::status::moved_permanently);
        response.set(http::field::location, url("/moved"));
      } else if (path == "/loop") {
        response.result(http::status::found);
        response.set(http::field::location, "/loop");
      } else if (path == "/plain") {
        response.result(http::status::found);
        response.set(http::field::location, "http://127.0.0.1/muds.json");
      } else if (path == "/big") {
        response.body() = std::string(3 * 1024 * 1024, 'x');
      } else if (path == "/broken") {
        response.result(http::status::internal_server_error);
      } else if (path == "/slow") {
        asio::steady_timer wait(io_, 5s);
        co_await wait.async_wait(asio::redirect_error(asio::use_awaitable, ec));
        co_return;
      }
      response.prepare_payload();
      co_await http::async_write(stream, response,
                                 asio::redirect_error(asio::use_awaitable, ec));
    }

    asio::io_context io_;
    ssl::context     context_;
    std::string      pem_;
    tcp::acceptor    acceptor_;
    std::thread      thread_;
  };

  const std::atomic<bool> kGoOn{false};

}  // namespace

TEST_CASE("the directory is fetched over HTTPS from a server it trusts") {
  Server     server;
  const auto fetcher = makeHttpsFetcher({}, server.pem());
  const auto got     = fetcher->fetch(server.url("/muds.json"), kGoOn);
  CHECK(got.kind == FetchResult::Kind::Ok);
  CHECK(got.body == R"({"schema": 1, "muds": []})");

  CHECK(fetcher->fetch(server.url("/missing"), kGoOn).kind ==
        FetchResult::Kind::NotFound);
  const auto broken = fetcher->fetch(server.url("/broken"), kGoOn);
  CHECK(broken.kind == FetchResult::Kind::Failed);
  CHECK(broken.error == FetchError::BadStatus);
}

TEST_CASE("a certificate the system does not trust is refused, never pinned") {
  Server     server;
  const auto got = makeHttpsFetcher()->fetch(server.url("/muds.json"), kGoOn);
  CHECK(got.kind == FetchResult::Kind::Failed);
  CHECK(got.error == FetchError::Certificate);
}

TEST_CASE("a certificate for another name is refused") {
  Server     server("DNS:elsewhere.example.org");
  const auto got = makeHttpsFetcher({}, server.pem())
                       ->fetch(server.url("/muds.json"), kGoOn);
  CHECK(got.kind == FetchResult::Kind::Failed);
  CHECK(got.error == FetchError::Certificate);
}

TEST_CASE("redirects are followed, at most three, and only to https") {
  Server     server;
  const auto fetcher = makeHttpsFetcher({}, server.pem());
  CHECK(fetcher->fetch(server.url("/moved"), kGoOn).kind ==
        FetchResult::Kind::Ok);
  CHECK(fetcher->fetch(server.url("/moved-far"), kGoOn).kind ==
        FetchResult::Kind::Ok);
  CHECK(fetcher->fetch(server.url("/loop"), kGoOn).error ==
        FetchError::TooManyRedirects);
  CHECK(fetcher->fetch(server.url("/plain"), kGoOn).error ==
        FetchError::BadRedirect);
  CHECK(fetcher->fetch("http://127.0.0.1/muds.json", kGoOn).error ==
        FetchError::BadRedirect);
}

TEST_CASE("a body over the limit and a server that never answers fail") {
  Server     server;
  const auto fetcher = makeHttpsFetcher(
      {.timeout = 600ms, .maxBody = 2 * 1024 * 1024}, server.pem());
  CHECK(fetcher->fetch(server.url("/big"), kGoOn).error ==
        FetchError::TooLarge);
  const auto start = std::chrono::steady_clock::now();
  CHECK(fetcher->fetch(server.url("/slow"), kGoOn).error ==
        FetchError::Timeout);
  CHECK(std::chrono::steady_clock::now() - start < 3s);
}

TEST_CASE("a cancelled fetch gives up") {
  Server            server;
  std::atomic<bool> cancel{true};
  CHECK(makeHttpsFetcher({}, server.pem())
            ->fetch(server.url("/slow"), cancel)
            .error == FetchError::Cancelled);
}

#endif
