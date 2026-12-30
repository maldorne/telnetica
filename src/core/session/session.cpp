#include "core/session/session.hpp"

#include <algorithm>
#include <format>
#include <string>
#include <string_view>
#include <utility>

#include <boost/asio/post.hpp>
#include <boost/beast/websocket/error.hpp>

#ifdef TELNETICA_TLS
#include <boost/asio/ssl/error.hpp>
#endif

#include "core/log/debug_log.hpp"
#include "core/session/commands.hpp"
#include "core/text/fold.hpp"
#include "telnet/payloads.hpp"

namespace telnetica {

  namespace asio = boost::asio;
  using boost::system::error_code;

  namespace {

    std::string_view describe(Failure failure) {
      switch (failure) {
      case Failure::None:           return "closed by the user";
      case Failure::HostNotFound:   return "host not found";
      case Failure::Refused:        return "refused";
      case Failure::TimedOut:       return "timed out";
      case Failure::HostUnreachable:    return "host unreachable";
      case Failure::NetworkUnreachable: return "network unreachable";
      case Failure::ClosedByServer: return "closed by the server";
      case Failure::Reset:          return "reset";
      case Failure::Compression:    return "corrupted compressed stream";
      case Failure::TlsHandshake:
        return "TLS handshake failed";
      case Failure::CertificateChanged:
        return "certificate key changed";
      case Failure::CertificateRejected:
        return "certificate not trusted";
      case Failure::WebSocketNotFound:
        return "no WebSocket at that path";
      case Failure::WebSocketForbidden:
        return "WebSocket refused";
      case Failure::NotWebSocket:
        return "not a WebSocket server";
      case Failure::Other:          return "lost";
      }
      return "lost";
    }

  }  // namespace

  Failure failureFor(const error_code &ec) {
    namespace e = asio::error;
    if (ec == e::connection_refused)
      return Failure::Refused;
    if (ec == e::host_unreachable)
      return Failure::HostUnreachable;
    if (ec == e::network_unreachable || ec == e::network_down)
      return Failure::NetworkUnreachable;
    if (ec == e::timed_out)
      return Failure::TimedOut;
    if (ec == e::host_not_found || ec == e::host_not_found_try_again ||
        ec == e::no_data)
      return Failure::HostNotFound;
    if (ec == e::eof || ec == e::not_connected)
      return Failure::ClosedByServer;
#ifdef TELNETICA_TLS
    // Most servers drop a TLS connection without saying so first.
    if (ec == asio::ssl::error::stream_truncated)
      return Failure::ClosedByServer;
#endif
    // A WebSocket server's close frame.
    if (ec == boost::beast::websocket::error::closed)
      return Failure::ClosedByServer;
    if (ec == e::connection_reset || ec == e::connection_aborted ||
        ec == e::broken_pipe)
      return Failure::Reset;
    return Failure::Other;
  }

  Failure upgradeFailureFor(const error_code &ec) {
    using net::UpgradeError;
    if (ec == UpgradeError::NotFound)
      return Failure::WebSocketNotFound;
    if (ec == UpgradeError::Forbidden)
      return Failure::WebSocketForbidden;
    if (ec == UpgradeError::NotWebSocket)
      return Failure::NotWebSocket;
    return failureFor(ec);
  }

  NetworkError networkErrorFor(const error_code &ec) {
    if (!ec)
      return {};
    return {.code   = ec.value(),
            .system = ec.category() == boost::system::system_category()};
  }

  telnet::Policy clientPolicy() {
    using telnet::Side;
    namespace opt = telnet::opt;
    telnet::Policy p;
    p.allow(Side::Remote, opt::Echo)
        .allow(Side::Remote, opt::SuppressGoAhead)
        .allow(Side::Local, opt::SuppressGoAhead)
        .allow(Side::Local, opt::WindowSize)
        .allow(Side::Local, opt::TerminalType)
        .allow(Side::Local, opt::Charset)
        .allow(Side::Remote, opt::Charset)
        .allow(Side::Remote, opt::EndOfRecord)
        .allow(Side::Remote, opt::Mccp2)
        .allow(Side::Remote, opt::Mccp3);
    return p;
  }

