#include "core/config/settings.hpp"

#include <algorithm>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>

#include "core/config/files.hpp"
#include "core/config/mud.hpp"
#include "core/config/toml_file.hpp"
#include "core/encoding/encoding.hpp"

namespace telnetica::config {

  namespace {

    // The preset that became an option: it loads as Night with increased
    // contrast.
    constexpr std::string_view kRetiredHighContrast = "high-contrast";

    constexpr std::string_view contrastWord(Contrast c) {
      switch (c) {
      case Contrast::On:
        return "on";
      case Contrast::Off:
        return "off";
      case Contrast::System:
        break;
      }
      return "system";
    }

    std::optional<Contrast> contrastFrom(std::string_view word) {
      for (const auto c : {Contrast::System, Contrast::On, Contrast::Off})
        if (contrastWord(c) == word)
          return c;
      return std::nullopt;
    }

    std::string canonicalEncoding(std::string_view name) {
      const auto *info = encoding::findEncoding(name);
      return std::string(info ? info->id : std::string_view("utf-8"));
    }

    void normalize(Settings &s) {
      if (s.preset == kRetiredHighContrast) {
        s.preset   = "night";
        s.contrast = Contrast::On;
      }
      s.fontSize = std::clamp(s.fontSize, kMinFontSize, kMaxFontSize);
      s.scrollbackLines =
          std::clamp(s.scrollbackLines, kMinScrollback, kMaxScrollback);
      s.agentPort = std::clamp(s.agentPort, kMinAgentPort, kMaxAgentPort);
      if (s.language != "en" && s.language != "es")
        s.language.clear();
      s.defaultEncoding = canonicalEncoding(s.defaultEncoding);
      if (s.last && (s.last->host.empty() || s.last->port == 0))
        s.last.reset();
      if (s.last)
        s.last->encoding = canonicalEncoding(s.last->encoding);
    }

    // Reads the values of the settings file. A value of the wrong type is
    // left at its default and reported.
    class Reader {
    public:
      Reader(const toml::table &table, const std::filesystem::path &file,
             std::vector<ConfigProblem> &problems)
          : table_(table), file_(file), problems_(problems) {}

      // The value at `key` ("section.name"), if present and of type T.
      template <typename T> std::optional<T> get(std::string_view key) {
        const toml::node *node = table_.at_path(key).node();
        if (!node)
          return std::nullopt;
        if (auto v = node->value<T>())
          return v;
        problems_.push_back(ConfigProblem{
            .file     = file_,
            .line     = static_cast<int>(node->source().begin.line),
            .code     = ProblemCode::WrongType,
            .detail   = std::string(key),
            .expected = valueType<T>()});
        return std::nullopt;
      }

      // Reports the value at `key` as one it does not know.
      void unknownValue(std::string_view key) {
        const toml::node *node = table_.at_path(key).node();
        problems_.push_back(ConfigProblem{
            .file   = file_,
            .line   = node ? static_cast<int>(node->source().begin.line) : 0,
            .code   = ProblemCode::BadValue,
            .detail = std::string(key)});
      }

      bool hasTable(std::string_view key) const {
        return table_.at_path(key).is_table();
      }

    private:
      template <typename T> static ValueType valueType() {
        if constexpr (std::is_same_v<T, bool>)
          return ValueType::Boolean;
        else if constexpr (std::is_same_v<T, std::int64_t>)
          return ValueType::Integer;
        else
          return ValueType::String;
      }

      const toml::table           &table_;
      const std::filesystem::path &file_;
      std::vector<ConfigProblem>  &problems_;
    };

