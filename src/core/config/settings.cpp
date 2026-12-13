#include "core/config/settings.hpp"

#include <algorithm>
#include <utility>

#include "core/config/files.hpp"
#include "core/config/toml_file.hpp"
#include "core/encoding/encoding.hpp"

namespace telnetica::config {

  namespace {

    std::string canonicalEncoding(std::string_view name) {
      const auto *info = encoding::findEncoding(name);
      return std::string(info ? info->id : std::string_view("utf-8"));
    }

    void normalize(Settings &s) {
      s.fontSize = std::clamp(s.fontSize, kMinFontSize, kMaxFontSize);
      s.scrollbackLines =
          std::clamp(s.scrollbackLines, kMinScrollback, kMaxScrollback);
      if (s.language != "en" && s.language != "es")
        s.language.clear();
      s.defaultEncoding = canonicalEncoding(s.defaultEncoding);
      if (s.last && (s.last->host.empty() || s.last->port == 0))
        s.last.reset();
      if (s.last)
        s.last->encoding = canonicalEncoding(s.last->encoding);
    }

    Settings settingsFrom(const toml::table &t) {
      Settings s;
      if (auto v = t.at_path("appearance.preset").value<std::string>())
        s.preset = *v;
      if (auto v = t.at_path("appearance.font").value<std::string>())
        s.fontFamily = *v;
      if (auto v = t.at_path("appearance.size").value<std::int64_t>())
        s.fontSize = static_cast<int>(
            std::clamp<std::int64_t>(*v, kMinFontSize, kMaxFontSize));
      if (auto v = t.at_path("general.language").value<std::string>())
        s.language = *v;
      if (auto v = t.at_path("general.default_encoding").value<std::string>())
        s.defaultEncoding = *v;
      if (auto v = t.at_path("general.scrollback_lines").value<std::int64_t>())
        s.scrollbackLines = static_cast<std::size_t>(std::clamp<std::int64_t>(
            *v, static_cast<std::int64_t>(kMinScrollback),
            static_cast<std::int64_t>(kMaxScrollback)));
      if (auto v = t.at_path("general.local_echo").value<bool>())
        s.localEcho = *v;
      if (auto v = t.at_path("accessibility.announce_lines").value<bool>())
        s.announceLines = *v;
      if (const auto *last = t["last"].as_table()) {
        LastConnection l;
        l.mudId    = (*last)["mud"].value_or(std::string{});
        l.host     = (*last)["host"].value_or(std::string{});
        l.encoding = (*last)["encoding"].value_or(std::string{"utf-8"});
        const auto port = (*last)["port"].value<std::int64_t>();
        if (port && *port >= 1 && *port <= 65535)
          l.port = static_cast<std::uint16_t>(*port);
        s.last = std::move(l);
      }
      normalize(s);
      return s;
    }

  }  // namespace

  SettingsLoad loadSettings(const std::filesystem::path &file) {
    const auto parsed = readToml(file);
    if (!parsed)
      return {Settings{}, parsed.error()};
    if (!*parsed)
      return {Settings{}, std::nullopt};
    return {settingsFrom(**parsed), std::nullopt};
  }

  std::string formatSettings(const Settings &s) {
    toml::table t;
    t.insert("appearance", toml::table{{"preset", s.preset},
                                       {"font", s.fontFamily},
                                       {"size", s.fontSize}});
    t.insert("general",
             toml::table{{"language", s.language},
                         {"default_encoding", s.defaultEncoding},
                         {"scrollback_lines",
                          static_cast<std::int64_t>(s.scrollbackLines)},
                         {"local_echo", s.localEcho}});
    t.insert("accessibility", toml::table{{"announce_lines", s.announceLines}});
    if (s.last)
      t.insert("last", toml::table{{"mud", s.last->mudId},
                                   {"host", s.last->host},
                                   {"port", static_cast<std::int64_t>(s.last->port)},
                                   {"encoding", s.last->encoding}});
    return formatToml(t);
  }

  SettingsStore::SettingsStore(std::filesystem::path file)
      : file_(std::move(file)) {}

  std::optional<ConfigProblem> SettingsStore::load() {
    auto result = loadSettings(file_);
    settings_   = std::move(result.settings);
    broken_     = result.problem.has_value();
    return result.problem;
  }

  bool SettingsStore::update(const std::function<void(Settings &)> &change) {
    Settings next = settings_;
    change(next);
    normalize(next);
    if (next == settings_)
      return true;
    settings_ = std::move(next);
    const bool saved = broken_ || writeFileAtomic(file_, formatSettings(settings_));
    // Copied: a listener may subscribe or unsubscribe while being called.
    const auto listeners = listeners_;
    for (const auto &[token, listener] : listeners)
      listener(settings_);
    return saved;
  }

  int SettingsStore::subscribe(Listener listener) {
    const int token = nextToken_++;
    listeners_.emplace_back(token, std::move(listener));
    return token;
  }

  void SettingsStore::unsubscribe(int token) {
    std::erase_if(listeners_,
                  [token](const auto &entry) { return entry.first == token; });
  }

}  // namespace telnetica::config
