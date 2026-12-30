#include "core/config/user_themes.hpp"

#include <algorithm>
#include <cstdio>
#include <system_error>

#include <toml++/toml.hpp>

#include "core/config/files.hpp"
#include "core/config/mud.hpp"
#include "core/config/paths.hpp"
#include "core/config/toml_file.hpp"
#include "core/text/fold.hpp"

namespace telnetica::config {

  namespace fs = std::filesystem;

  namespace {

    constexpr std::array<std::string_view, 16> kAnsiKeys = {
        "black",        "red",
        "green",        "yellow",
        "blue",         "magenta",
        "cyan",         "white",
        "bright_black", "bright_red",
        "bright_green", "bright_yellow",
        "bright_blue",  "bright_magenta",
        "bright_cyan",  "bright_white"};

    // How far the muted colour may move from the foreground.
    constexpr double kMaxMutedMix = 0.4;
    constexpr double kMutedStep   = 0.01;

    int hexDigit(char c) {
      if (c >= '0' && c <= '9')
        return c - '0';
      if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
      if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
      return -1;
    }

    std::expected<UserTheme, ConfigProblem> themeFrom(const toml::table &t,
                                                      const fs::path    &file) {
      const auto problem = [&file](const toml::node *node, ProblemCode code,
                                   std::string detail = {}) {
        const int line = node ? static_cast<int>(node->source().begin.line) : 1;
        return std::unexpected(ConfigProblem{.file   = file,
                                             .line   = line,
                                             .code   = code,
                                             .detail = std::move(detail)});
      };
      UserTheme theme;
      theme.id   = pathToUtf8(file.stem());
      theme.name = std::string(trimAscii(t["name"].value_or(std::string{})));
      if (theme.name.empty())
        theme.name = theme.id;
      const auto base = t["base"].value<std::string>();
      if (base == "dark")
        theme.dark = true;
      else if (base == "light")
        theme.dark = false;
      else
        return problem(t.get("base"), ProblemCode::BadBase);
      const auto colour = [](const toml::table &in, std::string_view key,
                             Rgb &out) {
        const auto *node = in.get(key);
        const auto  text = node ? node->value<std::string>() : std::nullopt;
        const auto  rgb  = text ? parseColour(*text) : std::nullopt;
        if (!rgb)
          return false;
        out = *rgb;
        return true;
      };
      for (const auto &[key, out] :
           std::initializer_list<std::pair<std::string_view, Rgb *>>{
               {"background", &theme.background},
               {"foreground", &theme.foreground},
               {"accent", &theme.accent},
               {"selection", &theme.selection}})
        if (!colour(t, key, *out))
          return problem(t.get(key), ProblemCode::BadColour, std::string(key));
      const auto *ansi = t["ansi"].as_table();
      for (std::size_t i = 0; i < kAnsiKeys.size(); ++i) {
        const std::string full = "ansi." + std::string(kAnsiKeys[i]);
        if (!ansi)
          return problem(t.get("ansi"), ProblemCode::BadColour, full);
        if (!colour(*ansi, kAnsiKeys[i], theme.ansi[i]))
          return problem(ansi->get(kAnsiKeys[i]) ? ansi->get(kAnsiKeys[i])
                                                 : t.get("ansi"),
                         ProblemCode::BadColour, full);
      }
      theme.boldAsBright = t["bold_as_bright"].value_or(true);
      return theme;
    }

    ContrastCheck check(Rgb text, Rgb background, bool exempt) {
      ContrastCheck c;
      c.ratio  = contrastRatio(text, background);
      c.exempt = exempt;
      c.low    = !exempt && c.ratio < kReadableContrast;
      return c;
    }

  }  // namespace

  std::string_view ansiKey(std::size_t index) {
    return index < kAnsiKeys.size() ? kAnsiKeys[index] : std::string_view{};
  }

  std::optional<Rgb> parseColour(std::string_view text) {
    text = trimAscii(text);
    if (text.size() != 7 || text[0] != '#')
      return std::nullopt;
    std::uint32_t value = 0;
    for (const char c : text.substr(1)) {
      const int d = hexDigit(c);
      if (d < 0)
        return std::nullopt;
      value = value << 4 | static_cast<std::uint32_t>(d);
    }
    return rgb(value);
  }

  std::string colourText(Rgb colour) {
    char buffer[8];
    std::snprintf(buffer, sizeof buffer, "#%06X",
                  static_cast<unsigned>(colour.hex()));
    return buffer;
  }

