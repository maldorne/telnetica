#include "core/directory/directory.hpp"

#include <algorithm>
#include <set>
#include <utility>

#include <boost/json.hpp>

#include "core/encoding/encoding.hpp"
#include "core/model/connect_form.hpp"
#include "core/net/transport_kind.hpp"
#include "core/text/fold.hpp"

namespace telnetica::directory {

  namespace json = boost::json;

  namespace {

    constexpr std::size_t kMaxName        = 80;   // characters
    constexpr std::size_t kMaxDescription = 500;  // characters

    bool isControl(unsigned char c) {
      return c < 0x20 || c == 0x7F;
    }

    // Characters (not bytes) in UTF-8 text.
    std::size_t length(std::string_view text) {
      return static_cast<std::size_t>(std::ranges::count_if(text, [](char c) {
        return (static_cast<unsigned char>(c) & 0xC0) != 0x80;
      }));
    }

    // The first `n` characters of UTF-8 text.
    std::string_view cut(std::string_view text, std::size_t n) {
      std::size_t seen = 0;
      for (std::size_t i = 0; i < text.size(); ++i)
        if ((static_cast<unsigned char>(text[i]) & 0xC0) != 0x80 && seen++ == n)
          return text.substr(0, i);
      return text;
    }

    // Runs of white space and control characters become one space, and
    // none is left at either end.
    std::string oneLine(std::string_view text) {
      std::string out;
      bool        space = false;
      for (const char c : text) {
        if (c == ' ' || isControl(static_cast<unsigned char>(c))) {
          space = true;
          continue;
        }
        if (space && !out.empty())
          out += ' ';
        space = false;
        out += c;
      }
      return out;
    }

    bool hasControl(std::string_view text) {
      return std::ranges::any_of(text, [](char c) {
        return isControl(static_cast<unsigned char>(c));
      });
    }

    // A loose BCP 47 check: a 2 or 3 letter language, then subtags of 1 to
    // 8 letters or digits ("es", "en-GB", "zh-Hant-TW").
    bool isLanguageTag(std::string_view tag) {
      std::size_t start = 0;
      bool        first = true;
      while (start <= tag.size()) {
        const auto       dash = tag.find('-', start);
        std::string_view part = tag.substr(start, dash == std::string_view::npos
                                                      ? std::string_view::npos
                                                      : dash - start);
        const auto       alpha = [](char c) {
          return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        };
        const auto alnum = [&](char c) {
          return alpha(c) || (c >= '0' && c <= '9');
        };
        if (first) {
          if (part.size() < 2 || part.size() > 3 ||
              !std::ranges::all_of(part, alpha))
            return false;
        } else if (part.empty() || part.size() > 8 ||
                   !std::ranges::all_of(part, alnum)) {
          return false;
        }
        first = false;
        if (dash == std::string_view::npos)
          return true;
        start = dash + 1;
      }
      return false;
    }

    bool isWebsite(std::string_view url) {
      const std::string lower = lowerAscii(url);
      const bool        https = lower.starts_with("https://");
      if (!https && !lower.starts_with("http://"))
        return false;
      const std::size_t rest = https ? 8 : 7;
      return url.size() > rest && url[rest] != '/' &&
             url.find(' ') == std::string_view::npos && !hasControl(url);
    }

    // A port, 1 to 65535, written as a JSON integer.
    std::optional<std::uint16_t> portOf(const json::value &v) {
      std::int64_t n = 0;
      if (v.is_int64())
        n = v.get_int64();
      else if (v.is_uint64() && v.get_uint64() <= 65535)
        n = static_cast<std::int64_t>(v.get_uint64());
      else
        return std::nullopt;
      if (n < 1 || n > 65535)
        return std::nullopt;
      return static_cast<std::uint16_t>(n);
    }