  namespace {

    // The parser the session reads the server with: it stops where MCCP2
    // starts, as what follows must be inflated first.
    telnet::Parser clientParser() {
      telnet::Parser parser(clientPolicy());
      parser.stopAfter(telnet::opt::Mccp2);
      return parser;
    }

  }  // namespace

  unsigned mttsBitmask(bool utf8, bool screenReader, bool tls) {
    unsigned bits = 1 | 8 | 256;  // ANSI, 256 colours, truecolour
    if (utf8)
      bits |= 4;
    if (screenReader)
      bits |= 64;
    if (tls)
      bits |= 2048;
    return bits;
  }

  std::string terminalTypeName(std::size_t step, unsigned mtts) {
    switch (step) {
    case 0:
      return "TELNETICA";
    case 1:
      return "XTERM-TRUECOLOR";
    default:
      return "MTTS " + std::to_string(mtts);
    }
  }

  Session::Session(asio::io_context                &io,
                   std::shared_ptr<SessionListener> listener)
      : io_(io), listener_(std::move(listener)), timer_(io), promptTimer_(io),
        telnet_(clientParser()) {}

  void Session::connect(ConnectOptions options) {
    asio::post(io_, [self = shared_from_this(),
                     options = std::move(options)]() mutable {
      self->doConnect(std::move(options));
    });
  }

  void Session::sendInput(std::string line, InputKind kind) {
    asio::post(io_, [self = shared_from_this(), line = std::move(line), kind] {
      self->doSend(line, kind);
    });
  }

  void Session::disconnect() {
    asio::post(io_, [self = shared_from_this()] {
      self->fail(Failure::None);
    });
  }

  void Session::trustCertificate(net::CertificateInfo certificate, bool trust) {
    asio::post(io_,
               [self = shared_from_this(), certificate = std::move(certificate),
                trust] { self->doTrust(certificate, trust); });
  }

  void Session::setWindowSize(unsigned columns, unsigned rows) {
    asio::post(io_, [self = shared_from_this(), columns, rows] {
      self->doSetWindowSize(columns, rows);
    });
  }

  void Session::doSetWindowSize(unsigned columns, unsigned rows) {
    columns_ = std::max(1u, columns);
    rows_    = std::max(1u, rows);
    if (state_ != SessionState::Connected ||
        !telnet_.enabled(telnet::Side::Local, telnet::opt::WindowSize))
      return;
    std::string bytes;
    sendWindowSize(bytes);
    write(std::move(bytes));
  }

  // Appends NAWS with the current size unless the server has it already.
  void Session::sendWindowSize(std::string &out) {
    const telnet::WindowSize size{
        static_cast<std::uint16_t>(std::min(columns_, 65535u)),
        static_cast<std::uint16_t>(std::min(rows_, 65535u))};
    if (sentSize_ == size)
      return;
    sentSize_ = size;
    telnet::Parser::subnegotiationBytes(
        telnet::opt::WindowSize, telnet::nawsPayload(size.width, size.height),
        out);
  }

