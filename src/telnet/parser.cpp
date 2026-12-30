#include "telnet/parser.hpp"

namespace telnet {

  namespace {

    void put(std::string &out, std::uint8_t a, std::uint8_t b,
             std::uint8_t c) {
      out.push_back(static_cast<char>(a));
      out.push_back(static_cast<char>(b));
      out.push_back(static_cast<char>(c));
    }

    std::uint8_t positive(Side side) {
      return side == Side::Local ? cmd::Will : cmd::Do;
    }

    std::uint8_t negative(Side side) {
      return side == Side::Local ? cmd::Wont : cmd::Dont;
    }

  }  // namespace

  Policy &Policy::allow(Side side, std::uint8_t option) {
    (side == Side::Local ? local : remote)[option] = true;
    return *this;
  }

  Parser::Parser(Policy policy) : policy_(policy) {}

  Parser::Half &Parser::half(Side side, std::uint8_t option) {
    auto &o = options_[option];
    return side == Side::Local ? o.us : o.him;
  }

  bool Parser::allowed(Side side, std::uint8_t option) const {
    return (side == Side::Local ? policy_.local : policy_.remote)[option];
  }

  bool Parser::enabled(Side side, std::uint8_t option) const {
    const auto &o = options_[option];
    return (side == Side::Local ? o.us : o.him).q == Q::Yes;
  }

  void Parser::stopAfter(std::uint8_t option) {
    stops_[option] = true;
  }

  std::size_t Parser::feed(std::string_view input, std::vector<Event> &events,
                           std::string &reply) {
    for (std::size_t i = 0; i < input.size(); ++i) {
      const char ch = input[i];
      const auto c  = static_cast<std::uint8_t>(ch);
      switch (state_) {
      case State::Data:
        if (c == cmd::Iac) {
          state_ = State::Iac;
        } else if (c == 0 && lastWasCr_) {
          lastWasCr_ = false;  // CR NUL is a bare CR (RFC 854)
        } else {
          data_.push_back(ch);
          lastWasCr_ = c == '\r';
        }
        break;
      case State::Iac:
        afterIac(c, events);
        break;
      case State::Will:
        flushData(events);
        receivePositive(Side::Remote, c, events, reply);
        state_ = State::Data;
        break;
      case State::Wont:
        flushData(events);
        receiveNegative(Side::Remote, c, events, reply);
        state_ = State::Data;
        break;
      case State::Do:
        flushData(events);
        receivePositive(Side::Local, c, events, reply);
        state_ = State::Data;
        break;
      case State::Dont:
        flushData(events);
        receiveNegative(Side::Local, c, events, reply);
        state_ = State::Data;
        break;
      case State::Sb:
        if (c == cmd::Iac) {
          // No option byte: an empty, invalid subnegotiation. Read the IAC
          // as the start of a normal command.
          state_ = State::Iac;
          break;
        }
        sbOption_   = c;
        sbData_.clear();
        sbOverflow_ = false;
        state_      = State::SbData;
        break;
      case State::SbData:
        if (c == cmd::Iac)
          state_ = State::SbIac;
        else
          sbAppend(ch);
        break;
      case State::SbIac:
        if (c == cmd::Se) {
          if (!sbOverflow_) {
            flushData(events);
            events.push_back(SubnegotiationEvent{sbOption_, std::move(sbData_)});
          }
          sbData_.clear();
          state_ = State::Data;
          if (stops_[sbOption_]) {
            flushData(events);
            return i + 1;
          }
        } else if (c == cmd::Iac) {
          sbAppend(ch);
          state_ = State::SbData;
        } else {
          // IAC without SE inside a subnegotiation: the peer never finished
          // it. Drop it and read the byte as the command it is.
          sbData_.clear();
          afterIac(c, events);
        }
        break;
      }
    }
    flushData(events);
    return input.size();
  }

  void Parser::afterIac(std::uint8_t c, std::vector<Event> &events) {
    state_ = State::Data;
    switch (c) {
    case cmd::Iac:
      data_.push_back('\xff');
      lastWasCr_ = false;
      break;
    case cmd::Will:
      state_ = State::Will;
      break;
    case cmd::Wont:
      state_ = State::Wont;
      break;
    case cmd::Do:
      state_ = State::Do;
      break;
    case cmd::Dont:
      state_ = State::Dont;
      break;
    case cmd::Sb:
      state_ = State::Sb;
      break;
    default:
      // 239..249 are commands; anything lower after IAC means nothing.
      if (c >= cmd::Eor && c != cmd::Se) {
        flushData(events);
        events.push_back(CommandEvent{c});
      }
      break;
    }
  }

