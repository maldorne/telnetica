#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "core/session/session.hpp"
#include "telnet/parser.hpp"
#include "telnet/payloads.hpp"

namespace {

  // The payload parsers must take anything: every subnegotiation goes
  // through all of them, whatever its option.
  void parsePayload(std::string_view payload) {
    if (const auto names = telnet::parseCharsetRequest(payload))
      for (const auto &name : *names)
        if (name.empty())
          __builtin_trap();  // empty names are left out
    (void)telnet::parseCharsetReply(payload);
    (void)telnet::parseNaws(payload);
    (void)telnet::parseTerminalTypeIs(payload);
    (void)telnet::isTerminalTypeSend(payload);
  }

}  // namespace

// Bytes from a server, as the client parses them. The first byte picks
// where to cut the rest in two: fed whole or in two pieces, the parser must
// ask to send exactly the same reply. The subnegotiations found, and the
// input itself, go through the payload parsers.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
  if (size == 0)
    return 0;
  const std::string_view input(reinterpret_cast<const char *>(data) + 1, size - 1);
  const std::size_t      cut = data[0] % (input.size() + 1);

  std::vector<telnet::Event> events;
  std::string                whole;
  telnet::Parser             one(telnetica::clientPolicy());
  one.feed(input, events, whole);
  for (const auto &event : events)
    if (const auto *sub = std::get_if<telnet::SubnegotiationEvent>(&event))
      parsePayload(sub->data);
  parsePayload(input);

  std::string    split;
  telnet::Parser two(telnetica::clientPolicy());
  events.clear();
  two.feed(input.substr(0, cut), events, split);
  two.feed(input.substr(cut), events, split);
  if (whole != split)
    __builtin_trap();
  return 0;
}
