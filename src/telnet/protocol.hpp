#pragma once

#include <cstdint>

// Telnet command and option codes.
// Commands: RFC 854 (https://www.rfc-editor.org/rfc/rfc854) and RFC 885
// (EOR). Options: the IANA registry
// (https://www.iana.org/assignments/telnet-options/).
namespace telnet {

  namespace cmd {
    inline constexpr std::uint8_t Eor  = 239;
    inline constexpr std::uint8_t Se   = 240;
    inline constexpr std::uint8_t Nop  = 241;
    inline constexpr std::uint8_t Dm   = 242;
    inline constexpr std::uint8_t Brk  = 243;
    inline constexpr std::uint8_t Ip   = 244;
    inline constexpr std::uint8_t Ao   = 245;
    inline constexpr std::uint8_t Ayt  = 246;
    inline constexpr std::uint8_t Ec   = 247;
    inline constexpr std::uint8_t El   = 248;
    inline constexpr std::uint8_t Ga   = 249;
    inline constexpr std::uint8_t Sb   = 250;
    inline constexpr std::uint8_t Will = 251;
    inline constexpr std::uint8_t Wont = 252;
    inline constexpr std::uint8_t Do   = 253;
    inline constexpr std::uint8_t Dont = 254;
    inline constexpr std::uint8_t Iac  = 255;
  }  // namespace cmd

  namespace opt {
    inline constexpr std::uint8_t Binary          = 0;
    inline constexpr std::uint8_t Echo            = 1;
    inline constexpr std::uint8_t SuppressGoAhead = 3;
    inline constexpr std::uint8_t TerminalType    = 24;
    inline constexpr std::uint8_t EndOfRecord     = 25;
    inline constexpr std::uint8_t WindowSize      = 31;
    inline constexpr std::uint8_t NewEnviron      = 39;
    inline constexpr std::uint8_t Charset         = 42;
    inline constexpr std::uint8_t Msdp            = 69;
    inline constexpr std::uint8_t Mssp            = 70;
    inline constexpr std::uint8_t Mccp2           = 86;
    inline constexpr std::uint8_t Mccp3           = 87;
    inline constexpr std::uint8_t Gmcp            = 201;
  }  // namespace opt

  // TTYPE subnegotiation commands (RFC 1091).
  namespace ttype {
    inline constexpr std::uint8_t Is   = 0;
    inline constexpr std::uint8_t Send = 1;
  }  // namespace ttype

  // CHARSET subnegotiation commands (RFC 2066).
  namespace charset {
    inline constexpr std::uint8_t Request        = 1;
    inline constexpr std::uint8_t Accepted       = 2;
    inline constexpr std::uint8_t Rejected       = 3;
    inline constexpr std::uint8_t TtableIs       = 4;
    inline constexpr std::uint8_t TtableRejected = 5;
    inline constexpr std::uint8_t TtableAck      = 6;
    inline constexpr std::uint8_t TtableNak      = 7;
  }  // namespace charset

}  // namespace telnet
