#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include <wx/app.h>
#include <wx/settings.h>

#include "app/app_context.hpp"
#include "app/main_frame.hpp"
#include "app/platform.hpp"
#include "app/translations.hpp"
#include "core/config/mud.hpp"
#include "core/config/paths.hpp"
#include "core/config/settings.hpp"
#include "core/config/theme_presets.hpp"
#include "core/log/debug_log.hpp"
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
      problems.push_back(
          {.file = dir, .code = config::ProblemCode::NoHomeDirectory});
    }
    telnetica::log::setSink(
        std::make_shared<telnetica::log::RotatingFile>(paths->logFile()));
    telnetica::log::write("app", "Telnetica " TELNETICA_VERSION " started");
    settings_ = std::make_unique<config::SettingsStore>(paths->settingsFile());
    for (auto &problem : settings_->load())
      problems.push_back(std::move(problem));
    telnetica::app::setUpTranslations(settings_->get().language);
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
    for (const auto &p : problems)
      telnetica::log::write("config", config::pathToUtf8(p.file) + ":" + std::to_string(p.line) +
                                          ": " + config::describe(p));

    engine_  = std::make_unique<telnetica::Engine>();
    context_ = std::make_unique<telnetica::app::AppContext>(telnetica::app::AppContext{
        *engine_, *paths, *settings_, *muds_, std::move(problems)});
    auto *frame = new telnetica::app::MainFrame(*context_);
    frame->Show();
    return true;
  }

  int OnExit() override {
    engine_.reset();  // windows are gone; stop the engine thread
    telnetica::log::write("app", "quit");
    telnetica::log::setSink(nullptr);
    context_.reset();
    return wxApp::OnExit();
  }

private:
  std::unique_ptr<config::SettingsStore>      settings_;
  std::unique_ptr<config::MudLibrary>         muds_;
  std::unique_ptr<telnetica::Engine>          engine_;
  std::unique_ptr<telnetica::app::AppContext> context_;
};

#ifdef __WXOSX__
wxIMPLEMENT_APP_NO_MAIN(TelneticaApp);

int main(int argc, char **argv) {
  // On macOS the system's own text follows the language setting only if it
  // is set before the toolkit starts, so the setting is read here once;
  // OnInit reads it again and reports any problem with the file.
  std::string language;
  if (const auto paths = config::defaultPaths())
    language = config::loadSettings(paths->settingsFile()).settings.language;
  telnetica::app::setSystemLanguage(language);
  return wxEntry(argc, argv);
}
#else
wxIMPLEMENT_APP(TelneticaApp);
#endif
