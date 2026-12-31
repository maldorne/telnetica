#pragma once

#include <chrono>
#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <wx/dialog.h>
#include <wx/font.h>
#include <wx/frame.h>
#include <wx/timer.h>
#include <wx/weakref.h>

#include "app/agent_service.hpp"
#include "app/app_context.hpp"
#include "app/command_palette.hpp"
#include "app/session_bridge.hpp"
#include "app/theme.hpp"
#include "app/welcome_panel.hpp"
#include "core/log/session_log.hpp"
#include "core/model/connection_order.hpp"
#include "core/model/launch_options.hpp"
#include "core/update/checker.hpp"

class wxMenu;

namespace telnetica::app {

  class InputLine;
  class OutputView;
  class SettingsWindow;
  class TitleBand;

  // The one window: the connection form or the output, and the input line.
  // No toolbar, no status bar; state shows in the title band and as system
  // lines.
  class MainFrame : public wxFrame {
  public:
    explicit MainFrame(AppContext &context);
    ~MainFrame() override;

    // Session events, on the UI thread (see SessionBridge).
    void onLines(std::vector<StyledLine> lines);
    void onPartial(StyledLine line);
    void onState(SessionState state, Failure failure, NetworkError error);
    void onEcho(bool hidden);
    void onEncodingChanged(std::string id);
    // Asks whether to trust a certificate nobody vouches for (a native
    // modal message) and answers the session.
    void onCertificateNeedsTrust(net::CertificateInfo certificate);

    // Drives a demo scene (see LaunchOptions), saves the screenshot when one
    // is asked for, then calls `done` with whether everything worked.
    void playDemo(const LaunchOptions &options, std::function<void(bool)> done);

    // Checks for a newer release in the background when the setting is on
    // and the last check is a day old; silent unless there is one.
    void checkForUpdatesAtStartup();

  private:
    void     buildMenus();
    void     showForm();
    void     paintSeparator();
    void     showOutput();
    void     connect(const ConnectRequest &request);
    void     reconnect();
    void     disconnect();
    void     submit(const std::string &line, bool password);
    void     copy();
    void     cut();
    void     selectAll();
    void     undo();
    bool     inThisWindow() const;
    bool     canUndoDelete() const;
    void     about();
    void     updateTitle();
    void     sendWindowSize();
    // `wasConnected`: the session had connected before it failed.
    wxString failureText(Failure failure, NetworkError error, bool wasConnected) const;
    void     onClose(wxCloseEvent &event);
    void     applySettings(const config::Settings &settings);
    void     choosePreset(std::string_view id);
    // Draws the theme the settings and the connected MUD ask for, when it
    // differs from the one on screen (always with `force`).
    void applyTheme(const config::Settings &settings, bool force);
    // The MUD's theme for the session that starts or ends.
    void     setSessionPreset(std::string preset);
    void     rebuildThemeMenu();
    void     toggleContrast();
    void     changeFontSize(int size);
    void     switchHistory(const std::filesystem::path &file);
    void     storeHistory();
    void     openSettings();
    void     connectToSaved(const std::string &mudId);
    // A saved MUD as the form would connect to it, with the character last
    // used with it.
    ConnectRequest requestFor(const config::Mud &mud) const;
    // AI agents (src/app/agents.cpp): what they may do, on this thread.
    AgentService::Actions agentActions();
    mcp::AgentStatus      agentStatus() const;
    std::expected<void, mcp::HostError>
    connectForAgent(const mcp::ConnectTarget &target, bool replace);
    std::expected<void, mcp::HostError>
    sendForAgent(const std::string &command);
    // The "Agent" mark in the title band and the title, while one is
    // present.
    void updateAgentMark();
    // The saved MUD the Characters sheet is about: the one selected on the
    // start screen while it shows, else the one last connected to; empty for
    // none.
    std::string charactersMudId() const;
    void        openCharacters();
    // The shared MUD directory, as a sheet: Add saves a MUD in the start
    // screen's list, Connect connects to it.
    void openDirectory();
    // The New Connection sheet: Connect connects, Save and Connect also adds
    // the MUD to the list.
    void openNewConnection();
    // The menu's New Connection…: shows the start screen if needed, then the
    // sheet.
    void newConnection();
    // The appearance of a sheet opened now: the system's over the start
    // screen (empty: following it), the session theme's otherwise.
    std::optional<bool> sheetAppearance() const;
    // The command palette's colours: the system's over the start screen.
    Theme paletteTheme() const;
    // The Edit MUD sheet for the saved MUD `id`.
    void openEditMud(const std::string &id);
    // The login for a request with a character that logs in automatically,
    // the password read from the store now.
    std::optional<LoginDetails> loginFor(const ConnectRequest &request);
    void     rebuildConnectTo();
    void     showStatusMenu(wxPoint where);
    void     fitTitleBand();
    bool     confirmDroppingLive();
    void     openPalette();
    // Session logs: started on demand (with the scrollback) or for every
    // session; stopped at disconnect.
    bool                        canLog() const;
    void                        startLog(bool withScrollback);
    void                        stopLog();
    void                        flushLog();
    void                        logFailed(const std::filesystem::path &file);
    void                        showLogsFolder();
    std::vector<PaletteCommand> paletteCommands();
    // Updates: `manual` when the user asked (Check for Updates…), which
    // answers even when there is nothing new or the check failed.
    void checkForUpdates(bool manual);
    void onUpdateChecked(const update::CheckResult &result);
    // Shows the update dialog for `pendingUpdate_` once no modal dialog is
    // up (checked again each second until then).
    void offerPendingUpdate();

