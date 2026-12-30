#include "core/config/known_hosts.hpp"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <format>

#include "core/config/files.hpp"
#include "core/config/mud.hpp"
#include "core/config/toml_file.hpp"
#include "core/log/debug_log.hpp"
#include "core/text/fold.hpp"

namespace telnetica::config {

  namespace {

    // 32 bytes as upper-case hex pairs joined by colons.
    bool isFingerprint(std::string_view text) {
      if (text.size() != 32 * 3 - 1)
        return false;
      for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (i % 3 == 2) {
          if (c != ':')
            return false;
        } else if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'))) {
          return false;
        }
      }
      return true;
    }

    std::string upperAscii(std::string_view text) {
      std::string out(text);
      for (char &c : out)
        if (c >= 'a' && c <= 'z')
          c = static_cast<char>(c - 'a' + 'A');
      return out;
    }

    std::optional<toml::date> parseDate(std::string_view text) {
      try {
        const auto parsed = toml::parse("d = " + std::string(text));
        if (const auto d = parsed["d"].value<toml::date>())
          return d;
      } catch (const toml::parse_error &) {
      }
      return std::nullopt;
    }

    bool before(const KnownHost &a, const KnownHost &b) {
      return a.host != b.host ? a.host < b.host : a.port < b.port;
    }

  }  // namespace

  std::string today() {
    const std::time_t now = std::time(nullptr);
    std::tm           local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    return std::format("{:04}-{:02}-{:02}", local.tm_year + 1900,
                       local.tm_mon + 1, local.tm_mday);
  }

  KnownHosts::KnownHosts(std::filesystem::path file) : file_(std::move(file)) {}

  std::vector<ConfigProblem> KnownHosts::load() {
    std::vector<ConfigProblem> problems;
    std::vector<KnownHost>     hosts;
    const auto                 parsed = readToml(file_);
    bool                       broken = false;
    if (!parsed) {
      problems.push_back(parsed.error());
      broken = true;
    } else if (*parsed) {
      const toml::table &table   = **parsed;
      const auto         problem = [&](const toml::node *node, ProblemCode code,
                                       std::string detail = {}) {
        problems.push_back(ConfigProblem{
            .file   = file_,
            .line   = node ? static_cast<int>(node->source().begin.line) : 1,
            .code   = code,
            .detail = std::move(detail)});
      };
      if (const auto *servers = table["server"].as_array()) {
        for (const auto &node : *servers) {
          const auto *entry = node.as_table();
          if (!entry) {
            problem(&node, ProblemCode::WrongType, "server");
            continue;
          }
          const auto host = (*entry)["host"].value<std::string>();
          const auto port = (*entry)["port"].value<std::int64_t>();
          if (const auto ok =
                  checkAddress(host.value_or(std::string{}), port.value_or(0));
              !ok) {
            if (ok.error() == MudError::MissingHost)
              problem(entry->get("host") ? entry->get("host") : &node,
                      ProblemCode::MissingHost);
            else if (ok.error() == MudError::BadHost)
              problem(entry->get("host"), ProblemCode::BadHost);
            else
              problem(entry->get("port") ? entry->get("port") : &node,
                      ProblemCode::BadPort);
            continue;
          }
          const auto fingerprint = (*entry)["fingerprint"].value<std::string>();
          if (!fingerprint || !isFingerprint(upperAscii(*fingerprint))) {
            problem(entry->get("fingerprint") ? entry->get("fingerprint")
                                              : &node,
                    ProblemCode::BadValue, "server.fingerprint");
            continue;
          }
          KnownHost known;
          known.host        = lowerAscii(trimAscii(*host));
          known.port        = static_cast<std::uint16_t>(*port);
          known.fingerprint = upperAscii(*fingerprint);
          if (const auto d = (*entry)["first_seen"].value<toml::date>())
            known.firstSeen = std::format("{:04}-{:02}-{:02}", d->year,
                                          static_cast<int>(d->month),
                                          static_cast<int>(d->day));
          // A later entry for the same server replaces an earlier one.
          std::erase_if(hosts, [&](const KnownHost &h) {
            return h.host == known.host && h.port == known.port;
          });
          hosts.push_back(std::move(known));
        }
      } else if (table.contains("server")) {
        problem(table.get("server"), ProblemCode::WrongType, "server");
      }
    }
    std::ranges::sort(hosts, before);
    {
      std::lock_guard lock(mutex_);
      hosts_  = std::move(hosts);
      broken_ = broken;
    }
    notify();
    return problems;
  }

  std::optional<KnownHost> KnownHosts::find(std::string_view host,
                                            std::uint16_t    port) const {
    const std::string key = lowerAscii(trimAscii(host));
    std::lock_guard   lock(mutex_);
    for (const auto &h : hosts_)
      if (h.host == key && h.port == port)
        return h;
    return std::nullopt;
  }

  std::vector<KnownHost> KnownHosts::all() const {
    std::lock_guard lock(mutex_);
    return hosts_;
  }

  bool KnownHosts::add(KnownHost host) {
    host.host        = lowerAscii(trimAscii(host.host));
    host.fingerprint = upperAscii(host.fingerprint);
    if (host.firstSeen.empty())
      host.firstSeen = today();
    bool written = false;
    {
      std::lock_guard lock(mutex_);
      std::erase_if(hosts_, [&](const KnownHost &h) {
        return h.host == host.host && h.port == host.port;
      });
      hosts_.insert(std::ranges::upper_bound(hosts_, host, before),
                    std::move(host));
      written = write();
    }
    notify();
    return written;
  }

  bool KnownHosts::remove(std::string_view host, std::uint16_t port) {
    const std::string key     = lowerAscii(trimAscii(host));
    bool              written = false;
    {
      std::lock_guard lock(mutex_);
      const auto      gone = std::erase_if(hosts_, [&](const KnownHost &h) {
        return h.host == key && h.port == port;
      });
      if (gone == 0)
        return false;
      written = write();
    }
    notify();
    return written;
  }

  int KnownHosts::subscribe(Listener listener) {
    std::lock_guard lock(mutex_);
    const int       token = nextToken_++;
    listeners_.emplace_back(token, std::move(listener));
    return token;
  }

  void KnownHosts::unsubscribe(int token) {
    std::lock_guard lock(mutex_);
    std::erase_if(listeners_,
                  [token](const auto &l) { return l.first == token; });
  }

  bool KnownHosts::write() const {
    if (broken_)
      return false;
    toml::array servers;
    for (const auto &h : hosts_) {
      toml::table entry{{"host", h.host},
                        {"port", static_cast<std::int64_t>(h.port)},
                        {"fingerprint", h.fingerprint}};
      if (const auto d = parseDate(h.firstSeen))
        entry.insert("first_seen", *d);
      servers.push_back(std::move(entry));
    }
    toml::table table;
    if (!servers.empty())
      table.insert("server", std::move(servers));
    std::string error;
    if (!writeFileAtomic(file_, formatToml(table), &error)) {
      log::write("config", "could not write the known hosts: " + error);
      return false;
    }
    return true;
  }

  void KnownHosts::notify() {
    std::vector<Listener> listeners;
    {
      std::lock_guard lock(mutex_);
      for (const auto &[token, listener] : listeners_)
        listeners.push_back(listener);
    }
    for (const auto &listener : listeners)
      listener();
  }

}  // namespace telnetica::config
