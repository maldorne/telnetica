#pragma once

class wxTopLevelWindow;

namespace telnetica::app {

  // Gives a window the app icon on Windows (from the executable's
  // resources) and Linux (built into the binary). macOS shows the bundle's
  // icon and needs nothing.
  void setAppIcon(wxTopLevelWindow *window);

}  // namespace telnetica::app
