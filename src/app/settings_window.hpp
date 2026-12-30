#pragma once

#include <functional>
#include <memory>

#include "core/config/known_hosts.hpp"
#include "core/config/settings.hpp"
#include "core/config/user_themes.hpp"

class wxPreferencesEditor;
class wxWindow;

namespace telnetica::app {

  class AgentService;

  // Settings (Cmd+,): General, Appearance, Connections, Agents and
  // Accessibility.
  // Every change is applied at once through the settings store (and the
  // known hosts, for Connections); there is no OK or Cancel.
  // The window is kept between openings, so it reopens on the last tab.
  class SettingsWindow {
  public:
    // `showLogsFolder`: opens the session logs' folder (General page).
    SettingsWindow(config::SettingsStore              &settings,
                   config::ThemeLibrary               &themes,
                   std::shared_ptr<config::KnownHosts> knownHosts,
                   AgentService &agents, std::function<void()> showLogsFolder);
    ~SettingsWindow();

    void show(wxWindow *parent);
    void dismiss();

  private:
    std::unique_ptr<wxPreferencesEditor> editor_;
  };

}  // namespace telnetica::app
