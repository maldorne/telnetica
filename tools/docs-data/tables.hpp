#pragma once

#include <string>
#include <string_view>

namespace telnetica::docs {

  // Markdown tables made from the code's own registries.
  std::string encodingsTable();
  std::string telnetOptionsTable();

  // `page` with each <!-- generated:NAME --> marker replaced by its table
  // (encodings, telnet-options). Unknown names are left as they are.
  std::string expandGenerated(std::string_view page);

}  // namespace telnetica::docs
