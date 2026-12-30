#pragma once

#include <filesystem>
#include <memory>

#include "core/config/settings.hpp"

class wxPreferencesEditor;
class wxWindow;

namespace telnetica::app {

  // Settings (Cmd+,): General, Appearance and Accessibility. Every change is
  // applied at once through the settings store; there is no OK or Cancel.
  // The window is kept between openings, so it reopens on the last tab.
  class SettingsWindow {
  public:
    // `logsDir`: where session logs go, named on the General page.
    SettingsWindow(config::SettingsStore       &settings,
                   const std::filesystem::path &logsDir);
    ~SettingsWindow();

    void show(wxWindow *parent);
    void dismiss();

  private:
    std::unique_ptr<wxPreferencesEditor> editor_;
  };

}  // namespace telnetica::app
