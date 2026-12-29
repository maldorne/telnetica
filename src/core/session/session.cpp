#include "core/session/session.hpp"

#include <string>
#include <string_view>
#include <utility>

#include <boost/asio/connect.hpp>
#include <boost/asio/post.hpp>
#include <boost/asio/write.hpp>

#include "core/log/debug_log.hpp"
#include "core/session/commands.hpp"

namespace telnetica {

  namespace asio = boost::asio;
  using tcp      = asio::ip::tcp;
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
    if (ec == e::connection_reset || ec == e::connection_aborted ||
        ec == e::broken_pipe)
      return Failure::Reset;
    return Failure::Other;
  }

  NetworkError networkErrorFor(const error_code &ec) {
    if (!ec)
      return {};
    return {.code   = ec.value(),
            .system = ec.category() == boost::system::system_category()};
  }

  telnet::Policy clientPolicy() {
    telnet::Policy p;
    p.allow(telnet::Side::Remote, telnet::opt::Echo)
        .allow(telnet::Side::Remote, telnet::opt::SuppressGoAhead)
        .allow(telnet::Side::Local, telnet::opt::SuppressGoAhead);
    return p;
  }

  Session::Session(asio::io_context &io,
                   std::shared_ptr<SessionListener> listener)
      : io_(io), listener_(std::move(listener)), resolver_(io), socket_(io),
        timer_(io), telnet_(clientPolicy()) {}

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

  void Session::doConnect(ConnectOptions options) {
    if (state_ != SessionState::Disconnected)
      fail(Failure::None);
    close();

    const auto *info = encoding::findEncoding(options.encoding);
    if (!info)
      info = encoding::findEncoding("utf-8");
    where_ = options.host + ":" + std::to_string(options.port);
    log::write("session", "connecting to " + where_ + " as " + std::string(info->id));
    decoder_   = encoding::makeDecoder(*info);
    encoder_   = encoding::makeEncoder(*info);
    telnet_    = telnet::Parser(clientPolicy());
    ansi_.reset();
    lines_     = LineBuilder();
    listener_->partialLineChanged(lines_.partial());
    localEcho_ = options.localEcho;

    state_ = SessionState::Connecting;
    listener_->stateChanged(state_, Failure::None, {});

    const auto gen  = generation_;
    auto       self = shared_from_this();
    timer_.expires_after(options.timeout);
    timer_.async_wait([self, gen](const error_code &ec) {
      if (!ec && gen == self->generation_ &&
          self->state_ == SessionState::Connecting)
        self->fail(Failure::TimedOut);
    });
    resolver_.async_resolve(
        options.host, std::to_string(options.port),
        [self, gen](const error_code &ec, tcp::resolver::results_type results) {
          if (gen != self->generation_)
            return;
          if (ec) {
            self->fail(Failure::HostNotFound, ec);
            return;
          }
          asio::async_connect(
              self->socket_, results,
              [self, gen](const error_code &ec, const tcp::endpoint &) {
                if (gen != self->generation_)
                  return;
                if (ec) {
                  self->fail(failureFor(ec), ec);
                  return;
                }
                self->timer_.cancel();
                self->state_ = SessionState::Connected;
                log::write("session", "connected to " + self->where_);
                self->listener_->stateChanged(self->state_, Failure::None, {});
                self->startRead();
              });
        });
  }

  void Session::startRead() {
    const auto gen = generation_;
    socket_.async_read_some(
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
    events_.clear();
    telnet_.feed(bytes, events_, reply);
    for (const auto &event : events_) {
      if (const auto *data = std::get_if<telnet::DataEvent>(&event)) {
        decoded_.clear();
        decoder_->decode(data->bytes, decoded_);
        ansi_.feed(decoded_, lines_);
      } else if (const auto *c = std::get_if<telnet::CommandEvent>(&event)) {
        if (c->command == telnet::cmd::Ga || c->command == telnet::cmd::Eor)
          lines_.endPrompt();
      } else if (const auto *o = std::get_if<telnet::OptionEvent>(&event)) {
        log::write("telnet", std::string(o->side == telnet::Side::Remote ? "remote" : "local") +
                                 " option " + std::to_string(o->option) +
                                 (o->enabled ? " on" : " off"));
        if (o->option == telnet::opt::Echo && o->side == telnet::Side::Remote) {
          publish();  // text before the change is shown before it
          setPasswordMode(o->enabled);
        }
      } else if (const auto *s = std::get_if<telnet::SubnegotiationEvent>(&event)) {
        log::write("telnet", "ignored subnegotiation for option " +
                                 std::to_string(s->option) + " (" +
                                 std::to_string(s->data.size()) + " bytes)");
      }
    }
    if (!reply.empty())
      write(std::move(reply));
    publish();
  }

  void Session::doSend(const std::string &line, InputKind kind) {
    if (state_ != SessionState::Connected)
      return;
    // The kind, not passwordMode_: the input line follows the mode a moment
    // later, and a line typed in between must be sent as it was kept.
    const bool password = kind == InputKind::Password;
    const std::vector<std::string> commands =
        password ? std::vector<std::string>{line} : splitCommands(line);
    std::string bytes;
    std::string encoded;
    for (const auto &command : commands) {
      if (localEcho_ && !password)
        lines_.echo(command);
      encoded.clear();
      encoder_->encode(command, encoded);
      encoded += "\r\n";
      telnet::Parser::escape(encoded, bytes);
    }
    write(std::move(bytes));
    publish();
  }

  void Session::write(std::string bytes) {
    if (bytes.empty())
      return;
    writeQueue_.push_back(std::move(bytes));
    if (writeQueue_.size() == 1)
      startWrite();
  }

  void Session::startWrite() {
    const auto gen = generation_;
    asio::async_write(
        socket_, asio::buffer(writeQueue_.front()),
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
    setPasswordMode(false);
    listener_->stateChanged(state_, failure, networkErrorFor(ec));
  }

  void Session::close() {
    ++generation_;  // every pending handler is now stale
    error_code ec;
    resolver_.cancel();
    timer_.cancel();
    socket_.close(ec);
    writeQueue_.clear();
  }

  void Session::publish() {
    auto lines = lines_.takeLines();
    if (!lines.empty())
      listener_->linesAppended(std::move(lines));
    if (lines_.takePartialChanged())
      listener_->partialLineChanged(lines_.partial());
  }

  void Session::setPasswordMode(bool on) {
    if (on == passwordMode_)
      return;
    passwordMode_ = on;
    listener_->echoModeChanged(on);
  }

}  // namespace telnetica
