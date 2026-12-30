// The directory's fetch over HTTPS. Without TLS in the build there is
// none: the directory cannot be fetched.
#include "core/directory/fetch.hpp"

#ifdef TELNETICA_TLS

#include <optional>
#include <string_view>
#include <utility>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/address.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ssl.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <boost/beast/ssl.hpp>
#include <openssl/pem.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>

#include "core/net/tls_transport.hpp"
#include "core/text/fold.hpp"

namespace telnetica::directory {

  namespace asio  = boost::asio;
  namespace ssl   = asio::ssl;
  namespace beast = boost::beast;
  namespace http  = beast::http;
  using tcp       = asio::ip::tcp;
  using boost::system::error_code;
  using Clock = std::chrono::steady_clock;

  namespace {

    struct Url {
      std::string host;
      std::string port   = "443";
      std::string target = "/";
    };

    // https://host[:port][/target]; nothing for anything else.
    std::optional<Url> parseHttps(std::string_view text) {
      if (!lowerAscii(text.substr(0, 8)).starts_with("https://"))
        return std::nullopt;
      text.remove_prefix(8);
      Url              url;
      const auto       slash     = text.find_first_of("/?#");
      std::string_view authority = text.substr(0, slash);
      if (slash != std::string_view::npos) {
        std::string_view target = text.substr(slash);
        target                  = target.substr(0, target.find('#'));
        url.target = target.starts_with('/') ? std::string(target)
                                             : "/" + std::string(target);
      }
      if (authority.find('@') != std::string_view::npos)
        return std::nullopt;
      if (authority.starts_with('[')) {
        const auto close = authority.find(']');
        if (close == std::string_view::npos)
          return std::nullopt;
        url.host = std::string(authority.substr(1, close - 1));
        if (authority.substr(close + 1).starts_with(':'))
          url.port = std::string(authority.substr(close + 2));
      } else {
        const auto colon = authority.rfind(':');
        url.host         = std::string(authority.substr(0, colon));
        if (colon != std::string_view::npos)
          url.port = std::string(authority.substr(colon + 1));
      }
      if (url.host.empty() || url.port.empty() ||
          url.port.find_first_not_of("0123456789") != std::string::npos)
        return std::nullopt;
      return url;
    }

    // What one request got.
    struct Answer {
      FetchError  error  = FetchError::None;
      unsigned    status = 0;
      std::string body{};
      std::string location{};
      std::string detail{};
    };

    class HttpsFetcher final : public Fetcher {
    public:
      HttpsFetcher(HttpsLimits limits, std::unique_ptr<ssl::context> own)
          : limits_(limits), own_(std::move(own)) {}

      FetchResult fetch(const std::string       &url,
                        const std::atomic<bool> &cancel) override {
        const Clock::time_point deadline = Clock::now() + limits_.timeout;
        std::string             current  = url;
        for (int hop = 0;; ++hop) {
          const auto parsed = parseHttps(current);
          if (!parsed)
            return failed(FetchError::BadRedirect, current);
          Answer answer = request(*parsed, deadline, cancel);
          if (answer.error != FetchError::None)
            return failed(answer.error, answer.detail);
          switch (answer.status) {
          case 200:
            return {.kind = FetchResult::Kind::Ok,
                    .body = std::move(answer.body)};
          case 404:
            return {.kind = FetchResult::Kind::NotFound};
          case 301:
          case 302:
          case 303:
          case 307:
          case 308:
            if (hop >= limits_.maxRedirects)
              return failed(FetchError::TooManyRedirects, answer.location);
            if (answer.location.starts_with('/') &&
                !answer.location.starts_with("//"))
              current = "https://" + hostPort(*parsed) + answer.location;
            else
              current = answer.location;
            continue;
          default:
            return failed(FetchError::BadStatus,
                          "HTTP " + std::to_string(answer.status));
          }
        }
      }

    private:
      static FetchResult failed(FetchError error, std::string detail) {
        return {.kind   = FetchResult::Kind::Failed,
                .error  = error,
                .detail = std::move(detail)};
      }

      static std::string hostPort(const Url &url) {
        const bool  v6   = url.host.find(':') != std::string::npos;
        std::string host = v6 ? "[" + url.host + "]" : url.host;
        return url.port == "443" ? host : host + ":" + url.port;
      }

      ssl::context &context() {
        return own_ ? *own_ : net::clientTlsContext();
      }

