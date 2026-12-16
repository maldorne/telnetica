#pragma once

#include <cstdint>
#include <span>
#include <string_view>

namespace telnet {

  // A telnet option the library knows by name, with the document that
  // defines it.
  struct OptionInfo {
    std::uint8_t     code;
    std::string_view name;
    std::string_view spec;  // URL
  };

  // In code order.
  std::span<const OptionInfo> knownOptions();

  // nullptr for an option the library does not know.
  const OptionInfo *findOption(std::uint8_t code);

}  // namespace telnet