  void Session::doConnect(ConnectOptions options) {
    if (state_ != SessionState::Disconnected)
      fail(Failure::None);
    close();

    const auto *info = encoding::findEncoding(options.encoding);
    if (!info)
      info = encoding::findEncoding("utf-8");
    where_ = options.host + ":" + std::to_string(options.port);
    log::write("session", "connecting to " + where_ + " over " +
                              std::string(transportId(options.transport)) +
                              " as " + std::string(info->id));
    decoder_   = encoding::makeDecoder(*info);
    encoder_   = encoding::makeEncoder(*info);
    encoding_  = info;
    telnet_    = clientParser();
    inflater_.reset();
    deflater_.reset();
    mccp2Wire_ = mccp2Plain_ = mccp3Wire_ = mccp3Plain_ = 0;
    sentSize_.reset();
    ttypeStep_    = 0;
    screenReader_ = options.screenReader;
    ansi_.reset();
    lines_     = LineBuilder();
    listener_->partialLineChanged(lines_.partial());
    localEcho_ = options.localEcho;
    transportKind_ = options.transport;
    knownHosts_    = std::move(options.knownHosts);
    autoLogin_.reset();
    login_ = {};
    if (options.login && !trimAscii(options.login->name).empty()) {
      login_ = std::move(*options.login);
      autoLogin_.emplace(!login_.password.empty());
      log::write("session", "auto-login on");
    }

    state_ = SessionState::Connecting;
    listener_->stateChanged(state_, Failure::None, {});

    transport_ = net::makeTransport(
        io_, options.transport,
        {.path = options.path, .subprotocol = options.subprotocol});
    if (!transport_) {
      fail(Failure::TlsHandshake);  // not in this build
      return;
    }
    const auto gen  = generation_;
    auto       self = shared_from_this();
    timer_.expires_after(options.timeout);
    timer_.async_wait([self, gen](const error_code &ec) {
      if (!ec && gen == self->generation_ &&
          self->state_ == SessionState::Connecting && !self->pendingTrust_)
        self->fail(Failure::TimedOut);
    });
    transport_->asyncConnect(
        options.host, options.port,
        [self, gen](const error_code &ec, net::ConnectStep step) {
          if (gen != self->generation_)
            return;
          switch (step) {
          case net::ConnectStep::Resolve:
            self->fail(Failure::HostNotFound, ec);
            return;
          case net::ConnectStep::Connect:
            self->fail(failureFor(ec), ec);
            return;
          case net::ConnectStep::Handshake:
            self->fail(Failure::TlsHandshake, ec);
            return;
          case net::ConnectStep::Upgrade:
            self->fail(upgradeFailureFor(ec), ec);
            return;
          case net::ConnectStep::Done:
            break;
          }
          if (self->transport_->certificate())
            self->checkCertificate();
          else
            self->open();
        });
  }

  // The connection is up and trusted: what runs over it is opened (the
  // WebSocket handshake), and only then is the session connected.
  void Session::open() {
    const auto gen = generation_;
    transport_->asyncOpen([self = shared_from_this(),
                           gen](const error_code &ec, net::ConnectStep step) {
      if (gen != self->generation_)
        return;
      if (step == net::ConnectStep::Done)
        self->connected();
      else
        self->fail(upgradeFailureFor(ec), ec);
    });
  }

  void Session::connected() {
    timer_.cancel();
    pendingTrust_.reset();
    state_ = SessionState::Connected;
    log::write("session", "connected to " + where_);
    listener_->stateChanged(state_, Failure::None, {});
    startRead();
  }

  // Trust on first use: a certificate the system's authorities verify is
  // accepted; otherwise the key pinned for the server decides, and with no
  // pin the user does.
  void Session::checkCertificate() {
    const net::CertificateInfo      &certificate = *transport_->certificate();
    std::optional<config::KnownHost> pin;
    if (knownHosts_)
      pin = knownHosts_->find(certificate.host, certificate.port);
    switch (net::decideTrust(
        certificate, pin ? std::optional<std::string_view>(pin->fingerprint)
                         : std::nullopt)) {
    case net::TrustDecision::Accept:
      log::write("tls", certificate.verified()
                            ? "certificate verified by the system"
                            : "certificate matches the pinned key");
      open();
      return;
    case net::TrustDecision::Changed:
      log::write("tls", "certificate key differs from the pinned one: " +
                            certificate.fingerprint);
      fail(Failure::CertificateChanged);
      return;
    case net::TrustDecision::Ask:
      log::write("tls", "certificate not verified, asking: " +
                            certificate.fingerprint);
      timer_.cancel();  // the user takes the time they need
      pendingTrust_ = certificate;
      listener_->certificateNeedsTrust(certificate);
      return;
    }
  }

