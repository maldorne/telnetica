#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/config/problem.hpp"
#include "core/config/theme_presets.hpp"

namespace telnetica::config {

  // The contrast below which a text colour is flagged in the theme editor
  // (WCAG 2.2 AA for normal text).
  inline constexpr double kReadableContrast = 4.5;

  // A theme the user made: themes/<id>.toml in the configuration folder.
  // `id` names the file and never changes, even when the theme is renamed.
  // The cursor takes the accent, and the muted colour (system lines, echoed
  // commands) is derived from the foreground; bold is drawn heavier, and in
  // the bright colour too with `boldAsBright`.
  struct UserTheme {
    std::string         id{};
    std::string         name{};
    bool                dark = true;
    Rgb                 background{};
    Rgb                 foreground{};
    Rgb                 accent{};
    Rgb                 selection{};
    std::array<Rgb, 16> ansi{};  // black ... white, then the bright ones
    bool                boldAsBright                        = true;
    bool                operator==(const UserTheme &) const = default;
  };

  // The key of an ANSI colour in a theme file and in the editor's code:
  // "black" ... "white", "bright_black" ... "bright_white".
  std::string_view ansiKey(std::size_t index);

  // "#RRGGBB" (either case, surrounding spaces ignored), or nothing.
  std::optional<Rgb> parseColour(std::string_view text);
  // "#RRGGBB" in capitals.
  std::string colourText(Rgb colour);

  // The muted colour of a user theme: the foreground moved toward the
  // background as far as it can go (at most 40 %) while it still reaches
  // 4.5:1 there; the foreground itself when that is already under it.
  Rgb derivedMuted(Rgb background, Rgb foreground);

  // The theme as a preset. Its id and name view `theme`'s strings: it is
  // valid while `theme` is.
  ThemePreset presetOf(const UserTheme &theme);

  // A user theme with the colours of `preset`, called `name`, no id yet.
  UserTheme userThemeFrom(const ThemePreset &preset, std::string name);

  // The theme as TOML text, and back. Reading reports a colour that is
  // missing or not #RRGGBB (BadColour, with its key) and a base that is not
  // "dark" or "light" (BadBase); the name falls back to the id.
  std::string formatUserTheme(const UserTheme &theme);
  std::expected<UserTheme, ConfigProblem>
  parseUserTheme(std::string_view content, const std::filesystem::path &file);

  // How one text colour reads on the background.
  struct ContrastCheck {
    double ratio  = 1.0;
    bool   low    = false;  // under 4.5:1, and not exempt
    bool   exempt = false;  // ANSI black on a dark base: used as a background
  };
  ContrastCheck checkForeground(const UserTheme &theme);
  ContrastCheck checkAnsi(const UserTheme &theme, std::size_t index);

  // The preset to draw: the connected MUD's while it names one that exists,
  // otherwise the global setting's while it exists, otherwise empty (the
  // caller's default).
  std::string
  activePresetId(std::string_view global, std::string_view mudPreset,
                 const std::function<bool(std::string_view)> &exists);

  enum class ThemeError : std::uint8_t {
    EmptyName,
    DuplicateName,
    NotFound,
    WriteFailed
  };

  // The user's themes in one directory, sorted by name ignoring case and
  // accents. Their names are unique the same way, also against the built-in
  // themes' names and ids; their ids never take a built-in id.
  class ThemeLibrary {
  public:
    using Listener = std::function<void()>;

    explicit ThemeLibrary(std::filesystem::path dir);

    // Reads every *.toml file, in file name order. Files that cannot be
    // used, or whose name or id is already taken, are reported and left
    // out, their ids kept so nothing overwrites them. A missing folder is an
    // empty library.
    std::vector<ConfigProblem> load();

    const std::vector<UserTheme> &themes() const {
      return themes_;
    }
    const UserTheme *find(std::string_view id) const;

    // True when `name` is a built-in's name or id, or another user theme's
    // name than the one with `exceptId`.
    bool nameTaken(std::string_view name, std::string_view exceptId = {}) const;

    // Saves a new theme (its id is ignored); returns the id given to it.
    std::expected<std::string, ThemeError> add(UserTheme theme);
    // Saves changes to the theme with the same id.
    std::expected<void, ThemeError> update(const UserTheme &theme);
    std::expected<void, ThemeError> remove(std::string_view id);

    // A built-in or user preset by id, or nothing. A user preset's strings
    // view the library: valid until it next changes.
    std::optional<ThemePreset> preset(std::string_view id) const;
    bool                       exists(std::string_view id) const;

    // Called after every change (load, add, update, remove).
    int  subscribe(Listener listener);
    void unsubscribe(int token);

  private:
    std::filesystem::path fileFor(std::string_view id) const;
    bool                  taken(std::string_view id) const;
    void                  sort();
    void                  changed();

    std::filesystem::path                 dir_;
    std::vector<UserTheme>                themes_;
    std::set<std::string, std::less<>>    reserved_;
    int                                   nextToken_ = 1;
    std::vector<std::pair<int, Listener>> listeners_;
  };

}  // namespace telnetica::config
