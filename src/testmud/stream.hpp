#pragma once

#include <cstddef>
#include <memory>
#include <type_traits>
#include <utility>

#include <boost/asio/awaitable.hpp>
#include <boost/asio/buffer.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/redirect_error.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/asio/write.hpp>
#include <boost/system/error_code.hpp>

#ifdef TELNETICA_TLS
#include <boost/asio/ssl/stream.hpp>
#include <openssl/bio.h>
#include <openssl/ssl.h>
#endif

namespace testmud {

  // What a connection talks through: the TCP socket, or TLS over it.
  class Stream {
  public:
    using Socket = boost::asio::ip::tcp::socket::lowest_layer_type;

    virtual ~Stream() = default;

    virtual boost::asio::awaitable<std::size_t>
    readSome(boost::asio::mutable_buffer buffer,
             boost::system::error_code  &ec) = 0;
    virtual boost::asio::awaitable<void>
    write(boost::asio::const_buffer bytes) = 0;
    // Bytes that can be read without waiting.
    virtual std::size_t available() = 0;
    // The TCP socket underneath, to shut down or tune.
    virtual Socket &socket() = 0;
  };

  template <typename S>
  class StreamOf final : public Stream {
  public:
    explicit StreamOf(S stream) : stream_(std::move(stream)) {}

    boost::asio::awaitable<std::size_t>
    readSome(boost::asio::mutable_buffer buffer,
             boost::system::error_code  &ec) override {
      co_return co_await stream_.async_read_some(
          buffer, boost::asio::redirect_error(boost::asio::use_awaitable, ec));
    }

    boost::asio::awaitable<void>
    write(boost::asio::const_buffer bytes) override {
      co_await boost::asio::async_write(stream_, bytes,
                                        boost::asio::use_awaitable);
    }

    std::size_t available() override {
      boost::system::error_code ec;
      std::size_t               n = stream_.lowest_layer().available(ec);
#ifdef TELNETICA_TLS
      // TLS may hold bytes already read from the socket.
      if constexpr (!std::is_same_v<S, boost::asio::ip::tcp::socket>) {
        SSL *ssl = stream_.native_handle();
        n += static_cast<std::size_t>(SSL_pending(ssl));
        n += BIO_ctrl_pending(SSL_get_rbio(ssl));
      }
#endif
      return ec ? 0 : n;
    }

    Socket &socket() override {
      return stream_.lowest_layer();
    }

  private:
    S stream_;
  };

  template <typename S>
  std::unique_ptr<Stream> makeStream(S stream) {
    return std::make_unique<StreamOf<S>>(std::move(stream));
  }

}  // namespace testmud
