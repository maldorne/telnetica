#pragma once

// Only in builds with TLS (TELNETICA_TLS).

#include <cstdint>
#include <string>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/address.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ssl/context.hpp>

namespace testmud {

  // The scenario menu over TLS, with a certificate made at start: a new
  // P-256 key, self-signed for "localhost" and 127.0.0.1, valid from a day
  // before to a year after. Every server has its own key, so a client that
  // pinned one sees the next as changed. Must outlive the io_context's run().
  class TlsServer {
  public:
    TlsServer(boost::asio::io_context        &io,
              const boost::asio::ip::address &address, std::uint16_t port);

    std::uint16_t port() const;

    // SHA-256 of the certificate's public key, as the client shows it.
    const std::string &fingerprint() const {
      return fingerprint_;
    }

    // The context with the certificate, for the wss listener.
    boost::asio::ssl::context &context() {
      return context_;
    }

  private:
    boost::asio::ssl::context      context_;
    std::string                    fingerprint_;
    boost::asio::ip::tcp::acceptor acceptor_;
  };

}  // namespace testmud