    // The fields a wss:// URL is made of, or nothing when it is not one
    // Telnetica can connect to.
    std::optional<FormFields> wssFields(std::string_view url) {
      FormFields typed;
      typed.host        = std::string(url);
      const auto spread = spreadUrl(typed);
      if (!spread || spread->transport != TransportKind::Wss ||
          !connectOptionsFrom(*spread))
        return std::nullopt;
      return spread;
    }

    class EntryReader {
    public:
      EntryReader(std::size_t index, std::vector<Problem> &problems)
          : index_(index), problems_(problems) {}

      std::optional<Entry> read(const json::value &value) {
        const json::object *o = value.if_object();
        if (!o) {
          note("the entry is not an object: skipped");
          return std::nullopt;
        }
        Entry              e;
        const json::value *name = o->if_contains("name");
        if (name && name->is_string()) {
          const std::string_view text = trimAscii(name->get_string());
          if (!text.empty() && !hasControl(text) && length(text) <= kMaxName)
            e.name = std::string(text);
        }
        if (e.name.empty()) {
          note("name: missing, empty, too long or not text: skipped");
          return std::nullopt;
        }
        name_                     = e.name;
        const json::value *host   = o->if_contains("host");
        const json::value *port   = o->if_contains("port");
        const auto         number = port ? portOf(*port) : std::nullopt;
        if (!host || !host->is_string() ||
            !config::checkAddress(host->get_string(), 1)) {
          note("host: missing or not a host name or address: skipped");
          return std::nullopt;
        }
        if (!number) {
          note("port: missing or not a number from 1 to 65535: skipped");
          return std::nullopt;
        }
        e.host = std::string(trimAscii(host->get_string()));
        e.port = *number;

        if (const auto *v = o->if_contains("tls_port")) {
          if (const auto tls = portOf(*v))
            e.tlsPort = *tls;
          else
            note("tls_port: not a number from 1 to 65535: left out");
        }
        if (const auto *v = o->if_contains("wss_url")) {
          if (v->is_string() && wssFields(v->get_string()))
            e.wssUrl = std::string(trimAscii(v->get_string()));
          else
            note("wss_url: not a wss:// address: left out");
        }
        if (const auto *v = o->if_contains("encoding")) {
          const auto *info = v->is_string()
                                 ? encoding::findEncoding(v->get_string())
                                 : nullptr;
          if (info)
            e.encoding = std::string(info->id);
          else
            note("encoding: not one Telnetica knows: left out");
        }
        if (const auto *v = o->if_contains("language")) {
          if (v->is_string() && isLanguageTag(v->get_string()))
            e.language = std::string(v->get_string());
          else
            note("language: not a BCP 47 language tag: left out");
        }
        if (const auto *v = o->if_contains("website")) {
          if (v->is_string() && isWebsite(trimAscii(v->get_string())))
            e.website = std::string(trimAscii(v->get_string()));
          else
            note("website: not an http:// or https:// address: left out");
        }
        if (const auto *v = o->if_contains("description")) {
          if (!v->is_string()) {
            note("description: not text: left out");
          } else {
            e.description = oneLine(v->get_string());
            if (length(e.description) > kMaxDescription) {
              e.description = std::string(cut(e.description, kMaxDescription));
              note("description: longer than 500 characters: cut");
            }
          }
        }
        if (const auto *v = o->if_contains("tags"))
          readTags(*v, e.tags);
        return e;
      }

    private:
      void readTags(const json::value &v, std::vector<std::string> &tags) {
        const json::array *list = v.if_array();
        if (!list) {
          note("tags: not a list: left out");
          return;
        }
        std::set<std::string> seen;
        bool                  bad = false;
        for (const auto &item : *list) {
          const std::string_view text = item.is_string()
                                            ? trimAscii(item.get_string())
                                            : std::string_view();
          if (text.empty() || hasControl(text)) {
            bad = true;
            continue;
          }
          if (seen.insert(foldForSearch(text)).second)
            tags.emplace_back(text);
        }
        if (bad)
          note("tags: some are empty or not text: left out");
      }

