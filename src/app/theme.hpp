#pragma once

#include <array>

#include <wx/colour.h>

#include "core/text/style.hpp"

namespace telnetica::app {

  struct Theme {
    wxColour                 background;
    wxColour                 foreground;
    wxColour                 echo;       // the user's own commands
    wxColour                 system;     // client messages
    wxColour                 selection;
    wxColour                 separator;  // hairline above the input
    wxColour                 noticeBackground;
    wxColour                 noticeForeground;
    std::array<wxColour, 16> ansi;
    bool                     boldIsBright = true;

    // The colour to draw for an ANSI colour: the theme's own for defaults
    // and the 16 base colours, the standard xterm values for 16..255.
    wxColour resolve(const Color &color, bool foreground, bool bold) const;
  };

  // Warm dark background for long reading sessions.
  Theme nightTheme();

}  // namespace telnetica::app
