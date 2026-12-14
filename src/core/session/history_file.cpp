#include "core/session/history_file.hpp"

#include <algorithm>
#include <cstdio>
#include <deque>
#include <fstream>
#include <iterator>
#include <optional>

#ifndef _WIN32
#include <sys/stat.h>
#endif

#include "core/config/files.hpp"
#include "core/config/mud.hpp"
#include "core/encoding/utf8.hpp"

namespace telnetica {

  namespace {

    // The last `limit` bytes of `file`, starting after the first line break
    // when the file is longer, so no cut line is kept. Nothing when missing.
    std::optional<std::string> readTail(const std::filesystem::path &file,
                                        std::size_t                  limit) {
      std::ifstream in(file, std::ios::binary | std::ios::ate);
      if (!in)
        return std::nullopt;
      const std::streamoff size = in.tellg();
      if (size < 0)
        return std::nullopt;
      const bool cut = static_cast<std::uintmax_t>(size) > limit;
      // One byte more than the limit, to see whether the cut falls right
      // after a line break.
      const std::streamoff start =
          cut ? size - static_cast<std::streamoff>(limit) - 1 : 0;
      in.seekg(start);
      std::string content(static_cast<std::size_t>(size - start), '\0');
      in.read(content.data(), static_cast<std::streamsize>(content.size()));
      content.resize(static_cast<std::size_t>(in.gcount()));
      if (in.bad())
        return std::nullopt;
      if (cut) {
        const auto end = content.find('\n');
        content.erase(0, end == std::string::npos ? content.size() : end + 1);
      }
      return content;
    }

    bool validUtf8(std::string_view text) {
      static constexpr std::string_view kReplacement = "\xEF\xBF\xBD";
      for (std::size_t pos = 0; pos < text.size();) {
        const std::size_t start = pos;
        if (utf8::next(text, pos) == U'\uFFFD' &&
            text.substr(start, pos - start) != kReplacement)
          return false;
      }
      return true;
    }

    std::uint64_t fnv1a64(std::string_view text) {
      std::uint64_t hash = 0xcbf29ce484222325ull;
      for (const char c : text) {
        hash ^= static_cast<unsigned char>(c);
        hash *= 0x100000001b3ull;
      }
      return hash;
    }

    // Makes an existing history folder, and its hosts/ folder, owner-only:
    // they may predate private writes. Nothing above them is touched, and
    // failures are ignored since the write itself still decides the result.
    void tightenHistoryFolders(const std::filesystem::path &file) {
#ifndef _WIN32
      std::filesystem::path dir = file.parent_path();
      if (dir.filename() == "hosts" &&
          dir.parent_path().filename() == "history") {
        ::chmod(dir.c_str(), 0700);
        dir = dir.parent_path();
      }
      if (dir.filename() == "history")
        ::chmod(dir.c_str(), 0700);
#else
      (void)file;
#endif
    }

  }  // namespace

  std::vector<std::string> loadHistory(const std::filesystem::path &file,
                                       std::size_t                  capacity) {
    std::deque<std::string> entries;
    const auto              content = readTail(file, kHistoryReadLimit);
    if (!content || capacity == 0)
      return {};
    std::string_view rest = *content;
    while (!rest.empty()) {
      const auto       end  = rest.find('\n');
      std::string_view line = rest.substr(0, end);
      rest = end == std::string_view::npos ? std::string_view() : rest.substr(end + 1);
      if (!line.empty() && line.back() == '\r')
        line.remove_suffix(1);
      if (line.empty() || !validUtf8(line))
        continue;
      entries.emplace_back(line);
      if (entries.size() > capacity)
        entries.pop_front();
    }
    return {std::make_move_iterator(entries.begin()),
            std::make_move_iterator(entries.end())};
  }

  bool saveHistory(const std::filesystem::path &file, const History &history) {
    std::string content;
    for (const auto &entry : history.entries())
      if (entry.find_first_of("\r\n") == std::string::npos)
        content += entry + '\n';
    tightenHistoryFolders(file);
    return config::writeFileAtomic(file, content, nullptr,
                                   config::FileAccess::Private);
  }

  std::filesystem::path historyFile(std::string_view mudId,
                                    std::string_view host, std::uint16_t port) {
    if (!mudId.empty())
      return std::string(mudId) + ".txt";
    std::string exact(host);
    std::ranges::transform(exact, exact.begin(), [](char c) {
      return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    });
    exact += ':' + std::to_string(port);
    const std::uint64_t hash = fnv1a64(exact);
    char                hex[9];
    std::snprintf(hex, sizeof hex, "%08x",
                  static_cast<unsigned>((hash ^ (hash >> 32)) & 0xffffffffu));
    std::string slug = config::slugify(host);
    if (slug.empty())
      slug = "host";
    return std::filesystem::path("hosts") /
           (slug + "-" + std::to_string(port) + "-" + hex + ".txt");
  }

}  // namespace telnetica