      Answer request(const Url &url, Clock::time_point deadline,
                     const std::atomic<bool> &cancel) {
        asio::io_context                     io;
        tcp::resolver                        resolver(io);
        beast::ssl_stream<beast::tcp_stream> stream(io, context());
        // Verified in full: the chain against the trusted authorities, and
        // the name (or address) against the certificate.
        stream.set_verify_mode(ssl::verify_peer);
        SSL               *native = stream.native_handle();
        X509_VERIFY_PARAM *param  = SSL_get0_param(native);
        X509_VERIFY_PARAM_set_hostflags(param,
                                        X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS);
        error_code notIp;
        asio::ip::make_address(url.host, notIp);
        if (notIp) {
          SSL_set_tlsext_host_name(native, url.host.c_str());
          X509_VERIFY_PARAM_set1_host(param, url.host.c_str(), 0);
        } else {
          X509_VERIFY_PARAM_set1_ip_asc(param, url.host.c_str());
        }

        http::request<http::empty_body> req(http::verb::get, url.target, 11);
        req.set(http::field::host, hostPort(url));
        req.set(http::field::user_agent, "Telnetica");
        req.set(http::field::accept, "application/json");
        http::response_parser<http::string_body> parser;
        parser.body_limit(limits_.maxBody);
        beast::flat_buffer buffer;

        Answer     answer;
        bool       done = false;
        const auto fail = [&](FetchError error, const error_code &ec) {
          answer.error =
              ec == beast::error::timeout ? FetchError::Timeout : error;
          answer.detail = ec.message();
          done          = true;
        };
        beast::get_lowest_layer(stream).expires_at(deadline);
        resolver.async_resolve(
            url.host, url.port,
            [&](const error_code                  &ec,
                const tcp::resolver::results_type &results) {
              if (ec)
                return fail(FetchError::Network, ec);
              beast::get_lowest_layer(stream).async_connect(
                  results, [&](const error_code &ec, const tcp::endpoint &) {
                    if (ec)
                      return fail(FetchError::Network, ec);
                    stream.async_handshake(
                        ssl::stream_base::client, [&](const error_code &ec) {
                          if (ec) {
                            const bool certificate =
                                SSL_get_verify_result(native) != X509_V_OK;
                            return fail(certificate ? FetchError::Certificate
                                                    : FetchError::Network,
                                        ec);
                          }
                          http::async_write(
                              stream, req,
                              [&](const error_code &ec, std::size_t) {
                                if (ec)
                                  return fail(FetchError::Network, ec);
                                http::async_read(
                                    stream, buffer, parser,
                                    [&](const error_code &ec, std::size_t) {
                                      if (ec == http::error::body_limit)
                                        return fail(FetchError::TooLarge, ec);
                                      if (ec)
                                        return fail(FetchError::Network, ec);
                                      auto response   = parser.release();
                                      answer.status   = response.result_int();
                                      answer.location = std::string(
                                          response[http::field::location]);
                                      answer.body = std::move(response.body());
                                      done        = true;
                                    });
                              });
                        });
                  });
            });
        // In short steps, so a cancel or the deadline (resolving has no
        // timer of its own) is seen soon.
        while (!done) {
          if (cancel.load()) {
            answer.error  = FetchError::Cancelled;
            answer.detail = "cancelled";
            break;
          }
          if (Clock::now() >= deadline) {
            answer.error  = FetchError::Timeout;
            answer.detail = "timed out";
            break;
          }
          io.run_for(std::chrono::milliseconds(100));
          if (io.stopped() && !done) {  // out of work without an answer
            answer.error  = FetchError::Network;
            answer.detail = "no answer";
            break;
          }
        }
        return answer;
      }

      HttpsLimits                   limits_;
      std::unique_ptr<ssl::context> own_;
    };

  }  // namespace

  std::unique_ptr<Fetcher> makeHttpsFetcher(HttpsLimits limits) {
    return std::make_unique<HttpsFetcher>(limits, nullptr);
  }

  std::unique_ptr<Fetcher> makeHttpsFetcher(HttpsLimits        limits,
                                            const std::string &trustedPem) {
    auto context = std::make_unique<ssl::context>(ssl::context::tls_client);
    SSL_CTX_set_min_proto_version(context->native_handle(), TLS1_2_VERSION);
    context->add_certificate_authority(
        asio::buffer(trustedPem.data(), trustedPem.size()));
    return std::make_unique<HttpsFetcher>(limits, std::move(context));
  }

}  // namespace telnetica::directory

#else

namespace telnetica::directory {

  std::unique_ptr<Fetcher> makeHttpsFetcher(HttpsLimits) {
    return nullptr;
  }

}  // namespace telnetica::directory

#endif
