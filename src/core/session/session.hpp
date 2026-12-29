#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/system/error_code.hpp>

#include "core/encoding/encoding.hpp"
#include "core/text/ansi.hpp"
#include "core/text/line_builder.hpp"
#include "telnet/parser.hpp"

namespace telnetica {

  enum class SessionState : std::uint8_t {
    Disconnected,
    Connecting,
    Connected
  };

  // Why a connection ended or never started. The UI puts it into words.
  enum class Failure : std::uint8_t {
    None,  // the user disconnected
    HostNotFound,
    Refused,
    TimedOut,
    HostUnreachable,
    NetworkUnreachable,
    ClosedByServer,  // the server ended the connection in an orderly way
    Reset,           // the connection broke off (reset, aborted, broken pipe)
    Other            // see the error code
  };

  // The failure a network error stands for.
  Failure failureFor(const boost::system::error_code &ec);

  // The network error behind a failure, as the UI may show it. `code` is a
  // number the user can look up only when `system` is set (it comes from
  // the operating system); other numbers mean nothing outside the library.
  struct NetworkError {
    int  code   = 0;
    bool system = false;
    bool operator==(const NetworkError &) const = default;
  };

  NetworkError networkErrorFor(const boost::system::error_code &ec);

  struct ConnectOptions {
    std::string               host;
    std::uint16_t             port      = 23;
    std::string               encoding  = "utf-8";
    bool                      localEcho = true;
    std::chrono::milliseconds timeout{15000};
  };

  // How a typed line is sent. The input line decides, as it is the one that
  // hid it (and kept it out of the history): a password is sent whole, as
  // it may contain ';', and never echoed.
  enum class InputKind { Command, Password };

  // What a session reports. Called on the engine thread, in order.
  class SessionListener {
  public:
    virtual ~SessionListener() = default;
    virtual void linesAppended(std::vector<StyledLine> lines) = 0;
    virtual void partialLineChanged(StyledLine line) = 0;
    // `error` is the network error behind a failure, empty when there was
    // none; its text goes to the debug log only.
    virtual void stateChanged(SessionState state, Failure failure,
                              NetworkError error) = 0;
    virtual void echoModeChanged(bool hidden) = 0;
  };

  // The telnet options Telnetica agrees to in Phase 1.
  telnet::Policy clientPolicy();

  class Session : public std::enable_shared_from_this<Session> {
  public:
    Session(boost::asio::io_context &io,
            std::shared_ptr<SessionListener> listener);

    // Thread-safe: each posts its work to the engine thread.
    void connect(ConnectOptions options);
    void sendInput(std::string line, InputKind kind = InputKind::Command);
    void disconnect();

  private:
    void doConnect(ConnectOptions options);
    void doSend(const std::string &line, InputKind kind);
    void startRead();
    void receive(std::string_view bytes);
    void write(std::string bytes);
    void startWrite();
    void fail(Failure failure, const boost::system::error_code &ec = {});
    void close();
    void publish();
    void setPasswordMode(bool on);

    boost::asio::io_context                &io_;
    std::shared_ptr<SessionListener>        listener_;
    boost::asio::ip::tcp::resolver          resolver_;
    boost::asio::ip::tcp::socket            socket_;
    boost::asio::steady_timer               timer_;
    std::array<char, 16384>                 readBuffer_{};
    std::deque<std::string>                 writeQueue_;
    telnet::Parser                          telnet_;
    std::unique_ptr<encoding::Decoder>      decoder_;
    std::unique_ptr<encoding::Encoder>      encoder_;
    AnsiParser                              ansi_;
    LineBuilder                             lines_;
    std::vector<telnet::Event>              events_;
    std::string                             decoded_;
    std::string                             where_;  // "host:port", for the debug log
    SessionState                            state_        = SessionState::Disconnected;
    bool                                    passwordMode_ = false;
    bool                                    localEcho_    = true;
    std::uint64_t                           generation_   = 0;
  };

}  // namespace telnetica
