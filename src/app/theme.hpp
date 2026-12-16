#pragma once

#include <array>
#include <string>
#include <string_view>

#include <wx/colour.h>
#include <wx/font.h>
#include <wx/string.h>

#include "core/config/settings.hpp"
#include "core/config/theme_presets.hpp"
#include "core/text/style.hpp"

namespace telnetica::app {

  // A preset in wx colours, plus the colours derived from it.
  struct Theme {
    wxColour                 background;
    wxColour                 foreground;
    wxColour                 echo;       // the user's own commands
    wxColour                 system;     // client messages
    wxColour                 selection;
    wxColour                 separator;  // hairline above the input
    wxColour                 noticeBackground;
    wxColour                 noticeForeground;
    wxColour                 accent;
    wxColour                 muted;
    wxColour                 cursor;
    std::array<wxColour, 16> ansi;
    double                   minContrast = 4.5;  // the preset's required text contrast
    config::BoldRendering    bold = config::BoldRendering::Both;
    bool                     dark = true;

    bool boldIsBright() const {
      return bold != config::BoldRendering::Weight;
    }
    bool boldIsHeavy() const {
      return bold != config::BoldRendering::BrightColour;
    }

    // The colour to draw for an ANSI colour: the theme's own for defaults
    // and the 16 base colours, the standard xterm values for 16..255.
    wxColour resolve(const Color &color, bool foreground, bool bold) const;

    // The colour to draw text in over the selection: its own while it
    // keeps the required contrast there, otherwise the foreground.
    wxColour selectedText(const wxColour &text) const;

    // `text` while it keeps the required contrast on `background`,
    // otherwise the foreground.
    wxColour readableOn(const wxColour &text, const wxColour &background) const;
  };

  Theme themeFrom(const config::ThemePreset &preset);

  // Whether the themes are drawn with increased contrast now: as the
  // setting says, or as the system does when the setting follows it.
  bool increasedContrastNow(const config::Settings &settings);

  // The theme the settings ask for: the chosen preset (Night or Paper by
  // `fallbackDark` while none is chosen), with increased contrast when it
  // applies.
  Theme themeFor(const config::Settings &settings, bool fallbackDark);

  // The preset's name in the interface language.
  wxString presetDisplayName(std::string_view id);

  // The monospace font for game text: `family` when it exists and is fixed
  // width, else the platform default (SF Mono, Cascadia Mono, DejaVu Sans
  // Mono), else any fixed-width font. `size` in points, clamped.
  wxFont makeGameFont(const std::string &family, int size);

  // The platform default family's name, for the settings window.
  wxString defaultGameFontFamily();

}  // namespace telnetica::app
