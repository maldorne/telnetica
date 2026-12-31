#pragma once

#include <wx/bmpbndl.h>

class wxTopLevelWindow;

namespace telnetica::app {

  // Gives a window the app icon on Windows (from the executable's
  // resources) and Linux (built into the binary). macOS shows the bundle's
  // icon and needs nothing.
  void setAppIcon(wxTopLevelWindow *window);

  // The app icon drawn at `dips` (from the SVGs in resources/icon, built
  // into the binary: the macOS grid on macOS, the full square elsewhere),
  // in its dark variant when `dark`.
  wxBitmapBundle appIconBundle(bool dark, int dips);

}  // namespace telnetica::app
