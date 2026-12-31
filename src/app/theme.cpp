#include "app/theme.hpp"

#include <algorithm>

#include <wx/settings.h>

#include "app/platform.hpp"
#include "app/text.hpp"

namespace telnetica::app {

  wxColour Theme::resolve(const Color &c, bool fg, bool bold) const {
    switch (c.kind) {
    case Color::Kind::Default:
      // A theme that shows bold only by colour draws bold default text in
      // bright white, as the VGA text mode did with its grey: otherwise it
      // would not show at all.
      if (fg && bold && this->bold == config::BoldRendering::BrightColour)
        return ansi[15];
      return fg ? foreground : background;
    case Color::Kind::Rgb:
      return wxColour(c.r, c.g, c.b);
    case Color::Kind::Palette: {
      int i = c.index;
      if (i < 16) {
        if (fg && bold && boldIsBright() && i < 8)
          i += 8;
        return ansi[static_cast<std::size_t>(i)];
      }
      if (i < 232) {
        static constexpr unsigned char levels[] = {0, 95, 135, 175, 215, 255};
        const int n = i - 16;
        return wxColour(levels[n / 36], levels[n / 6 % 6], levels[n % 6]);
      }
      const auto v = static_cast<unsigned char>(8 + (i - 232) * 10);
      return wxColour(v, v, v);
    }
    }
    return foreground;
  }

  namespace {
    wxColour wx(config::Rgb c) {
      return wxColour(c.r, c.g, c.b);
    }

    config::Rgb rgbOf(const wxColour &c) {
      return {c.Red(), c.Green(), c.Blue()};
    }
  }  // namespace

  wxColour Theme::selectedText(const wxColour &text) const {
    return readableOn(text, selection);
  }

  wxColour Theme::readableOn(const wxColour &text, const wxColour &on) const {
    return wx(config::readableOn(rgbOf(text), rgbOf(on), rgbOf(foreground), minContrast));
  }

  Theme themeFrom(const config::ThemePreset &p) {
    Theme t;
    t.background       = wx(p.background);
    t.foreground       = wx(p.foreground);
    t.echo             = wx(p.muted);
    t.system           = wx(p.muted);
    t.muted            = wx(p.muted);
    t.selection        = wx(p.selection);
    t.separator        = wx(config::mix(p.background, p.foreground, p.separatorMix));
    t.noticeBackground = wx(config::mix(p.background, p.foreground, p.noticeMix));
    t.noticeForeground = wx(p.foreground);
    t.accent           = wx(p.accent);
    t.cursor           = wx(p.cursor);
    for (std::size_t i = 0; i < t.ansi.size(); ++i)
      t.ansi[i] = wx(p.ansi[i]);
    t.minContrast = config::requiredContrast(p);
    t.bold = p.bold;
    t.dark = p.dark;
    return t;
  }

  Theme systemTheme() {
    const bool dark = wxSystemSettings::GetAppearance().IsDark();
    Theme      t    = themeFrom(*config::findPreset(dark ? "night" : "paper"));
    t.background    = wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW);
    t.foreground    = wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT);
    t.accent        = wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHT);
    t.muted         = secondaryText();
    t.separator     = wxSystemSettings::GetColour(wxSYS_COLOUR_3DSHADOW);
    t.dark          = dark;
    return t;
  }

  bool increasedContrastNow(const config::Settings &s) {
    return config::contrastIncreased(s.contrast, systemIncreasesContrast());
  }

  std::string activePreset(const config::Settings     &s,
                           const config::ThemeLibrary &themes,
                           bool fallbackDark, std::string_view mudPreset) {
    std::string id = config::activePresetId(
        s.preset, mudPreset,
        [&themes](std::string_view id) { return themes.exists(id); });
    return id.empty() ? std::string(config::defaultPreset(fallbackDark).id)
                      : id;
  }

  Theme themeFor(const config::Settings &s, const config::ThemeLibrary &themes,
                 bool fallbackDark, std::string_view mudPreset) {
    const auto preset =
        themes.preset(activePreset(s, themes, fallbackDark, mudPreset))
            .value_or(config::defaultPreset(fallbackDark));
    return themeFrom(increasedContrastNow(s) ? config::withIncreasedContrast(preset) : preset);
  }

  std::vector<PresetEntry> presetEntries(const config::ThemeLibrary &themes) {
    std::vector<PresetEntry> entries;
    for (const auto &p : config::themePresets())
      entries.push_back({std::string(p.id), presetDisplayName(p.id), false});
    for (const auto &t : themes.themes())
      entries.push_back({t.id, fromUtf8(t.name), true});
    return entries;
  }

  wxString presetLabel(const config::ThemeLibrary &themes,
                       std::string_view            id) {
    if (config::findPreset(id))
      return presetDisplayName(id);
    if (const auto *t = themes.find(id))
      return fromUtf8(t->name);
    return fromUtf8(id);
  }

  wxString presetDisplayName(std::string_view id) {
    if (id == "night")
      return tr("Night");
    if (id == "paper")
      return tr("Paper");
    if (id == "sepia")
      return tr("Sepia");
    if (id == "newsprint")
      return tr("Newsprint");
    if (id == "classic-vga")
      return tr("Classic VGA");
    if (id == "phosphor")
      return tr("Phosphor");
    return fromUtf8(id);
  }

  wxString defaultGameFontFamily() {
#if defined(__WXOSX__)
    return "SF Mono";
#elif defined(__WXMSW__)
    return "Cascadia Mono";
#else
    return "DejaVu Sans Mono";
#endif
  }

  wxFont makeGameFont(const std::string &family, int size) {
    const int points = std::clamp(size, config::kMinFontSize, config::kMaxFontSize);
    if (!family.empty()) {
      wxFont chosen(wxFontInfo(points).FaceName(fromUtf8(family)));
      if (chosen.IsOk() && chosen.IsFixedWidth())
        return chosen;
    }
    // macOS has its default only as the system's monospaced font.
    if (wxFont system = systemMonospacedFont(points); system.IsOk())
      return system;
    wxFont fallback(wxFontInfo(points).FaceName(defaultGameFontFamily()));
    if (fallback.IsOk() && fallback.IsFixedWidth())
      return fallback;
    return wxFont(wxFontInfo(points).Family(wxFONTFAMILY_TELETYPE));
  }

}  // namespace telnetica::app
