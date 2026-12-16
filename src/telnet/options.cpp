#include "telnet/options.hpp"

#include <algorithm>
#include <array>

#include "telnet/protocol.hpp"

namespace telnet {

  namespace {
    constexpr std::array<OptionInfo, 13> options = {{
        {opt::Binary, "Binary transmission", "https://www.rfc-editor.org/rfc/rfc856"},
        {opt::Echo, "Echo", "https://www.rfc-editor.org/rfc/rfc857"},
        {opt::SuppressGoAhead, "Suppress go-ahead", "https://www.rfc-editor.org/rfc/rfc858"},
        {opt::TerminalType, "Terminal type", "https://www.rfc-editor.org/rfc/rfc1091"},
        {opt::EndOfRecord, "End of record", "https://www.rfc-editor.org/rfc/rfc885"},
        {opt::WindowSize, "Window size (NAWS)", "https://www.rfc-editor.org/rfc/rfc1073"},
        {opt::NewEnviron, "New environment", "https://www.rfc-editor.org/rfc/rfc1572"},
        {opt::Charset, "Character set", "https://www.rfc-editor.org/rfc/rfc2066"},
        {opt::Msdp, "MSDP", "https://tintin.mudhalla.net/protocols/msdp/"},
        {opt::Mssp, "MSSP", "https://tintin.mudhalla.net/protocols/mssp/"},
        {opt::Mccp2, "MCCP2", "https://tintin.mudhalla.net/protocols/mccp/"},
        {opt::Mccp3, "MCCP3", "https://tintin.mudhalla.net/protocols/mccp/"},
        {opt::Gmcp, "GMCP", "https://tintin.mudhalla.net/protocols/gmcp/"},
    }};
  }  // namespace

  std::span<const OptionInfo> knownOptions() {
    return options;
  }

  const OptionInfo *findOption(std::uint8_t code) {
    const auto it = std::ranges::find(options, code, &OptionInfo::code);
    return it == options.end() ? nullptr : &*it;
  }

}  // namespace telnet
