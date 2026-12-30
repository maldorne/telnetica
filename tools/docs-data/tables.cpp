#include "docs-data/tables.hpp"

#include <fstream>
#include <iterator>

#include "core/encoding/encoding.hpp"
#include "core/session/session.hpp"
#include "telnet/options.hpp"

namespace telnetica::docs {

  std::string encodingsTable() {
    std::string out = "| Encoding | Name | Also accepted |\n|---|---|---|\n";
    for (const auto &e : encoding::encodings()) {
      std::string      aliases;
      std::string_view rest = e.aliases;
      while (!rest.empty()) {
        const auto comma = rest.find(',');
        const auto alias = rest.substr(0, comma);
        if (!alias.empty())
          aliases += (aliases.empty() ? "`" : ", `") + std::string(alias) + "`";
        rest = comma == std::string_view::npos ? std::string_view() : rest.substr(comma + 1);
      }
      out += "| " + std::string(e.displayName) + " | `" + std::string(e.id) + "` | " +
             aliases + " |\n";
    }
    return out;
  }

  std::string telnetOptionsTable() {
    const telnet::Policy policy = clientPolicy();
    std::string          out    = "| Code | Option | Telnetica |\n|---|---|---|\n";
    for (const auto &o : telnet::knownOptions()) {
      const bool  remote = policy.remote[o.code];
      const bool  local  = policy.local[o.code];
      const char *status = remote && local ? "Accepted both ways"
                           : remote        ? "Accepted from the server"
                           : local         ? "Done by the client when asked"
                                           : "Refused";
      out += "| " + std::to_string(o.code) + " | [" + std::string(o.name) + "](" +
             std::string(o.spec) + ") | " + status + " |\n";
    }
    return out;
  }

  namespace {

    // The notices file after its first line, without its last line break;
    // empty when there is no file to read. Line ends become \n, since a
    // Windows checkout may have turned them into \r\n.
    std::string noticesBody(const std::filesystem::path &file) {
      if (file.empty())
        return {};
      std::ifstream in(file, std::ios::binary);
      if (!in)
        return {};
      std::string text{std::istreambuf_iterator<char>(in), {}};
      std::erase(text, '\r');
      const auto  eol = text.find('\n');
      if (eol == std::string::npos)
        return {};
      text.erase(0, eol + 1);
      if (text.ends_with('\n'))
        text.pop_back();
      return text;
    }

  }  // namespace

  std::string expandGenerated(std::string_view page, const std::filesystem::path &notices) {
    static constexpr std::string_view open = "<!-- generated:", close = " -->";
    std::string                       out;
    std::size_t                       at = 0;
    while (true) {
      const auto start = page.find(open, at);
      if (start == std::string_view::npos)
        break;
      const auto end = page.find(close, start);
      if (end == std::string_view::npos)
        break;
      const auto  name = page.substr(start + open.size(), end - start - open.size());
      std::string table;
      if (name == "encodings")
        table = encodingsTable();
      else if (name == "telnet-options")
        table = telnetOptionsTable();
      else if (name == "third-party-notices")
        table = noticesBody(notices) + '\n';
      out += page.substr(at, start - at);
      if (table.size() <= 1) {
        out += page.substr(start, end + close.size() - start);
      } else {
        table.pop_back();  // the marker's own line break follows
        out += table;
      }
      at = end + close.size();
    }
    out += page.substr(at);
    return out;
  }

}  // namespace telnetica::docs
