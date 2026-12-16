#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/session/session.hpp"
#include "telnet/parser.hpp"

// Bytes from a server, as the client parses them. The first byte picks
// where to cut the rest in two: fed whole or in two pieces, the parser must
// ask to send exactly the same reply.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
  if (size == 0)
    return 0;
  const std::string_view input(reinterpret_cast<const char *>(data) + 1, size - 1);
  const std::size_t      cut = data[0] % (input.size() + 1);

  std::vector<telnet::Event> events;
  std::string                whole;
  telnet::Parser             one(telnetica::clientPolicy());
  one.feed(input, events, whole);

  std::string    split;
  telnet::Parser two(telnetica::clientPolicy());
  events.clear();
  two.feed(input.substr(0, cut), events, split);
  two.feed(input.substr(cut), events, split);
  if (whole != split)
    __builtin_trap();
  return 0;
}