  void Session::doTrust(const net::CertificateInfo &certificate, bool trust) {
    if (!pendingTrust_ || state_ != SessionState::Connecting ||
        *pendingTrust_ != certificate)
      return;
    if (!trust) {
      fail(Failure::CertificateRejected);
      return;
    }
    if (knownHosts_ && !knownHosts_->add(config::KnownHost{
                           .host        = pendingTrust_->host,
                           .port        = pendingTrust_->port,
                           .fingerprint = pendingTrust_->fingerprint}))
      log::write("tls", "the pinned key could not be saved");
    log::write("tls", "certificate trusted by the user");
    pendingTrust_.reset();  // answered: a second answer changes nothing
    open();
  }

  void Session::startRead() {
    const auto gen = generation_;
    transport_->asyncRead(
        asio::buffer(readBuffer_),
        [self = shared_from_this(), gen](const error_code &ec, std::size_t n) {
          if (gen != self->generation_)
            return;
          if (ec) {
            self->fail(failureFor(ec), ec);
            return;
          }
          self->receive({self->readBuffer_.data(), n});
          if (gen == self->generation_)
            self->startRead();
        });
  }

  void Session::receive(std::string_view bytes) {
    std::string reply;
    while (!bytes.empty()) {
      if (!inflater_) {
        bytes.remove_prefix(parse(bytes, reply));
        continue;
      }
      inflated_.clear();
      const auto result = inflater_->inflate(bytes, inflated_);
      bytes.remove_prefix(result.consumed);
      // What inflated before an end or an error is shown all the same.
      for (std::string_view rest = inflated_; !rest.empty();)
        rest.remove_prefix(parse(rest, reply));
      if (result.status == net::Inflater::Status::Error) {
        publish();
        fail(Failure::Compression);
        return;
      }
      if (result.status == net::Inflater::Status::End)
        endInflate();  // the rest of the read is plain
      else if (result.consumed == 0)
        break;  // cannot happen: zlib reads all it is given
    }
    if (!reply.empty())
      write(std::move(reply));
    for (const auto &prompt : std::exchange(prompts_, {}))
      if (state_ == SessionState::Connected)
        promptArrived(prompt);
    publish();
  }

  // Feeds the parser and acts on what it found. Returns the bytes read,
  // which stop short of `bytes` when MCCP2 started.
  std::size_t Session::parse(std::string_view bytes, std::string &reply) {
    events_.clear();
    const auto used = telnet_.feed(bytes, events_, reply);
    for (const auto &event : events_) {
      if (const auto *data = std::get_if<telnet::DataEvent>(&event)) {
        decoded_.clear();
        decoder_->decode(data->bytes, decoded_);
        ansi_.feed(decoded_, lines_);
      } else if (const auto *c = std::get_if<telnet::CommandEvent>(&event)) {
        if (c->command == telnet::cmd::Ga || c->command == telnet::cmd::Eor) {
          const bool already     = lines_.partial().flags & StyledLine::Prompt;
          const std::string text = lines_.partial().text;
          lines_.endPrompt();
          // Answered once the read is done and the replies it needs are
          // sent: a server waits for those (a DO ECHO) before the line.
          if (!already && !text.empty())
            prompts_.push_back(text);
        }
      } else if (const auto *o = std::get_if<telnet::OptionEvent>(&event)) {
        log::write("telnet", std::string(o->side == telnet::Side::Remote ? "remote" : "local") +
                                 " option " + std::to_string(o->option) +
                                 (o->enabled ? " on" : " off"));
        if (o->option == telnet::opt::Echo && o->side == telnet::Side::Remote) {
          publish();  // text before the change is shown before it
          setServerEcho(o->enabled);
        } else if (o->option == telnet::opt::WindowSize &&
                   o->side == telnet::Side::Local) {
          // After the WILL the parser has put in `reply`.
          sentSize_.reset();
          if (o->enabled)
            sendWindowSize(reply);
        } else if (o->option == telnet::opt::TerminalType &&
                   o->side == telnet::Side::Local && !o->enabled) {
          ttypeStep_ = 0;  // a later SEND starts the cycle again
        } else if (o->option == telnet::opt::Mccp3 &&
                   o->side == telnet::Side::Remote) {
          if (o->enabled)
            startDeflate(reply);
          else
            endDeflate();
        }
      } else if (const auto *s = std::get_if<telnet::SubnegotiationEvent>(&event)) {
        subnegotiation(*s, reply);
      }
    }
    return used;
  }