    AppContext                                &ctx_;
    Theme                                      theme_;
    wxFont                                     font_;
    std::optional<config::Settings>            applied_;
    std::string appliedPreset_;  // the id on screen
    // The connected MUD's theme, until the session ends or the player
    // chooses one.
    std::string                                sessionPreset_;
    std::vector<std::string>                   themeMenuIds_;
    wxMenu                                    *themeMenu_       = nullptr;
    int                                        themesToken_     = 0;
    bool                                       appliedContrast_ = false;
    int                                        settingsToken_ = 0;
    int                                        displayToken_  = 0;
    std::shared_ptr<int>                       alive_ = std::make_shared<int>(0);
    std::shared_ptr<SessionBridge<MainFrame>>  bridge_;
    std::shared_ptr<Session>                   session_;
    std::optional<ConnectRequest>              last_;     // the latest asked for
    ConnectionOrder<ConnectRequest>            running_;  // the one events are about
    std::filesystem::path                      historyFile_;  // relative to historyDir()
    // The encoding in use, after any switch the server asked for.
    std::string encoding_;
    // The output's size reaches the session once it has held a moment.
    wxTimer        gridTimer_;
    log::SessionLog sessionLog_;
    wxTimer         logTimer_;  // flushes the session log every second
    SessionState   state_     = SessionState::Disconnected;
    std::optional<std::chrono::steady_clock::time_point> reconnectAsked_;
    TitleBand     *band_      = nullptr;
    wxMenu        *connectTo_ = nullptr;
    WelcomePanel  *welcome_   = nullptr;
    OutputView    *output_    = nullptr;
    wxWindow      *separator_ = nullptr;
    bool           inputFocused_ = false;
    InputLine     *input_     = nullptr;
    // Before the settings window, which uses it: destroyed after it.
    std::unique_ptr<AgentService> agents_;
    wxTimer                       agentTimer_;  // looks for agents each second
    bool                          agentShown_  = false;
    bool                          inputHidden_ = false;  // password mode
    // Why the last connection ended, for agents; empty when it was the user.
    Failure                         lastFailure_ = Failure::None;
    std::unique_ptr<SettingsWindow> settingsWindow_;
    CommandPalette *palette_  = nullptr;
    std::unique_ptr<update::Checker> updates_;
    bool                             manualCheck_ = false;  // one is pending
    std::optional<update::Release>   pendingUpdate_;
    wxTimer                          updateTimer_;
    wxWeakRef<wxDialog>              updateDialog_;
  };

}  // namespace telnetica::app