    Settings settingsFrom(Reader &r) {
      Settings s;
      if (auto v = r.get<std::string>("appearance.preset"))
        s.preset = *v;
      if (auto v = r.get<std::string>("appearance.font"))
        s.fontFamily = *v;
      if (auto v = r.get<std::int64_t>("appearance.size"))
        s.fontSize = static_cast<int>(
            std::clamp<std::int64_t>(*v, kMinFontSize, kMaxFontSize));
      if (auto v = r.get<std::string>("general.language"))
        s.language = *v;
      if (auto v = r.get<std::string>("general.default_encoding"))
        s.defaultEncoding = *v;
      if (auto v = r.get<std::int64_t>("general.scrollback_lines"))
        s.scrollbackLines = static_cast<std::size_t>(std::clamp<std::int64_t>(
            *v, static_cast<std::int64_t>(kMinScrollback),
            static_cast<std::int64_t>(kMaxScrollback)));
      if (auto v = r.get<bool>("general.local_echo"))
        s.localEcho = *v;
      if (auto v = r.get<bool>("general.check_updates"))
        s.checkUpdates = *v;
      if (auto v = r.get<bool>("logging.every_session"))
        s.logSessions = *v;
      if (auto v = r.get<bool>("agents.enabled"))
        s.agentsEnabled = *v;
      if (auto v = r.get<std::int64_t>("agents.port"))
        s.agentPort = static_cast<int>(
            std::clamp<std::int64_t>(*v, kMinAgentPort, kMaxAgentPort));
      if (auto v = r.get<bool>("agents.notice_shown"))
        s.agentsNoticeShown = *v;
      if (auto v = r.get<bool>("accessibility.announce_lines"))
        s.announceLines = *v;
      if (auto v = r.get<std::string>("accessibility.contrast")) {
        if (const auto c = contrastFrom(*v))
          s.contrast = *c;
        else
          r.unknownValue("accessibility.contrast");
      }
      if (r.hasTable("last")) {
        LastConnection l;
        l.mudId    = r.get<std::string>("last.mud").value_or("");
        l.host     = r.get<std::string>("last.host").value_or("");
        l.encoding = r.get<std::string>("last.encoding").value_or("utf-8");
        // An unknown word is reported; the form then shows Telnet, in plain
        // sight.
        if (auto v = r.get<std::string>("last.transport")) {
          if (const auto kind = transportFromId(*v))
            l.transport = *kind;
          else
            r.unknownValue("last.transport");
        }
        if (isWebSocket(l.transport))
          if (const auto path =
                  normalizePath(r.get<std::string>("last.path").value_or("/")))
            l.path = *path;
        l.character     = r.get<std::string>("last.character").value_or("");
        const auto port = r.get<std::int64_t>("last.port");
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
      return {Settings{}, {parsed.error()}, true};
    if (!*parsed)
      return {};
    SettingsLoad load;
    Reader       reader(**parsed, file, load.problems);
    load.settings = settingsFrom(reader);
    return load;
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
                         {"local_echo", s.localEcho},
                         {"check_updates", s.checkUpdates}});
    t.insert("logging", toml::table{{"every_session", s.logSessions}});
    t.insert("agents", toml::table{{"enabled", s.agentsEnabled},
                                   {"port", s.agentPort},
                                   {"notice_shown", s.agentsNoticeShown}});
    t.insert("accessibility", toml::table{{"announce_lines", s.announceLines},
                                          {"contrast", contrastWord(s.contrast)}});
    if (s.last) {
      toml::table last{{"mud", s.last->mudId},
                       {"host", s.last->host},
                       {"port", static_cast<std::int64_t>(s.last->port)},
                       {"encoding", s.last->encoding},
                       {"transport", transportId(s.last->transport)}};
      if (isWebSocket(s.last->transport))
        last.insert("path", s.last->path);
      if (!s.last->character.empty())
        last.insert("character", s.last->character);
      t.insert("last", std::move(last));
    }
    return formatToml(t);
  }

  SettingsStore::SettingsStore(std::filesystem::path file)
      : file_(std::move(file)) {}

  std::vector<ConfigProblem> SettingsStore::load() {
    auto result = loadSettings(file_);
    settings_   = std::move(result.settings);
    broken_     = result.broken;
    return std::move(result.problems);
  }

  bool SettingsStore::update(const std::function<void(Settings &)> &change) {
    Settings next = settings_;
    change(next);
    normalize(next);
    if (next == settings_)
      return true;
    settings_ = std::move(next);
    const bool saved = broken_ || writeFileAtomic(file_, formatSettings(settings_));
    // A listener may subscribe or unsubscribe others while being called:
    // only those subscribed now are called, and each only while still
    // subscribed.
    std::vector<int> tokens;
    tokens.reserve(listeners_.size());
    for (const auto &entry : listeners_)
      tokens.push_back(entry.first);
    for (const int token : tokens) {
      const auto it = std::ranges::find(listeners_, token,
                                        &std::pair<int, Listener>::first);
      if (it == listeners_.end())
        continue;
      const Listener listener = it->second;  // survives its own unsubscribe
      listener(settings_);
    }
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