  // MCCP3: the start goes plain, with everything before it; all later
  // writes are deflated.
  void Session::startDeflate(std::string &reply) {
    if (deflater_)
      return;
    telnet::Parser::subnegotiationBytes(telnet::opt::Mccp3, {}, reply);
    write(std::move(reply));
    reply.clear();
    deflater_ = std::make_unique<net::Deflater>();
    log::write("telnet", "mccp3 compression started");
  }

  void Session::endInflate() {
    if (!inflater_)
      return;
    mccp2Wire_ += inflater_->totalIn();
    mccp2Plain_ += inflater_->totalOut();
    inflater_.reset();
    log::write("telnet", "mccp2 compression ended");
  }

  // The stream is finished so the server reads it to its end; what is
  // written next goes plain.
  void Session::endDeflate() {
    if (!deflater_)
      return;
    std::string tail;
    deflater_->finish(tail);
    mccp3Wire_ += deflater_->totalOut();
    mccp3Plain_ += deflater_->totalIn();
    deflater_.reset();
    write(std::move(tail));
    log::write("telnet", "mccp3 compression ended");
  }

  // How much compression saved on this connection, at its end.
  void Session::logCompression() {
    if (inflater_) {
      mccp2Wire_ += inflater_->totalIn();
      mccp2Plain_ += inflater_->totalOut();
    }
    if (deflater_) {
      mccp3Wire_ += deflater_->totalOut();
      mccp3Plain_ += deflater_->totalIn();
    }
    inflater_.reset();
    deflater_.reset();
    const auto line = [](std::string_view name, std::uint64_t wire,
                         std::uint64_t plain) {
      if (wire == 0)
        return;
      log::write(
          "telnet",
          std::format("{}: {} bytes compressed, {} plain ({:.1f}:1)", name,
                      wire, plain,
                      static_cast<double>(plain) / static_cast<double>(wire)));
    };
    line("mccp2 received", mccp2Wire_, mccp2Plain_);
    line("mccp3 sent", mccp3Wire_, mccp3Plain_);
  }

  void Session::subnegotiation(const telnet::SubnegotiationEvent &event,
                               std::string                       &reply) {
    using telnet::Side;
    namespace opt = telnet::opt;
    if (event.option == opt::TerminalType &&
        telnet_.enabled(Side::Local, opt::TerminalType) &&
        telnet::isTerminalTypeSend(event.data)) {
      const bool utf8 = encoding_->kind == encoding::Kind::Utf8;
      const auto name =
          terminalTypeName(ttypeStep_, mttsBitmask(utf8, screenReader_,
                                                   usesTls(transportKind_)));
      ++ttypeStep_;
      log::write("telnet", "terminal type sent: " + name);
      telnet::Parser::subnegotiationBytes(opt::TerminalType,
                                          telnet::terminalTypeIs(name), reply);
      return;
    }
    if (event.option == opt::Mccp2) {
      // Only once agreed, and not again inside a compressed stream.
      if (telnet_.enabled(Side::Remote, opt::Mccp2) && !inflater_) {
        inflater_ = std::make_unique<net::Inflater>();
        log::write("telnet", "mccp2 compression started");
      }
      return;
    }
    if (event.option == opt::Charset &&
        (telnet_.enabled(Side::Local, opt::Charset) ||
         telnet_.enabled(Side::Remote, opt::Charset))) {
      charsetRequest(event.data, reply);
      return;
    }
    log::write("telnet", "ignored subnegotiation for option " +
                             std::to_string(event.option) + " (" +
                             std::to_string(event.data.size()) + " bytes)");
  }