  // RFC 1143 section 7, receiving WILL (remote side) or DO (local side).
  void Parser::receivePositive(Side side, std::uint8_t option,
                               std::vector<Event> &events,
                               std::string        &reply) {
    Half &h = half(side, option);
    switch (h.q) {
    case Q::No:
      if (allowed(side, option)) {
        h.q = Q::Yes;
        put(reply, cmd::Iac, positive(side), option);
      } else {
        put(reply, cmd::Iac, negative(side), option);
      }
      break;
    case Q::Yes:
      break;
    case Q::WantNo:
      // Our "off" was answered with "on": the peer is wrong; settle.
      if (h.opposite) {
        h.q        = Q::Yes;
        h.opposite = false;
      } else {
        h.q = Q::No;
      }
      break;
    case Q::WantYes:
      if (h.opposite) {
        h.q        = Q::WantNo;
        h.opposite = false;
        put(reply, cmd::Iac, negative(side), option);
      } else {
        h.q = Q::Yes;
      }
      break;
    }
    report(side, option, events);
  }

  // RFC 1143 section 7, receiving WONT (remote side) or DONT (local side).
  void Parser::receiveNegative(Side side, std::uint8_t option,
                               std::vector<Event> &events,
                               std::string        &reply) {
    Half &h = half(side, option);
    switch (h.q) {
    case Q::No:
      break;
    case Q::Yes:
      h.q = Q::No;
      put(reply, cmd::Iac, negative(side), option);
      break;
    case Q::WantNo:
      if (h.opposite) {
        h.q        = Q::WantYes;
        h.opposite = false;
        put(reply, cmd::Iac, positive(side), option);
      } else {
        h.q = Q::No;
      }
      break;
    case Q::WantYes:
      h.q        = Q::No;
      h.opposite = false;
      break;
    }
    report(side, option, events);
  }

  bool Parser::enable(Side side, std::uint8_t option, std::string &out) {
    Half &h = half(side, option);
    switch (h.q) {
    case Q::No:
      h.q = Q::WantYes;
      put(out, cmd::Iac, positive(side), option);
      return true;
    case Q::Yes:
      return false;
    case Q::WantNo:
      if (h.opposite)
        return false;
      h.opposite = true;
      return true;
    case Q::WantYes:
      if (!h.opposite)
        return false;
      h.opposite = false;
      return true;
    }
    return false;
  }

  bool Parser::disable(Side side, std::uint8_t option, std::string &out) {
    Half &h = half(side, option);
    switch (h.q) {
    case Q::No:
      return false;
    case Q::Yes:
      h.q = Q::WantNo;
      put(out, cmd::Iac, negative(side), option);
      return true;
    case Q::WantNo:
      if (!h.opposite)
        return false;
      h.opposite = false;
      return true;
    case Q::WantYes:
      if (h.opposite)
        return false;
      h.opposite = true;
      return true;
    }
    return false;
  }

  void Parser::report(Side side, std::uint8_t option,
                      std::vector<Event> &events) {
    Half      &h   = half(side, option);
    const bool now = h.q == Q::Yes;
    if (now != h.reported) {
      h.reported = now;
      events.push_back(OptionEvent{option, side, now});
    }
  }

  void Parser::flushData(std::vector<Event> &events) {
    if (data_.empty())
      return;
    events.push_back(DataEvent{std::move(data_)});
    data_.clear();
  }

  void Parser::sbAppend(char byte) {
    if (sbData_.size() < maxSubnegotiation)
      sbData_.push_back(byte);
    else
      sbOverflow_ = true;
  }

  void Parser::escape(std::string_view data, std::string &out) {
    for (const char c : data) {
      out.push_back(c);
      if (static_cast<std::uint8_t>(c) == cmd::Iac)
        out.push_back(c);
    }
  }

  void Parser::commandBytes(std::uint8_t command, std::string &out) {
    out.push_back(static_cast<char>(cmd::Iac));
    out.push_back(static_cast<char>(command));
  }

  void Parser::subnegotiationBytes(std::uint8_t option, std::string_view data,
                                   std::string &out) {
    put(out, cmd::Iac, cmd::Sb, option);
    escape(data, out);
    out.push_back(static_cast<char>(cmd::Iac));
    out.push_back(static_cast<char>(cmd::Se));
  }

}  // namespace telnet
