#include <chrono>
#include <algorithm>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <wx/app.h>
#include <wx/image.h>
#include <wx/settings.h>
#include <wx/utils.h>

#include "app/app_context.hpp"
#include "app/main_frame.hpp"
#include "app/platform.hpp"
#include "app/secrets/system_store.hpp"
#include "app/translations.hpp"
#include "core/config/mud.hpp"
#include "core/config/paths.hpp"
#include "core/config/settings.hpp"
#include "core/config/theme_presets.hpp"
#include "core/config/user_themes.hpp"
#include "core/log/debug_log.hpp"
#include "core/model/launch_options.hpp"
#include "core/session/engine.hpp"

namespace config = telnetica::config;

namespace {
  // As close to process start as code can get: static initialisation.
  const auto processStart = std::chrono::steady_clock::now();

  // Arguments without the program name, as UTF-8.
  std::expected<telnetica::LaunchOptions, std::string>
  parseArguments(const std::vector<std::string> &owned) {
    const std::vector<std::string_view> args(owned.begin(), owned.end());
    return telnetica::parseLaunchOptions(args);
  }
}  // namespace

class TelneticaApp : public wxApp {
public:
  bool OnInit() override {
#ifdef __WXMSW__
    // Native controls follow the system's dark mode.
    MSWEnableDarkMode(DarkMode_Auto);
#endif
    // Options are read here instead of by wxWidgets, whose parser rejects
    // anything it does not know.
    std::vector<std::string> owned;
    for (int i = 1; i < argc; ++i)
      owned.push_back(argv[i].utf8_string());
    const auto options = parseArguments(owned);
    if (!options) {
      std::fprintf(stderr, "telnetica: %s\n", options.error().c_str());
      return false;
    }
    launch_ = *options;
    SetAppName("Telnetica");
    SetAppDisplayName("Telnetica");

    std::vector<config::ConfigProblem> problems;
    auto paths = launch_.configDir.empty()
                     ? config::defaultPaths()
                     : std::optional(config::Paths{launch_.configDir, launch_.configDir});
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
    themes_ = std::make_unique<config::ThemeLibrary>(paths->themesDir());
    for (auto &problem : themes_->load())
      problems.push_back(std::move(problem));
    // First launch, or a preset that no longer exists: follow the system.
    if (!themes_->exists(settings_->get().preset)) {
      const bool dark = wxSystemSettings::GetAppearance().IsDark();
      settings_->update([dark](config::Settings &s) {
        s.preset = std::string(config::defaultPreset(dark).id);
      });
    }
    muds_ = std::make_unique<config::MudLibrary>(paths->mudsDir());
    for (auto &problem : muds_->load())
      problems.push_back(std::move(problem));
    auto knownHosts =
        std::make_shared<config::KnownHosts>(paths->knownHostsFile());
    for (auto &problem : knownHosts->load())
      problems.push_back(std::move(problem));
    for (const auto &p : problems)
      telnetica::log::write("config", config::pathToUtf8(p.file) + ":" + std::to_string(p.line) +
                                          ": " + config::describe(p));

    // Demo scenes and measurements never touch the system's keychain.
    if (launch_.demoScene.empty() && !launch_.exitAfterPaint)
      secrets_ = telnetica::app::makeSystemSecretStore();
    else
      secrets_ = std::make_unique<telnetica::secrets::MemorySecretStore>();
    engine_  = std::make_unique<telnetica::Engine>();
    context_ =
        std::make_unique<telnetica::app::AppContext>(telnetica::app::AppContext{
            *engine_, *paths, *settings_, *muds_, *themes_,
            std::move(knownHosts), *secrets_, std::move(problems),
            telnetica::directory::makeHttpsFetcher(),
            telnetica::directory::makeHttpsFetcher()});
    // Demo scenes, measurements and the tests never reach the network.
    context_->updateChecks = launch_.demoScene.empty() &&
                             !launch_.exitAfterPaint &&
                             !wxGetEnv("TELNETICA_NO_UPDATE_CHECK", nullptr);
    if (!context_->updateChecks)
      telnetica::log::write("update", "update checks are off");
    auto *frame = new telnetica::app::MainFrame(*context_);
    if (launch_.exitAfterPaint || !launch_.demoScene.empty())
      telnetica::app::moveToSideDisplay(frame);
    frame->Show();
    if (!launch_.screenshot.empty() &&
        !wxImage::FindHandler(wxBITMAP_TYPE_PNG))
      wxImage::AddHandler(new wxPNGHandler);
    if (launch_.exitAfterPaint) {
      // The first idle after showing: the window has drawn.
      Bind(wxEVT_IDLE, [this, frame](wxIdleEvent &) {
        if (measured_)
          return;
        measured_ = true;
        frame->Update();
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now() - processStart)
                            .count();
        std::printf("first paint after %lld ms\n", static_cast<long long>(ms));
        std::fflush(stdout);
        ExitMainLoop();
      });
    } else if (!launch_.demoScene.empty()) {
      frame->playDemo(launch_, [this](bool ok) {
        exitCode_ = ok ? 0 : 2;
        ExitMainLoop();
      });
    } else {
      frame->checkForUpdatesAtStartup();
    }
    return true;
  }

  int OnRun() override {
    const int code = wxApp::OnRun();
    return exitCode_ != 0 ? exitCode_ : code;
  }

  int OnExit() override {
    engine_.reset();  // windows are gone; stop the engine thread
    telnetica::log::write("app", "quit");
    telnetica::log::setSink(nullptr);
    context_.reset();
    return wxApp::OnExit();
  }

private:
  telnetica::LaunchOptions                    launch_;
  int                                         exitCode_ = 0;
  bool                                        measured_ = false;
  std::unique_ptr<config::SettingsStore>      settings_;
  std::unique_ptr<config::MudLibrary>         muds_;
  std::unique_ptr<config::ThemeLibrary>            themes_;
  std::unique_ptr<telnetica::secrets::SecretStore> secrets_;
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
  std::vector<std::string> owned(argv + std::min(argc, 1), argv + argc);
  const auto options = parseArguments(owned);
  if (options && !options->configDir.empty())
    language = config::loadSettings(config::Paths{options->configDir, options->configDir}
                                        .settingsFile())
                   .settings.language;
  else if (const auto paths = config::defaultPaths())
    language = config::loadSettings(paths->settingsFile()).settings.language;
  telnetica::app::setSystemLanguage(language);
  return wxEntry(argc, argv);
}
#else
wxIMPLEMENT_APP(TelneticaApp);
#endif
