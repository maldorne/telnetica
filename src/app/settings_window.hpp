#pragma once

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
    explicit SettingsWindow(config::SettingsStore &settings);
    ~SettingsWindow();

    void show(wxWindow *parent);
    void dismiss();

  private:
    std::unique_ptr<wxPreferencesEditor> editor_;
  };

}  // namespace telnetica::app
