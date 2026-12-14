#include "core/session/history_file.hpp"

#include "core/config/files.hpp"
#include "core/config/mud.hpp"

namespace telnetica {

  std::vector<std::string> loadHistory(const std::filesystem::path &file) {
    std::vector<std::string> entries;
    const auto               content = config::readFile(file);
    if (!content)
      return entries;
    std::string_view rest = *content;
    while (!rest.empty()) {
      const auto       end  = rest.find('\n');
      std::string_view line = rest.substr(0, end);
      rest = end == std::string_view::npos ? std::string_view() : rest.substr(end + 1);
      if (!line.empty() && line.back() == '\r')
        line.remove_suffix(1);
      if (!line.empty())
        entries.emplace_back(line);
    }
    return entries;
  }

  bool saveHistory(const std::filesystem::path &file, const History &history) {
    std::string content;
    for (const auto &entry : history.entries())
      if (entry.find_first_of("\r\n") == std::string::npos)
        content += entry + '\n';
    return config::writeFileAtomic(file, content);
  }

  std::string historyKey(std::string_view mudId, std::string_view host,
                         std::uint16_t port) {
    if (!mudId.empty())
      return std::string(mudId);
    return "host-" + config::slugify(host) + "-" + std::to_string(port);
  }

}  // namespace telnetica
