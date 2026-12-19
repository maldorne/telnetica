#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace telnetica::docs {

  // Markdown tables made from the code's own registries.
  std::string encodingsTable();
  std::string telnetOptionsTable();

  // `page` with each <!-- generated:NAME --> marker replaced by its table
  // (encodings, telnet-options) or, for third-party-notices, by the
  // `notices` file without its first line (the page has its own title).
  // Unknown names, and the notices marker with no readable file, are left
  // as they are.
  std::string expandGenerated(std::string_view page,
                              const std::filesystem::path &notices = {});

}  // namespace telnetica::docs
