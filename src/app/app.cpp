#include <filesystem>
#include <memory>
#include <vector>

#include <wx/app.h>
#include <wx/settings.h>

#include "app/app_context.hpp"
#include "app/main_frame.hpp"
#include "core/config/mud.hpp"
#include "core/config/paths.hpp"
#include "core/config/settings.hpp"
#include "core/config/theme_presets.hpp"
#include "core/session/engine.hpp"

namespace config = telnetica::config;

class TelneticaApp : public wxApp {
public:
  bool OnInit() override {
    if (!wxApp::OnInit())
      return false;
    SetAppName("Telnetica");
    SetAppDisplayName("Telnetica");

    std::vector<config::ConfigProblem> problems;
    auto paths = config::defaultPaths();
    if (!paths) {
      const auto dir = std::filesystem::temp_directory_path() / "Telnetica";
      paths          = config::Paths{dir, dir};
      problems.push_back({dir, 0, "no home directory; using a temporary one"});
    }
    settings_ = std::make_unique<config::SettingsStore>(paths->settingsFile());
    for (auto &problem : settings_->load())
      problems.push_back(std::move(problem));
    // First launch, or a preset that no longer exists: follow the system.
    if (!config::findPreset(settings_->get().preset)) {
      const bool dark = wxSystemSettings::GetAppearance().IsDark();
      settings_->update([dark](config::Settings &s) {
        s.preset = std::string(config::defaultPreset(dark).id);
      });
    }
    muds_ = std::make_unique<config::MudLibrary>(paths->mudsDir());
    for (auto &problem : muds_->load())
      problems.push_back(std::move(problem));

    engine_  = std::make_unique<telnetica::Engine>();
    context_ = std::make_unique<telnetica::app::AppContext>(telnetica::app::AppContext{
        *engine_, *paths, *settings_, *muds_, std::move(problems)});
    auto *frame = new telnetica::app::MainFrame(*context_);
    frame->Show();
    return true;
  }

  int OnExit() override {
    engine_.reset();  // windows are gone; stop the engine thread
    context_.reset();
    return wxApp::OnExit();
  }

private:
  std::unique_ptr<config::SettingsStore>      settings_;
  std::unique_ptr<config::MudLibrary>         muds_;
  std::unique_ptr<telnetica::Engine>          engine_;
  std::unique_ptr<telnetica::app::AppContext> context_;
};

wxIMPLEMENT_APP(TelneticaApp);
