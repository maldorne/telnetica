#include "telnet/payloads.hpp"

#include <algorithm>
#include <utility>

#include "telnet/protocol.hpp"

namespace telnet {

  namespace {

    void put16(std::string &out, unsigned value) {
      const unsigned v = std::min(value, 65535u);
      out.push_back(static_cast<char>(v >> 8));
      out.push_back(static_cast<char>(v & 0xFF));
    }

    std::uint16_t get16(std::string_view s, std::size_t at) {
      return static_cast<std::uint16_t>(
          (static_cast<unsigned char>(s[at]) << 8) |
          static_cast<unsigned char>(s[at + 1]));
    }

    bool startsWith(std::string_view payload, std::uint8_t code) {
      return !payload.empty() && static_cast<std::uint8_t>(payload[0]) == code;
    }

  }  // namespace

  std::string nawsPayload(unsigned width, unsigned height) {
    std::string out;
    put16(out, width);
    put16(out, height);
    return out;
  }

  std::optional<WindowSize> parseNaws(std::string_view payload) {
    if (payload.size() != 4)
      return std::nullopt;
    return WindowSize{get16(payload, 0), get16(payload, 2)};
  }

  bool isTerminalTypeSend(std::string_view payload) {
    return payload.size() == 1 && startsWith(payload, ttype::Send);
  }

  std::string terminalTypeIs(std::string_view name) {
    std::string out(1, static_cast<char>(ttype::Is));
    out += name;
    return out;
  }

  std::optional<std::string> parseTerminalTypeIs(std::string_view payload) {
    if (!startsWith(payload, ttype::Is))
      return std::nullopt;
    return std::string(payload.substr(1));
  }

  TerminalTypeCycle::TerminalTypeCycle(std::vector<std::string> names)
      : names_(std::move(names)) {}

  std::string_view TerminalTypeCycle::next() {
    if (names_.empty())
      return {};
    const std::string &name = names_[next_];
    if (next_ + 1 < names_.size())
      ++next_;
    return name;
  }

  void TerminalTypeCycle::reset() {
    next_ = 0;
  }

  std::optional<std::vector<std::string>>
  parseCharsetRequest(std::string_view payload) {
    if (!startsWith(payload, charset::Request))
      return std::nullopt;
    std::string_view                  rest   = payload.substr(1);
    static constexpr std::string_view ttable = "[TTABLE]";
    if (rest.starts_with(ttable)) {
      if (rest.size() < ttable.size() + 1)
        return std::nullopt;
      rest.remove_prefix(ttable.size() + 1);  // and the version byte
    }
    if (rest.empty())
      return std::nullopt;
    const char               separator = rest[0];
    std::vector<std::string> names;
    rest.remove_prefix(1);
    while (true) {
      const auto end  = rest.find(separator);
      const auto name = rest.substr(0, end);
      if (!name.empty())
        names.emplace_back(name);
      if (end == std::string_view::npos)
        break;
      rest.remove_prefix(end + 1);
    }
    return names;
  }

  std::string charsetRequest(std::initializer_list<std::string_view> names) {
    std::string out(1, static_cast<char>(charset::Request));
    for (const auto name : names) {
      out.push_back(';');
      out += name;
    }
    return out;
  }

  std::string charsetAccepted(std::string_view name) {
    std::string out(1, static_cast<char>(charset::Accepted));
    out += name;
    return out;
  }

  std::string charsetRejected() {
    return std::string(1, static_cast<char>(charset::Rejected));
  }

  std::optional<CharsetReply> parseCharsetReply(std::string_view payload) {
    if (startsWith(payload, charset::Accepted))
      return CharsetReply{true, std::string(payload.substr(1))};
    if (startsWith(payload, charset::Rejected))
      return CharsetReply{false, {}};
    return std::nullopt;
  }

}  // namespace telnet
