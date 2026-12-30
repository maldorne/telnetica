#include <filesystem>
#include <functional>
#include <string>

#include <wx/app.h>
#include <wx/timer.h>
#include <wx/toplevel.h>

#include "app/characters_dialog.hpp"
#include "app/command_palette.hpp"
#include "app/main_frame.hpp"
#include "app/platform.hpp"
#include "app/text.hpp"
#include "app/theme_editor.hpp"
#include "core/config/paths.hpp"
#include "core/log/debug_log.hpp"

namespace telnetica::app {

  namespace {
    // Runs `step` once, `ms` from now. The timer is its own event handler,
    // so its binding goes with it: a handler bound on the frame would
    // outlive the timer and be called for the frame's other timers.
    void after(int ms, std::function<void()> step) {
      auto *timer = new wxTimer();
      timer->Bind(wxEVT_TIMER, [timer, step = std::move(step)](wxTimerEvent &) {
        step();
        // Not deleted inside its own event.
        wxTheApp->CallAfter([timer] { delete timer; });
      });
      timer->StartOnce(ms);
    }

    // The shown top-level window other than `main`: the settings window,
    // which wxPreferencesEditor does not hand out, or a sheet.
    wxTopLevelWindow *otherWindow(wxWindow *main) {
      for (wxWindow *w : wxTopLevelWindows)
        if (w != main && w->IsShown())
          if (auto *top = wxDynamicCast(w, wxTopLevelWindow))
            return top;
      return nullptr;
    }
  }  // namespace

  void MainFrame::playDemo(const LaunchOptions &options, std::function<void(bool)> done) {
    const std::string scene = options.demoScene;
    const auto        port  = options.demoPort;
    const auto        png   = options.screenshot.empty()
                                  ? std::filesystem::path()
                                  : std::filesystem::absolute(options.screenshot);

    const std::function<void(wxTopLevelWindow *)> finish = [png, done](wxTopLevelWindow *window) {
      bool ok = window != nullptr;
      if (ok && !png.empty()) {
        ok = captureWindow(window, fromUtf8(config::pathToUtf8(png)));
        log::write("demo", (ok ? "saved " : "could not save ") + config::pathToUtf8(png));
      }
      done(ok);
    };

    if (scene == "connect-form" || scene == "characters") {
      // The test MUD's default ports, whichever ports it listens on now: the
      // form is only shown, not used to connect. The WebSocket one is
      // selected, so the form shows the connection choice and the path, and
      // its characters (their passwords in memory, never the keychain).
      if (!ctx_.muds.findByName("Test MUD"))
        ctx_.muds.add({.name = "Test MUD", .host = "127.0.0.1", .port = 4000});
      if (!ctx_.muds.findByName("Test MUD over TLS"))
        ctx_.muds.add({.name      = "Test MUD over TLS",
                       .host      = "127.0.0.1",
                       .port      = 4443,
                       .transport = TransportKind::Tls});
      std::string id;
      if (const auto *mud = ctx_.muds.findByName("Test MUD over WebSocket"))
        id = mud->id;
      else if (auto added = ctx_.muds.add(
                   {.name       = "Test MUD over WebSocket",
                    .host       = "127.0.0.1",
                    .port       = 4080,
                    .transport  = TransportKind::Wss,
                    .path       = "/ws",
                    .characters = {{.name = "Mira"},
                                   {.name = "Oren", .autoLogin = false}}}))
        id = *added;
      ctx_.secrets.set(id, "Mira", "lantern");
      ctx_.settings.update([id](config::Settings &s) {
        s.last = config::LastConnection{.mudId     = id,
                                        .host      = "127.0.0.1",
                                        .port      = 4080,
                                        .character = "Mira"};
      });
      form_->reload(id);
      rebuildConnectTo();
      showForm();
      if (scene == "characters")
        after(300, [this] { form_->editCharacters(); });
      // The sheet is a window of its own, captured alone.
      if (scene == "characters")
        after(1200, [this, finish] { finish(otherWindow(this)); });
      else
        after(600, [this, finish] { finish(this); });
      return;
    }
    if (scene == "theme-editor") {
      // A copy of Night with a blue too dark to read, so the sheet shows a
      // flagged colour; nothing is saved.
      auto theme =
          config::userThemeFrom(*config::findPreset("night"), "Lantern");
      theme.ansi[4] = config::rgb(0x34508A);
      showForm();
      after(300, [this, theme] {
        editTheme(this, ctx_.themes, theme, font_, false, nullptr);
      });
      after(1200, [this, finish] { finish(otherWindow(this)); });
      return;
    }
    if (scene == "settings") {
      openSettings();
      after(600, [this, finish] { finish(otherWindow(this)); });
      return;
    }

    // A smaller window for the theme gallery, with a moment of play in it.
    if (scene == "theme")
      SetClientSize(wxSize(640, 360));

    ConnectRequest request;
    request.options.host = "127.0.0.1";
    request.options.port = port;
    request.name         = "Test MUD";
    connect(request);
    const std::string command = scene == "password" ? "echo"
                                : scene == "flood"  ? "flood 10000"
                                : scene == "theme"  ? "room"
                                                    : "ansi";
    after(800, [this, command] { submit(command, false); });
    if (scene == "flood")
      return;  // stays open, idle, for measuring; quit by signal
    if (scene == "palette")
      after(1400, [this] {
        openPalette();
        if (palette_)
          palette_->type("the");
      });
    after(2000, [this, finish] { finish(this); });
  }

}  // namespace telnetica::app