  Rgb derivedMuted(Rgb background, Rgb foreground) {
    Rgb best = foreground;
    for (double t = kMutedStep; t <= kMaxMutedMix + 1e-9; t += kMutedStep) {
      const Rgb candidate = mix(foreground, background, t);
      if (contrastRatio(candidate, background) < kReadableContrast)
        break;
      best = candidate;
    }
    return best;
  }

  ThemePreset presetOf(const UserTheme &t) {
    return ThemePreset{
        .id         = t.id,
        .name       = t.name,
        .dark       = t.dark,
        .background = t.background,
        .foreground = t.foreground,
        .ansi       = t.ansi,
        .selection  = t.selection,
        .cursor     = t.accent,
        .accent     = t.accent,
        .muted      = derivedMuted(t.background, t.foreground),
        .bold = t.boldAsBright ? BoldRendering::Both : BoldRendering::Weight,
    };
  }

  UserTheme userThemeFrom(const ThemePreset &p, std::string name) {
    return UserTheme{.id           = {},
                     .name         = std::move(name),
                     .dark         = p.dark,
                     .background   = p.background,
                     .foreground   = p.foreground,
                     .accent       = p.accent,
                     .selection    = p.selection,
                     .ansi         = p.ansi,
                     .boldAsBright = p.bold != BoldRendering::Weight};
  }

  std::string formatUserTheme(const UserTheme &t) {
    toml::table ansi;
    for (std::size_t i = 0; i < kAnsiKeys.size(); ++i)
      ansi.insert(kAnsiKeys[i], colourText(t.ansi[i]));
    toml::table out{{"name", t.name},
                    {"base", t.dark ? "dark" : "light"},
                    {"background", colourText(t.background)},
                    {"foreground", colourText(t.foreground)},
                    {"accent", colourText(t.accent)},
                    {"selection", colourText(t.selection)},
                    {"bold_as_bright", t.boldAsBright},
                    {"ansi", std::move(ansi)}};
    return formatToml(out);
  }

  std::expected<UserTheme, ConfigProblem>
  parseUserTheme(std::string_view content, const fs::path &file) {
    try {
      return themeFrom(toml::parse(content, pathToUtf8(file)), file);
    } catch (const toml::parse_error &e) {
      return std::unexpected(
          ConfigProblem{.file   = file,
                        .line   = static_cast<int>(e.source().begin.line),
                        .code   = ProblemCode::Parse,
                        .detail = std::string(e.description())});
    }
  }

  ContrastCheck checkForeground(const UserTheme &t) {
    return check(t.foreground, t.background, false);
  }

  ContrastCheck checkAnsi(const UserTheme &t, std::size_t index) {
    return check(t.ansi[index], t.background, t.dark && index == 0);
  }

  std::string
  activePresetId(std::string_view global, std::string_view mudPreset,
                 const std::function<bool(std::string_view)> &exists) {
    if (!mudPreset.empty() && exists(mudPreset))
      return std::string(mudPreset);
    if (!global.empty() && exists(global))
      return std::string(global);
    return {};
  }

  ThemeLibrary::ThemeLibrary(fs::path dir) : dir_(std::move(dir)) {}

  std::vector<ConfigProblem> ThemeLibrary::load() {
    themes_.clear();
    reserved_.clear();
    std::vector<ConfigProblem> problems;
    std::vector<fs::path>      files;
    std::error_code            ec;
    fs::directory_iterator     it(dir_, ec);
    if (ec == std::errc::no_such_file_or_directory)
      ec.clear();
    for (; !ec && it != fs::directory_iterator(); it.increment(ec)) {
      std::error_code typeEc;
      if (it->is_regular_file(typeEc) && it->path().extension() == ".toml")
        files.push_back(it->path());
    }
    if (ec)
      problems.push_back(
          {.file = dir_, .code = ProblemCode::FolderUnreadable, .error = ec});
    std::ranges::sort(files);
    for (const auto &file : files) {
      const auto parsed = readToml(file);
      if (parsed && !*parsed)
        continue;
      auto theme = parsed ? themeFrom(**parsed, file)
                          : std::expected<UserTheme, ConfigProblem>(
                                std::unexpected(parsed.error()));
      if (theme) {
        const auto *builtIn = findPreset(theme->id);
        if (builtIn || nameTaken(theme->name)) {
          const toml::node *name = (**parsed).get("name");
          theme                  = std::unexpected(ConfigProblem{
              .file   = file,
              .line   = name ? static_cast<int>(name->source().begin.line) : 1,
              .code   = ProblemCode::DuplicateThemeName,
              .detail = builtIn ? std::string(builtIn->name) : theme->name});
        }
      }
      if (!theme) {
        problems.push_back(theme.error());
        reserved_.insert(pathToUtf8(file.stem()));
        continue;
      }
      themes_.push_back(std::move(*theme));
    }
    sort();
    changed();
    return problems;
  }

