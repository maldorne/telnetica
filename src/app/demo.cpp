#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <thread>

#include <wx/app.h>
#include <wx/frame.h>
#include <wx/timer.h>
#include <wx/toolbar.h>
#include <wx/toplevel.h>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <boost/json.hpp>

#include "app/characters_dialog.hpp"
#include "app/command_palette.hpp"
#include "app/directory_dialog.hpp"
#include "app/main_frame.hpp"
#include "app/platform.hpp"
#include "app/text.hpp"
#include "app/theme_editor.hpp"
#include "app/title_band.hpp"
#include "app/update_dialog.hpp"
#include "core/config/paths.hpp"
#include "core/directory/fetch.hpp"
#include "core/log/debug_log.hpp"
#include "core/mcp/token.hpp"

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

    // Shows the settings page at `index` (in the order the pages were
    // added), as a click on its toolbar button would. macOS only: elsewhere
    // the pages are tabs, and the first one stays.
    void showSettingsPage(wxTopLevelWindow *window, int index) {
      auto                    *frame = wxDynamicCast(window, wxFrame);
      auto                    *bar   = frame ? frame->GetToolBar() : nullptr;
      const wxToolBarToolBase *tool  = bar ? bar->GetToolByPos(index) : nullptr;
      if (!tool)
        return;
#ifdef __WXOSX__
      bar->OSXSelectTool(tool->GetId());
#endif
      // The editor listens on its toolbar.
      wxCommandEvent click(wxEVT_TOOL, tool->GetId());
      click.SetEventObject(bar);
      bar->GetEventHandler()->ProcessEvent(click);
    }

    // What an agent does in the "agents" scene, through the server as a
    // client would: connect to the test MUD, look at the room, say hello.
    // On its own thread (the server's calls wait for the UI thread). True
    // when every step worked.
    bool playAgent(std::uint16_t port, const std::string &token) {
      namespace asio  = boost::asio;
      namespace beast = boost::beast;
      namespace http  = beast::http;
      namespace json  = boost::json;
      try {
        asio::io_context      io;
        asio::ip::tcp::socket socket(io);
        socket.connect({asio::ip::make_address("127.0.0.1"), port});
        beast::flat_buffer buffer;
        std::string        session;
        const auto         post = [&](const json::value &message) {
          http::request<http::string_body> request(http::verb::post, "/mcp",
                                                   11);
          request.set(http::field::host, "127.0.0.1:" + std::to_string(port));
          request.set(http::field::authorization, "Bearer " + token);
          request.set(http::field::content_type, "application/json");
          if (!session.empty())
            request.set("Mcp-Session-Id", session);
          request.body() = json::serialize(message);
          request.prepare_payload();
          http::write(socket, request);
          http::response<http::string_body> response;
          http::read(socket, buffer, response);
          if (session.empty())
            session = std::string(response["Mcp-Session-Id"]);
          return response;
        };
        const auto tool = [&](int id, std::string_view name,
                              json::object args) {
          const auto response = post(
              {{"jsonrpc", "2.0"},
               {"id", id},
               {"method", "tools/call"},
               {"params", {{"name", name}, {"arguments", std::move(args)}}}});
          const auto reply = json::parse(response.body());
          const bool ok    = response.result_int() == 200 &&
                             reply.at("result").at("isError") == false;
          log::write("demo",
                     "agent " + std::string(name) +
                         (ok ? " worked" : " failed: " + response.body()));
          return ok;
        };
        if (post({{"jsonrpc", "2.0"},
                  {"id", 1},
                  {"method", "initialize"},
                  {"params", {{"protocolVersion", "2025-06-18"}}}})
                .result_int() != 200)
          return false;
        post({{"jsonrpc", "2.0"}, {"method", "notifications/initialized"}});
        return tool(2, "connect", {{"mud", "Test MUD"}}) &&
               tool(3, "send", {{"command", "room"}, {"wait_for", "Exits:"}}) &&
               tool(4, "send",
                    {{"command", "say Hello from an AI agent."},
                     {"wait_for", "^You say"}});
      } catch (const std::exception &e) {
        log::write("demo", std::string("agent failed: ") + e.what());
        return false;
      }
    }

    // The "directory" scene's directory: made-up MUDs, served without the
    // network.
    class FixtureFetcher final : public directory::Fetcher {
    public:
      directory::FetchResult fetch(const std::string &,
                                   const std::atomic<bool> &) override {
        return {.kind = directory::FetchResult::Kind::Ok, .body = R"({
  "schema": 1,
  "muds": [
    {"name": "Ashen Keep", "host": "ashen.example.net", "port": 4000,
     "tls_port": 4443, "language": "en", "encoding": "utf-8",
     "website": "https://ashen.example.net/",
     "description": "Gothic horror in a besieged fortress. Permadeath for the brave, ghosts for everyone else.",
     "tags": ["horror", "roleplay", "permadeath"]},
    {"name": "Brass Meridian", "host": "meridian.example.com", "port": 7777,
     "wss_url": "wss://meridian.example.com/ws", "language": "en-GB",
     "description": "Steampunk airships, trade routes and guild politics.",
     "tags": ["steampunk", "pvp"]},
    {"name": "Cuentos del Norte", "host": "norte.example.org", "port": 5000,
     "language": "es", "encoding": "iso-8859-1",
     "description": "Fantasía épica en español, con clanes y misiones.",
     "tags": ["fantasy", "español"]},
    {"name": "Deepwater Station", "host": "deepwater.example.net", "port": 2323,
     "tls_port": 2324, "language": "en",
     "description": "Science fiction under the ocean floor, built for screen readers.",
     "tags": ["sci-fi", "accessible"]},
    {"name": "Lanterns of Kel", "host": "kel.example.org", "port": 4000,
     "language": "en", "description": "A cosy hack and slash for newcomers.",
     "tags": ["fantasy", "hack and slash", "newbie friendly"]},
    {"name": "Mondo Sommerso", "host": "sommerso.example.it", "port": 6000,
     "language": "it", "description": "Avventure sottomarine in italiano.",
     "tags": ["adventure"]}
  ]
})"};
      }
    };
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

    if (scene == "connect-form" || scene == "new-connection" ||
        scene == "edit-mud" || scene == "characters") {
      // The test MUD's default ports, whichever ports it listens on now: the
      // start screen is only shown, not used to connect. The WebSocket one,
      // played two hours ago as Mira, comes first and is selected, so the
      // Connect button carries a character (their passwords in memory, never
      // the keychain); the TLS one was played three days ago, the plain one
      // never.
      const auto now = std::chrono::system_clock::now();
      if (!ctx_.muds.findByName("Test MUD"))
        ctx_.muds.add({.name = "Test MUD", .host = "127.0.0.1", .port = 4000});
      std::string tlsId;
      if (const auto *mud = ctx_.muds.findByName("Test MUD over TLS"))
        tlsId = mud->id;
      else if (auto added = ctx_.muds.add({.name      = "Test MUD over TLS",
                                           .host      = "127.0.0.1",
                                           .port      = 4443,
                                           .transport = TransportKind::Tls}))
        tlsId = *added;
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
      ctx_.muds.markConnected(id, "Mira", now - std::chrono::hours(2));
      ctx_.muds.markConnected(tlsId, "", now - std::chrono::days(3));
      ctx_.settings.update([id](config::Settings &s) {
        s.last = config::LastConnection{.mudId     = id,
                                        .host      = "127.0.0.1",
                                        .port      = 4080,
                                        .character = "Mira"};
      });
      welcome_->reload(id);
      rebuildConnectTo();
      showForm();
      if (scene == "connect-form") {
        after(600, [this, finish] { finish(this); });
        return;
      }
      after(300, [this, scene, id] {
        if (scene == "new-connection")
          openNewConnection();
        else if (scene == "edit-mud")
          openEditMud(id);
        else
          openCharacters();
      });
      // The sheet is a window of its own, captured alone.
      after(1200, [this, finish] { finish(otherWindow(this)); });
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
    if (scene == "agents" || scene == "agent-settings") {
      // Agents on, on a port beside the test MUD's (whose listeners take the
      // four after it), never the default one; the warning taken as read.
      const auto agentPort = static_cast<std::uint16_t>(port + 5);
      // The same token at every run (in memory, as every secret in the
      // scenes), so the screenshot only changes with the interface.
      ctx_.secrets.set(mcp::kTokenStoreId, mcp::kTokenStoreName,
                       "0f1e2d3c4b5a69780f1e2d3c4b5a69780f1e2d3c4b5a6978"
                       "0f1e2d3c4b5a6978");
      ctx_.settings.update([agentPort](config::Settings &s) {
        s.agentsEnabled     = true;
        s.agentsNoticeShown = true;
        s.agentPort         = agentPort;
      });
      if (scene == "agent-settings") {
        openSettings();
        after(400, [this] { showSettingsPage(otherWindow(this), 3); });
        after(1200, [this, finish] { finish(otherWindow(this)); });
        return;
      }
      if (!ctx_.muds.findByName("Test MUD"))
        ctx_.muds.add({.name = "Test MUD", .host = "127.0.0.1", .port = port});
      // Joined on this thread once it has handed back its result.
      auto worker = std::make_shared<std::thread>();
      *worker     = std::thread([this, worker, agentPort, finish,
                                 token = agents_->token(),
                                 alive = std::weak_ptr<int>(alive_)] {
        const bool ok = playAgent(agentPort, token);
        wxTheApp->CallAfter([this, worker, ok, finish, alive] {
          worker->join();
          if (alive.expired())
            return;
          updateAgentMark();
          after(600, [this, ok, finish] { finish(ok ? this : nullptr); });
        });
      });
      return;
    }
    if (scene == "directory") {
      // A made-up directory, never fetched; its copy goes to the scene's own
      // data folder.
      ctx_.directoryFetcher = std::make_shared<FixtureFetcher>();
      showForm();
      after(300, [this] { openDirectory(); });
      after(1400, [this, finish] { finish(otherWindow(this)); });
      return;
    }
    if (scene == "software-update") {
      // A made-up release, never fetched, against a fixed version, so the
      // picture does not change with each release.
      update::Release release{
          .tag     = "v0.2.0",
          .version = {0, 2, 0, {}},
          .name    = "Telnetica 0.2.0",
          .url   = "https://github.com/maldorne/telnetica/releases/tag/v0.2.0",
          .notes = "## What's new\n\n"
                   "- SSH connections, with keys from your agent.\n"
                   "- GMCP and MSDP: room and vitals data from the MUD.\n"
                   "- A mapper that draws the rooms you walk through.\n\n"
                   "## Fixes\n\n"
                   "- Reconnecting keeps the character you chose.\n"
                   "- Long lines wrap at the window's edge again.",
          .prerelease = true};
      showForm();
      auto *dialog = new UpdateDialog(this, release, "0.1.1", theme_.dark, {});
      dialog->Show();
      after(600, [this, finish] { finish(otherWindow(this)); });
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
