#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "telnet/protocol.hpp"

namespace telnet {

  // Which end of the connection performs an option. Local: this end (we
  // send WILL/WONT, the peer sends DO/DONT). Remote: the peer (it sends
  // WILL/WONT, we send DO/DONT).
  enum class Side : std::uint8_t {
    Local,
    Remote
  };

  // Which options this end agrees to when the peer asks. Everything not
  // allowed is refused.
  struct Policy {
    std::array<bool, 256> local{};
    std::array<bool, 256> remote{};

    Policy &allow(Side side, std::uint8_t option);
  };

  struct DataEvent {
    std::string bytes;
    bool        operator==(const DataEvent &) const = default;
  };

  struct CommandEvent {
    std::uint8_t command = 0;
    bool         operator==(const CommandEvent &) const = default;
  };

  // An option changed state. Emitted when negotiation completes, not when
  // this end merely asks.
  struct OptionEvent {
    std::uint8_t option = 0;
    Side         side   = Side::Local;
    bool         enabled = false;
    bool         operator==(const OptionEvent &) const = default;
  };

  struct SubnegotiationEvent {
    std::uint8_t option = 0;
    std::string  data;
    bool         operator==(const SubnegotiationEvent &) const = default;
  };

  using Event =
      std::variant<DataEvent, CommandEvent, OptionEvent, SubnegotiationEvent>;

  // Telnet protocol state for one connection, either end. Bytes go in
  // through feed(); events and the bytes to send back come out. No I/O.
  class Parser {
  public:
    explicit Parser(Policy policy);

    // Consumes input. Appends events in stream order and any automatic
    // negotiation answers to `reply`, which the caller must send. Returns
    // the bytes read: all of them, unless a subnegotiation set with
    // stopAfter() ended inside `input`; then the rest is left to the caller.
    std::size_t feed(std::string_view input, std::vector<Event> &events,
                     std::string &reply);

    // feed() stops right after every subnegotiation for `option`, so the
    // caller can change how the bytes that follow are read (MCCP2 and MCCP3
    // compress everything after their start).
    void stopAfter(std::uint8_t option);

    // Asks for an option to be turned on or off. Appends the request to
    // `out` when one must be sent. False when the request makes no sense in
    // the current state (already on, already asked).
    bool enable(Side side, std::uint8_t option, std::string &out);
    bool disable(Side side, std::uint8_t option, std::string &out);
    bool enabled(Side side, std::uint8_t option) const;

    // Bytes for sending: data with IAC doubled, a bare command, and a
    // complete subnegotiation.
    static void escape(std::string_view data, std::string &out);
    static void commandBytes(std::uint8_t command, std::string &out);
    static void subnegotiationBytes(std::uint8_t option, std::string_view data,
                                    std::string &out);

    // Longest subnegotiation kept; longer ones are dropped whole.
    static constexpr std::size_t maxSubnegotiation = 65536;

  private:
    // RFC 1143 option states and queue bit.
    enum class Q : std::uint8_t {
      No,
      Yes,
      WantNo,
      WantYes
    };

    struct Half {
      Q    q        = Q::No;
      bool opposite = false;
      bool reported = false;
    };

    struct OptionState {
      Half us;
      Half him;
    };

    enum class State : std::uint8_t {
      Data,
      Iac,
      Will,
      Wont,
      Do,
      Dont,
      Sb,
      SbData,
      SbIac
    };

    Half &half(Side side, std::uint8_t option);
    bool  allowed(Side side, std::uint8_t option) const;
    void  afterIac(std::uint8_t byte, std::vector<Event> &events);
    void  receivePositive(Side side, std::uint8_t option,
                          std::vector<Event> &events, std::string &reply);
    void  receiveNegative(Side side, std::uint8_t option,
                          std::vector<Event> &events, std::string &reply);
    void  report(Side side, std::uint8_t option, std::vector<Event> &events);
    void  flushData(std::vector<Event> &events);
    void  sbAppend(char byte);

    Policy                      policy_;
    std::array<bool, 256>        stops_{};
    std::array<OptionState, 256> options_{};
    State                       state_ = State::Data;
    std::string                 data_;
    std::uint8_t                sbOption_ = 0;
    std::string                 sbData_;
    bool                        sbOverflow_ = false;
    bool                        lastWasCr_  = false;
  };

}  // namespace telnet