  const UserTheme *ThemeLibrary::find(std::string_view id) const {
    const auto it = std::ranges::find_if(
        themes_, [id](const UserTheme &t) { return t.id == id; });
    return it == themes_.end() ? nullptr : &*it;
  }

  bool ThemeLibrary::nameTaken(std::string_view name,
                               std::string_view exceptId) const {
    const std::string key = foldForSearch(trimAscii(name));
    for (const auto &p : themePresets())
      if (foldForSearch(p.name) == key || foldForSearch(p.id) == key)
        return true;
    return std::ranges::any_of(themes_, [&](const UserTheme &t) {
      return t.id != exceptId && foldForSearch(t.name) == key;
    });
  }

  std::expected<std::string, ThemeError> ThemeLibrary::add(UserTheme theme) {
    theme.name = std::string(trimAscii(theme.name));
    if (theme.name.empty())
      return std::unexpected(ThemeError::EmptyName);
    if (nameTaken(theme.name))
      return std::unexpected(ThemeError::DuplicateName);
    std::string base = slugify(theme.name);
    if (base.empty())
      base = "theme";
    theme.id = base;
    for (int n = 2; isReservedDeviceName(theme.id) || taken(theme.id); ++n)
      theme.id = base + "-" + std::to_string(n);
    if (!writeFileAtomic(fileFor(theme.id), formatUserTheme(theme)))
      return std::unexpected(ThemeError::WriteFailed);
    std::string id = theme.id;
    themes_.push_back(std::move(theme));
    sort();
    changed();
    return id;
  }

  std::expected<void, ThemeError> ThemeLibrary::update(const UserTheme &theme) {
    const auto it = std::ranges::find_if(
        themes_, [&theme](const UserTheme &t) { return t.id == theme.id; });
    if (it == themes_.end())
      return std::unexpected(ThemeError::NotFound);
    UserTheme next = theme;
    next.name      = std::string(trimAscii(next.name));
    if (next.name.empty())
      return std::unexpected(ThemeError::EmptyName);
    if (nameTaken(next.name, next.id))
      return std::unexpected(ThemeError::DuplicateName);
    if (!writeFileAtomic(fileFor(next.id), formatUserTheme(next)))
      return std::unexpected(ThemeError::WriteFailed);
    *it = std::move(next);
    sort();
    changed();
    return {};
  }

  std::expected<void, ThemeError> ThemeLibrary::remove(std::string_view id) {
    const auto it = std::ranges::find_if(
        themes_, [id](const UserTheme &t) { return t.id == id; });
    if (it == themes_.end())
      return std::unexpected(ThemeError::NotFound);
    std::error_code ec;
    fs::remove(fileFor(id), ec);
    if (ec)
      return std::unexpected(ThemeError::WriteFailed);
    themes_.erase(it);
    changed();
    return {};
  }

  std::optional<ThemePreset> ThemeLibrary::preset(std::string_view id) const {
    if (const auto *builtIn = findPreset(id))
      return *builtIn;
    if (const auto *user = find(id))
      return presetOf(*user);
    return std::nullopt;
  }

  bool ThemeLibrary::exists(std::string_view id) const {
    return findPreset(id) || find(id);
  }

  int ThemeLibrary::subscribe(Listener listener) {
    const int token = nextToken_++;
    listeners_.emplace_back(token, std::move(listener));
    return token;
  }

  void ThemeLibrary::unsubscribe(int token) {
    std::erase_if(listeners_,
                  [token](const auto &l) { return l.first == token; });
  }

  fs::path ThemeLibrary::fileFor(std::string_view id) const {
    return dir_ / (std::string(id) + ".toml");
  }

  bool ThemeLibrary::taken(std::string_view id) const {
    if (findPreset(id) || find(id) || reserved_.contains(id))
      return true;
    std::error_code ec;
    return fs::exists(fileFor(id), ec);
  }

  void ThemeLibrary::sort() {
    std::ranges::sort(themes_, [](const UserTheme &a, const UserTheme &b) {
      const auto fa = foldForSearch(a.name);
      const auto fb = foldForSearch(b.name);
      return fa != fb ? fa < fb : a.id < b.id;
    });
  }

  void ThemeLibrary::changed() {
    const auto listeners = listeners_;  // a listener may unsubscribe
    for (const auto &[token, listener] : listeners)
      listener();
  }

}  // namespace telnetica::config