  // RFC 2066: the first offered charset the registry knows is accepted;
  // translation tables are not supported.
  void Session::charsetRequest(std::string_view payload, std::string &reply) {
    namespace cs     = telnet::charset;
    const auto names = telnet::parseCharsetRequest(payload);
    if (!names) {
      if (!payload.empty() &&
          static_cast<std::uint8_t>(payload[0]) == cs::TtableIs)
        telnet::Parser::subnegotiationBytes(
            telnet::opt::Charset,
            std::string(1, static_cast<char>(cs::TtableRejected)), reply);
      return;
    }
    for (const auto &name : *names) {
      if (const auto *info = encoding::findEncoding(name)) {
        log::write("telnet", "charset accepted: " + name);
        telnet::Parser::subnegotiationBytes(
            telnet::opt::Charset, telnet::charsetAccepted(name), reply);
        switchEncoding(*info);
        return;
      }
    }
    log::write("telnet", "charset request rejected (" +
                             std::to_string(names->size()) + " offered)");
    telnet::Parser::subnegotiationBytes(telnet::opt::Charset,
                                        telnet::charsetRejected(), reply);
  }

  // Text already received was decoded in the old encoding; what follows the
  // request, in this read and later ones, in the new one.
  void Session::switchEncoding(const encoding::EncodingInfo &info) {
    if (&info == encoding_)
      return;
    std::string tail;
    decoder_->flush(tail);
    ansi_.feed(tail, lines_);
    decoder_  = encoding::makeDecoder(info);
    encoder_  = encoding::makeEncoder(info);
    encoding_ = &info;
    log::write("session", "encoding changed to " + std::string(info.id));
    publish();
    listener_->encodingChanged(std::string(info.id));
  }

  // What the user typed: auto-login, if still going, gives way to them.
  void Session::doSend(const std::string &line, InputKind kind) {
    if (state_ != SessionState::Connected)
      return;
    stopLogin("the user typed");
    sendLine(line, kind);
  }

  void Session::sendLine(const std::string &line, InputKind kind) {
    // The kind, not the echo mode: the input line follows the mode a moment
    // later, and a line typed in between must be sent as it was kept.
    const bool password = kind == InputKind::Password;
    const std::vector<std::string> commands =
        password ? std::vector<std::string>{line} : splitCommands(line);
    std::string bytes;
    std::string encoded;
    // A password the server would have echoed is shown masked.
    if (localEcho_ && password && !serverHidesEcho_)
      lines_.echo(kMaskedEcho);
    for (const auto &command : commands) {
      if (localEcho_ && !password)
        lines_.echo(command);
      encoded.clear();
      encoder_->encode(command, encoded);
      encoded += "\r\n";
      telnet::Parser::escape(encoded, bytes);
    }
    write(std::move(bytes));
    setPromptAsksPassword(false);  // asked and answered
    publish();
  }

  // A prompt arrived (GA, EOR, or a partial line that held). Auto-login
  // answers it if it is still going; otherwise a prompt that asks for a
  // password with the echo still on hides the next line all the same.
  void Session::promptArrived(const std::string &text) {
    if (autoLogin_ && autoLogin_->active()) {
      switch (autoLogin_->prompt(text)) {
      case AutoLogin::Action::SendName:
        log::write("session", "auto-login sent the character's name");
        sendLine(login_.name, InputKind::Command);
        if (!autoLogin_->active())
          login_ = {};
        return;
      case AutoLogin::Action::SendPassword:
        log::write("session", "auto-login sent the password");
        sendLine(login_.password, InputKind::Password);
        login_ = {};
        return;
      case AutoLogin::Action::None:
        stopLogin("an unexpected prompt");
        break;
      }
    }
    setPromptAsksPassword(!serverHidesEcho_ && asksForPassword(text));
  }