      void note(std::string message) {
        problems_.push_back({index_, name_, std::move(message)});
      }

      std::size_t           index_;
      std::vector<Problem> &problems_;
      std::string           name_;
    };

  }  // namespace

  std::expected<Directory, DocumentError> parse(std::string_view text) {
    boost::system::error_code ec;
    const json::value         doc = json::parse(text, ec);
    if (ec)
      return std::unexpected(DocumentError::NotJson);
    const json::object *root = doc.if_object();
    if (!root)
      return std::unexpected(DocumentError::BadShape);
    const json::value *schema = root->if_contains("schema");
    if (!schema || !(schema->is_int64() || schema->is_uint64()))
      return std::unexpected(DocumentError::BadShape);
    if (schema->is_uint64() ||
        (schema->is_int64() && schema->get_int64() > kSchema))
      return std::unexpected(DocumentError::NewerSchema);
    if (schema->get_int64() != kSchema)
      return std::unexpected(DocumentError::BadShape);
    const json::value *muds = root->if_contains("muds");
    if (!muds || !muds->is_array())
      return std::unexpected(DocumentError::BadShape);

    Directory             out;
    std::set<std::string> names;
    const auto           &list = muds->get_array();
    for (std::size_t i = 0; i < list.size(); ++i) {
      EntryReader reader(i, out.problems);
      auto        entry = reader.read(list[i]);
      if (!entry)
        continue;
      if (!names.insert(foldForSearch(entry->name)).second) {
        out.problems.push_back(
            {i, entry->name,
             "name: the same name as an earlier entry: skipped"});
        continue;
      }
      out.muds.push_back(std::move(*entry));
    }
    std::ranges::stable_sort(out.muds, [](const Entry &a, const Entry &b) {
      return foldForSearch(a.name) < foldForSearch(b.name);
    });
    return out;
  }

  bool matches(const Entry &entry, std::string_view query) {
    std::string haystack =
        entry.name + ' ' + entry.language + ' ' + entry.description;
    for (const auto &tag : entry.tags)
      haystack += ' ' + tag;
    haystack                = foldForSearch(haystack);
    const std::string words = foldForSearch(query);
    std::size_t       at    = 0;
    while (at < words.size()) {
      const auto start = words.find_first_not_of(" \t", at);
      if (start == std::string::npos)
        break;
      const auto end  = words.find_first_of(" \t", start);
      const auto word = std::string_view(words).substr(
          start, end == std::string::npos ? std::string::npos : end - start);
      if (haystack.find(word) == std::string::npos)
        return false;
      at = end == std::string::npos ? words.size() : end;
    }
    return true;
  }

  config::Mud mudFor(const Entry &entry, std::string_view defaultEncoding) {
    FormFields f;
    f.name = entry.name;
    f.host = entry.host;
    f.port = std::to_string(entry.port);
    f.encoding =
        entry.encoding.empty() ? std::string(defaultEncoding) : entry.encoding;
    if (const auto wss = wssFields(entry.wssUrl);
        wss && transportAvailable(TransportKind::Wss)) {
      f.transport = TransportKind::Wss;
      f.host      = wss->host;
      f.port      = wss->port;
      f.path      = wss->path;
    } else if (entry.tlsPort && transportAvailable(TransportKind::Tls)) {
      f.transport = TransportKind::Tls;
      f.port      = std::to_string(*entry.tlsPort);
    }
    auto mud = mudFrom(f);
    if (!mud) {
      // Checked when the entry was read: only the plain address is left.
      f.transport = TransportKind::Telnet;
      f.host      = entry.host;
      f.port      = std::to_string(entry.port);
      f.path.clear();
      mud = mudFrom(f);
    }
    config::Mud out = mud ? *mud : config::Mud{};
    out.notes       = entry.description;
    if (!entry.website.empty())
      out.notes += (out.notes.empty() ? "" : "\n") + entry.website;
    return out;
  }

}  // namespace telnetica::directory
