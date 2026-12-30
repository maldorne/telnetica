#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <boost/asio/io_context.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/system/error_code.hpp>

#include "core/config/known_hosts.hpp"
#include "core/encoding/encoding.hpp"
#include "core/net/certificate.hpp"
#include "core/net/compression.hpp"
#include "core/net/transport.hpp"
#include "core/session/auto_login.hpp"
#include "core/text/ansi.hpp"
#include "core/text/line_builder.hpp"
#include "telnet/parser.hpp"
#include "telnet/payloads.hpp"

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
    Compression,     // the server's MCCP2 stream could not be inflated
    TlsHandshake,    // TLS could not be set up (or is not in this build)
    CertificateChanged,   // not the key pinned for the server: refused
    CertificateRejected,  // the user did not trust the certificate
    WebSocketNotFound,    // HTTP 404: no WebSocket at the path
    WebSocketForbidden,   // HTTP 401 or 403
    NotWebSocket,    // the server did not answer the WebSocket handshake as one
    Other            // see the error code
  };

  // The failure a network error stands for.
  Failure failureFor(const boost::system::error_code &ec);

  // The failure for an error in the WebSocket handshake
  // (net::ConnectStep::Upgrade).
  Failure upgradeFailureFor(const boost::system::error_code &ec);

  // The network error behind a failure, as the UI may show it. `code` is a
  // number the user can look up only when `system` is set (it comes from
  // the operating system); other numbers mean nothing outside the library.
  struct NetworkError {
    int  code   = 0;
    bool system = false;
    bool operator==(const NetworkError &) const = default;
  };

  NetworkError networkErrorFor(const boost::system::error_code &ec);

  // A character to log in with (see AutoLogin). The password is sent as
  // InputKind::Password and never written anywhere; empty when there is
  // none, and then only the name is sent.
  struct LoginDetails {
    std::string name;
    std::string password;
  };

  struct ConnectOptions {
    std::string               host;
    std::uint16_t             port      = 23;
    TransportKind             transport = TransportKind::Telnet;
    // WebSocket only: the request target, and the subprotocol offered (none
    // when empty).
    std::string               path = "/";
    std::string               subprotocol;
    std::string               encoding  = "utf-8";
    bool                      localEcho = true;
    // The system's screen reader is running: told to the server in the
    // MTTS bitmask.
    bool                      screenReader = false;
    std::chrono::milliseconds timeout{15000};
    // Certificates trusted on first use. Without it nothing is pinned: a
    // certificate trusted is trusted for that connection only.
    std::shared_ptr<config::KnownHosts> knownHosts;
    // Logs in on connecting when set.
    std::optional<LoginDetails> login;
  };

  // How a typed line is sent. The input line decides, as it is the one that
  // hid it (and kept it out of the history): a password is sent whole, as
  // it may contain ';', and never echoed as typed: when the server has not
  // turned its echo off, kMaskedEcho stands for it.
  enum class InputKind { Command, Password };

  inline constexpr std::string_view kMaskedEcho =
      "\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022";

  // How long a partial line must stay unchanged to count as a prompt when
  // the server ends it with neither GA nor EOR.
  inline constexpr std::chrono::milliseconds kPromptDelay{500};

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
    // Whether what the user types next should be hidden: the server turned
    // its echo off, or a prompt asked for a password without turning it off
    // (until the next line is sent or another prompt arrives).
    virtual void echoModeChanged(bool hidden) = 0;
    // The server switched the encoding through CHARSET; `id` is the
    // registry's id of the new one. Lines decoded before the switch have
    // been reported already.
    virtual void encodingChanged(std::string id) = 0;
    // A TLS (or wss) server's certificate is not verified by the system and its
    // key is not pinned: the connection waits, still Connecting, nothing read
    // or sent, until Session::trustCertificate answers.
    virtual void certificateNeedsTrust(net::CertificateInfo certificate) = 0;
  };

  // The telnet options Telnetica agrees to.
  telnet::Policy clientPolicy();

  // The MTTS bitmask (https://tintin.mudhalla.net/protocols/mtts/):
  // ANSI, 256 colours and truecolour always, plus UTF-8, screen reader and
  // TLS when they apply.
  unsigned mttsBitmask(bool utf8, bool screenReader, bool tls);

  // The name sent for the `step`th TTYPE SEND of a connection, counting
  // from 0: the client, the terminal, then the MTTS bitmask from then on.
  std::string terminalTypeName(std::size_t step, unsigned mtts);

  class Session : public std::enable_shared_from_this<Session> {
  public:
    Session(boost::asio::io_context &io,
            std::shared_ptr<SessionListener> listener);

    // Thread-safe: each posts its work to the engine thread.
    void connect(ConnectOptions options);
    void sendInput(std::string line, InputKind kind = InputKind::Command);
    void disconnect();
    // The output's size in character cells, sent to the server through
    // NAWS when it asks for it, and again whenever it changes. Kept across
    // connections.
    void setWindowSize(unsigned columns, unsigned rows);
    // The answer to certificateNeedsTrust about `certificate`: true pins
    // the key for the server and connects; false ends the attempt
    // (CertificateRejected). Ignored when that certificate is not the one
    // waiting: a late answer never trusts another connection's.
    void trustCertificate(net::CertificateInfo certificate, bool trust);

  private:
    void doConnect(ConnectOptions options);
    void        open();
    void        connected();
    void        checkCertificate();
    void        doTrust(const net::CertificateInfo &certificate, bool trust);
    void doSend(const std::string &line, InputKind kind);
    void startRead();
    void receive(std::string_view bytes);
    std::size_t parse(std::string_view bytes, std::string &reply);
    void        startDeflate(std::string &reply);
    void        endInflate();
    void        endDeflate();
    void        logCompression();
    void write(std::string bytes);
    void startWrite();
    void fail(Failure failure, const boost::system::error_code &ec = {});
    void close();
    void publish();
    void        setServerEcho(bool hidden);
    void        setPromptAsksPassword(bool asks);
    void        updateHidden();
    void        watchPartial();
    void        promptArrived(const std::string &text);
    void        sendLine(const std::string &line, InputKind kind);
    void        stopLogin(std::string_view why);
    void doSetWindowSize(unsigned columns, unsigned rows);
    void sendWindowSize(std::string &out);
    void subnegotiation(const telnet::SubnegotiationEvent &event,
                        std::string                       &reply);
    void charsetRequest(std::string_view payload, std::string &reply);
    void switchEncoding(const encoding::EncodingInfo &info);

    boost::asio::io_context                &io_;
    std::shared_ptr<SessionListener>        listener_;
    std::shared_ptr<net::Transport>         transport_;
    TransportKind                       transportKind_ = TransportKind::Telnet;
    std::shared_ptr<config::KnownHosts> knownHosts_;
    // The certificate waiting for the user's answer.
    std::optional<net::CertificateInfo>     pendingTrust_;
    boost::asio::steady_timer               timer_;
    // A partial line counts as a prompt once it holds for kPromptDelay.
    boost::asio::steady_timer               promptTimer_;
    std::uint64_t                           partialVersion_ = 0;
    std::vector<std::string>                prompts_;  // GA/EOR in this read
    std::optional<AutoLogin>                autoLogin_;
    LoginDetails                            login_;
    std::array<char, 16384>                 readBuffer_{};
    std::deque<std::string>                 writeQueue_;
    telnet::Parser                          telnet_;
    std::unique_ptr<encoding::Decoder>      decoder_;
    std::unique_ptr<encoding::Encoder>      encoder_;
    const encoding::EncodingInfo           *encoding_ = nullptr;
    AnsiParser                              ansi_;
    LineBuilder                             lines_;
    std::vector<telnet::Event>              events_;
    std::string                             decoded_;
    // MCCP2: what the server sends after its start is inflated before the
    // parser. MCCP3: what this end sends is deflated after it.
    std::unique_ptr<net::Inflater> inflater_;
    std::unique_ptr<net::Deflater> deflater_;
    std::string                    inflated_;
    // Totals for the connection, for the debug log: compressed and plain.
    std::uint64_t mccp2Wire_  = 0;
    std::uint64_t mccp2Plain_ = 0;
    std::uint64_t mccp3Wire_  = 0;
    std::uint64_t mccp3Plain_ = 0;
    std::string                             where_;  // "host:port", for the debug log
    SessionState                            state_        = SessionState::Disconnected;
    bool                                    serverHidesEcho_    = false;
    bool                                    promptAsksPassword_ = false;
    bool                                    inputHidden_        = false;
    bool                                    localEcho_    = true;
    bool                                    screenReader_ = false;
    unsigned                                columns_      = 80;
    unsigned                                rows_         = 24;
    std::optional<telnet::WindowSize>       sentSize_;  // last NAWS sent
    std::size_t                             ttypeStep_    = 0;
    std::uint64_t                           generation_   = 0;
  };

}  // namespace telnetica