  void Session::stopLogin(std::string_view why) {
    if (!autoLogin_ || !autoLogin_->active()) {
      autoLogin_.reset();
      return;
    }
    autoLogin_->stop();
    autoLogin_.reset();
    login_ = {};
    log::write("session", "auto-login stopped: " + std::string(why));
  }

  void Session::write(std::string bytes) {
    if (bytes.empty())
      return;
    if (deflater_) {
      std::string packed;
      deflater_->deflate(bytes, packed);
      bytes = std::move(packed);
    }
    writeQueue_.push_back(std::move(bytes));
    if (writeQueue_.size() == 1)
      startWrite();
  }

  void Session::startWrite() {
    const auto gen = generation_;
    transport_->asyncWrite(
        asio::buffer(writeQueue_.front()),
        [self = shared_from_this(), gen](const error_code &ec, std::size_t) {
          if (gen != self->generation_)
            return;
          if (ec) {
            self->fail(failureFor(ec), ec);
            return;
          }
          self->writeQueue_.pop_front();
          if (!self->writeQueue_.empty())
            self->startWrite();
        });
  }

  void Session::fail(Failure failure, const error_code &ec) {
    if (state_ == SessionState::Disconnected)
      return;
    logCompression();
    close();
    state_ = SessionState::Disconnected;
    log::write("session", "disconnected from " + where_ + ": " +
                              std::string(describe(failure)) +
                              (ec ? " (" + std::string(ec.category().name()) +
                                        " " + std::to_string(ec.value()) +
                                        ": " + ec.message() + ")"
                                  : std::string()));
    std::string tail;
    decoder_->flush(tail);
    ansi_.feed(tail, lines_);
    publish();
    if (autoLogin_ && autoLogin_->active())
      stopLogin("disconnected");
    autoLogin_.reset();
    login_              = {};
    serverHidesEcho_    = false;
    promptAsksPassword_ = false;
    updateHidden();
    listener_->stateChanged(state_, failure, networkErrorFor(ec));
  }

  void Session::close() {
    ++generation_;  // every pending handler is now stale
    timer_.cancel();
    promptTimer_.cancel();
    if (transport_) {
      transport_->close();
      transport_.reset();
    }
    pendingTrust_.reset();
    writeQueue_.clear();
    prompts_.clear();
  }

  void Session::publish() {
    auto lines = lines_.takeLines();
    if (!lines.empty())
      listener_->linesAppended(std::move(lines));
    if (lines_.takePartialChanged()) {
      listener_->partialLineChanged(lines_.partial());
      watchPartial();
    }
  }

  // A partial line with neither GA nor EOR after it is a prompt once it has
  // stayed as it is for kPromptDelay.
  void Session::watchPartial() {
    const auto  version = ++partialVersion_;
    const auto &partial = lines_.partial();
    if (state_ != SessionState::Connected || partial.text.empty() ||
        (partial.flags & StyledLine::Prompt))
      return;
    const auto gen = generation_;
    promptTimer_.expires_after(kPromptDelay);
    promptTimer_.async_wait([self = shared_from_this(), gen,
                             version](const error_code &ec) {
      if (ec || gen != self->generation_ || version != self->partialVersion_ ||
          self->state_ != SessionState::Connected)
        return;
      const std::string text = self->lines_.partial().text;
      self->promptArrived(text);
      self->publish();
    });
  }

  void Session::setServerEcho(bool hidden) {
    serverHidesEcho_ = hidden;
    if (autoLogin_)
      autoLogin_->echoChanged(hidden);
    updateHidden();
  }

  void Session::setPromptAsksPassword(bool asks) {
    promptAsksPassword_ = asks;
    updateHidden();
  }

  void Session::updateHidden() {
    const bool hidden = serverHidesEcho_ || promptAsksPassword_;
    if (hidden == inputHidden_)
      return;
    inputHidden_ = hidden;
    listener_->echoModeChanged(hidden);
  }

}  // namespace telnetica
