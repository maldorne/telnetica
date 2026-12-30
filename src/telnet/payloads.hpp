#pragma once

#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Subnegotiation payloads: what goes between IAC SB <option> and IAC SE,
// unescaped. Build them here and send them with
// Parser::subnegotiationBytes; parse what a SubnegotiationEvent carries.
namespace telnet {

  // NAWS (RFC 1073): width and height in character cells, each a 16-bit
  // big-endian number. Larger values are sent as 65535.
  std::string nawsPayload(unsigned width, unsigned height);

  struct WindowSize {
    std::uint16_t width  = 0;
    std::uint16_t height = 0;
  };

  std::optional<WindowSize> parseNaws(std::string_view payload);

  // TTYPE (RFC 1091). The server asks with SEND, the client answers IS and
  // a name.
  bool                       isTerminalTypeSend(std::string_view payload);
  std::string                terminalTypeIs(std::string_view name);
  std::optional<std::string> parseTerminalTypeIs(std::string_view payload);

  // The names a client gives to successive SENDs: each in turn, then the
  // last one again, so the server can tell the list has ended (as MTTS
  // describes it).
  class TerminalTypeCycle {
  public:
    explicit TerminalTypeCycle(std::vector<std::string> names);

    std::string_view next();
    void             reset();

  private:
    std::vector<std::string> names_;
    std::size_t              next_ = 0;
  };

  // CHARSET (RFC 2066). A REQUEST names the charsets the sender can use, in
  // its order of preference: nullopt when the payload is no well-formed
  // REQUEST. A translation table version, if present, is skipped (tables
  // are not supported). Empty names are left out.
  std::optional<std::vector<std::string>>
              parseCharsetRequest(std::string_view payload);
  std::string charsetRequest(std::initializer_list<std::string_view> names);
  std::string charsetAccepted(std::string_view name);
  std::string charsetRejected();

  struct CharsetReply {
    bool        accepted = false;
    std::string charset;  // the chosen one when accepted
  };

  std::optional<CharsetReply> parseCharsetReply(std::string_view payload);

}  // namespace telnet
