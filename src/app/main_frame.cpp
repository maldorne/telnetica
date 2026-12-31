#include "app/main_frame.hpp"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <system_error>
#include <utility>

#include <wx/aboutdlg.h>
#include <wx/event.h>
#include <wx/filename.h>
#include <wx/menu.h>
#include <wx/modalhook.h>
#include <wx/msgdlg.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/stdpaths.h>
#include <wx/textctrl.h>
#include <wx/textentry.h>
#include <wx/toplevel.h>
#include <wx/utils.h>
#include <wx/weakref.h>

#include "app/app_icon.hpp"
#include "app/characters_dialog.hpp"
#include "app/directory_dialog.hpp"
#include "app/input_line.hpp"
#include "app/mud_sheet.hpp"
#include "app/output_view.hpp"
#include "app/platform.hpp"
#include "app/settings_window.hpp"
#include "app/text.hpp"
#include "app/title_band.hpp"
#include "app/update_dialog.hpp"
#include "app/welcome_panel.hpp"
#include "core/config/paths.hpp"
#include "core/encoding/encoding.hpp"
#include "core/log/debug_log.hpp"
#include "core/model/connect_form.hpp"
#include "core/model/font_size.hpp"
#include "core/model/welcome.hpp"
#include "core/net/websocket_transport.hpp"
#include "core/session/history_file.hpp"
#include "core/update/state.hpp"

namespace telnetica::app {

  namespace {

    // "wss://host:port/path", the port left out when it is the scheme's.
    std::string webSocketUrl(const ConnectOptions &o) {
      const bool secure = o.transport == TransportKind::Wss;
      return std::string(secure ? "wss://" : "ws://") +
             net::webSocketHostHeader(o.host, o.port, secure) + o.path;
    }

    // What the title band shows after the encoding: the way the connection
    // goes, when it is not plain telnet.
    wxString transportTag(TransportKind kind) {
      switch (kind) {
      case TransportKind::Telnet:
        return {};
      case TransportKind::Tls:
        return "TLS";
      case TransportKind::Wss:
      case TransportKind::Ws:
        return fromUtf8(transportId(kind));
      }
      return {};
    }

    enum MenuId : int {
      IdNewConnection = wxID_HIGHEST + 1,
      IdBrowseDirectory,
      IdReconnect,
      IdCharacters,
      IdDisconnect,
      IdToggleLog,
      IdShowLogsFolder,
      IdCommandPalette,
      IdUndo,
      // Own ids for the Edit menu: on macOS wx maps the stock ids to the
      // native copy:/cut:/paste:/selectAll: actions, which go to the focused
      // input field and never reach the output view's selection.
      IdCut,
      IdCopy,
      IdPaste,
      IdSelectAll,
      IdBigger,
      IdSmaller,
      IdActualSize,
      IdScrollToEnd,
      IdIncreaseContrast,
      IdShowDebugLog,
      IdThirdPartyNotices,
      IdCheckUpdates,
      IdThemeFirst = wxID_HIGHEST + 100,
      IdThemeLast      = IdThemeFirst + 99,
      IdConnectToFirst = wxID_HIGHEST + 200,
      IdConnectToLast  = IdConnectToFirst + 499,
    };

    update::Version runningVersion() {
      return update::parseVersion(TELNETICA_VERSION)
          .value_or(update::Version{});
    }

    // Why a check asked for from the menu failed, in a sentence.
    wxString updateFailureText(update::Failure failure) {
      switch (failure) {
      case update::Failure::Network:
        return tr("Telnetica could not reach GitHub. Check your internet "
                  "connection.");
      case update::Failure::Certificate:
        return tr("GitHub's certificate could not be verified.");
      case update::Failure::Timeout:
        return tr("GitHub did not answer in time.");
      case update::Failure::None:
      case update::Failure::Unexpected:
      case update::Failure::Cancelled:
        break;
      }
      return tr("GitHub answered something unexpected. Try again later.");
    }

    // A modal dialog is up: an application-modal one (message boxes
    // included) or a sheet.
    bool modalShown() {
      if (wxModalDialogHook::GetOpenCount() > 0)
        return true;
      for (auto *window : wxTopLevelWindows)
        if (auto *dialog = dynamic_cast<wxDialog *>(window);
            dialog && dialog->IsShown() &&
            dialog->GetModality() != wxDIALOG_MODALITY_NONE)
          return true;
      return false;
    }

    // Shipped beside the app: in the bundle's resources on macOS, beside
    // the executable elsewhere.
    wxString noticesFile() {
#ifdef __WXOSX__
      const wxString dir = wxStandardPaths::Get().GetResourcesDir();
#else
      const wxString dir = wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath();
#endif
      return dir + wxFILE_SEP_PATH + "third-party-notices.md";
    }

    wxString reconnectHint() {
#ifdef __WXOSX__
      return tr("Press ⌘R to reconnect.");
#else
      return tr("Press Ctrl+R to reconnect.");
#endif
    }

    wxString reconnectAgainHint() {
#ifdef __WXOSX__
      return tr("Press ⌘R again to reconnect.");
#else
      return tr("Press Ctrl+R again to reconnect.");
#endif
    }

    // Shortcut text as the platform writes it.
    wxString shortcutLabel(char key, bool shift) {
#ifdef __WXOSX__
      return wxString::FromUTF8(shift ? "⇧⌘" : "⌘") + wxString(key);
#else
      return (shift ? "Ctrl+Shift+" : "Ctrl+") + wxString(key);
#endif
    }

    // The same shortcut in words, for speech.
    wxString spokenShortcut(char key, bool shift) {
#ifdef __WXOSX__
      if (shift)
        // TRANSLATORS: a keyboard shortcut as VoiceOver speaks it; %c is the
        // key's letter. Use the key names the system's own speech uses.
        return wxString::Format(tr("Command Shift %c"), key);
      // TRANSLATORS: a keyboard shortcut as VoiceOver speaks it; %c is the
      // key's letter.
      return wxString::Format(tr("Command %c"), key);
#else
      if (shift)
        // TRANSLATORS: a keyboard shortcut as a screen reader speaks it; %c
        // is the key's letter. Use the key names the system's own speech
        // uses.
        return wxString::Format(tr("Control Shift %c"), key);
      // TRANSLATORS: a keyboard shortcut as a screen reader speaks it; %c is
      // the key's letter.
      return wxString::Format(tr("Control %c"), key);
#endif
    }

    // A second Reconnect within this time confirms dropping a live session.
    constexpr auto reconnectConfirmWindow = std::chrono::seconds(3);
    // How long the output's size must hold before the server is told.
    constexpr int gridSettleMs = 200;
    // How often the session log is written to disk.
    constexpr int logFlushMs = 1000;

    std::tm localNow() {
      const std::time_t now = std::time(nullptr);
      std::tm           local{};
#ifdef _WIN32
      localtime_s(&local, &now);
#else
      localtime_r(&now, &local);
#endif
      return local;
    }

    wxString pathText(const std::filesystem::path &path) {
      return wxString::FromUTF8(config::pathToUtf8(path));
    }

    // The smallest usable area below the title band.
    const wxSize kMinClientSize(480, 320);

    wxTextCtrl *focusedText() {
      return dynamic_cast<wxTextCtrl *>(wxWindow::FindFocus());
    }

    // Any text field, the input line included.
    bool focusInText() {
      return dynamic_cast<wxTextEntry *>(wxWindow::FindFocus()) != nullptr;
    }

    // The window the user is working in: the one with the keyboard focus,
    // else the active one. Our own menu ids reach the main window whichever
    // window is in front (on macOS the other windows have no menu bar).
    wxWindow *activeWindow() {
      if (auto *top = wxGetTopLevelParent(wxWindow::FindFocus()))
        return top;
      if (auto *top = wxGetTopLevelParent(wxGetActiveWindow()))
        return top;
      for (auto *window : wxTopLevelWindows)
        if (auto *top = dynamic_cast<wxTopLevelWindow *>(window); top && top->IsActive())
          return top;
      return nullptr;
    }

    // A secret never reaches the clipboard.
    bool isPassword(const wxTextCtrl *text) {
      return text->HasFlag(wxTE_PASSWORD);
    }

    // Why a value of the wrong type was ignored.
    wxString typeReason(const config::ConfigProblem &p) {
      switch (p.expected) {
      case config::ValueType::Boolean:
        return wxString::Format(tr("%s must be true or false, so it was ignored"),
                                fromUtf8(p.detail));
      case config::ValueType::Integer:
        return wxString::Format(tr("%s must be a whole number, so it was ignored"),
                                fromUtf8(p.detail));
      case config::ValueType::String:
        return wxString::Format(tr("%s must be text in quotes, so it was ignored"),
                                fromUtf8(p.detail));
      }
      return wxString::Format(tr("%s has the wrong type, so it was ignored"),
                              fromUtf8(p.detail));
    }

    // Why a file, or a line of it, was not used, to follow "Could not read
    // FILE, line N: ". The parser's own message is English and goes to the
    // debug log only.
    wxString problemReason(const config::ConfigProblem &p) {
      using config::ProblemCode;
      switch (ProblemCode{p.code}) {
      case ProblemCode::NoHomeDirectory:
        return tr("your home folder could not be found");
      case ProblemCode::FolderUnreadable:
        return tr("the folder cannot be opened");
      case ProblemCode::FileUnchecked:
        return tr("the file cannot be checked");
      case ProblemCode::FileUnreadable:
        return tr("the file cannot be read");
      case ProblemCode::Parse:
        return tr("the file is not valid TOML");
      case ProblemCode::MissingHost:
        return tr("the host is missing");
      case ProblemCode::BadHost:
        return tr("the host must be a name or address, without a user name or path");
      case ProblemCode::BadPort:
        return tr("the port must be a number from 1 to 65535");
      case ProblemCode::DuplicateName:
        return wxString::Format(tr("a MUD named %s already exists"), fromUtf8(p.detail));
      case ProblemCode::WrongType:
        return typeReason(p);
      case ProblemCode::BadValue:
        return wxString::Format(tr("%s has a value Telnetica does not know, so it was ignored"),
                                fromUtf8(p.detail));
      case ProblemCode::UnknownTransport:
        // TRANSLATORS: %s is the word in the file, e.g. "wss".
        return wxString::Format(tr("the connection type %s is not one this "
                                   "version of Telnetica knows, "
                                   "so the MUD was left out"),
                                fromUtf8(p.detail));
      case ProblemCode::BadColour:
        // TRANSLATORS: %s is a key in a theme file, e.g. "ansi.red".
        return wxString::Format(tr("%s is missing or is not a colour written "
                                   "as #RRGGBB, so the theme was left out"),
                                fromUtf8(p.detail));
      case ProblemCode::BadBase:
        return tr("base must be \"dark\" or \"light\", so the theme was left "
                  "out");
      case ProblemCode::DuplicateThemeName:
        return wxString::Format(tr("a theme named %s already exists"),
                                fromUtf8(p.detail));
      }
      return tr("the file cannot be used");
    }

    wxString problemText(const config::ConfigProblem &p) {
      using config::ProblemCode;
      const wxString file = wxString::FromUTF8(config::pathToUtf8(p.file));
      const auto inLine = [&p, &file] {
        if (p.line > 0)
          return wxString::Format(tr("Could not read %s, line %d: %s"), file,
                                  p.line, problemReason(p));
        return wxString::Format(tr("Could not read %s: %s"), file, problemReason(p));
      };
      switch (ProblemCode{p.code}) {
      case ProblemCode::NoHomeDirectory:
        return wxString::Format(
            tr("Your home folder could not be found, so settings are kept in %s for now."),
            file);
      case ProblemCode::FolderUnreadable:
        return wxString::Format(tr("Could not open the folder %s."), file);
      case ProblemCode::FileUnchecked:
        return wxString::Format(tr("Could not check %s."), file);
      case ProblemCode::FileUnreadable:
        return wxString::Format(tr("Could not read %s."), file);
      case ProblemCode::Parse:
      case ProblemCode::MissingHost:
      case ProblemCode::BadHost:
      case ProblemCode::BadPort:
      case ProblemCode::DuplicateName:
      case ProblemCode::WrongType:
      case ProblemCode::BadValue:
      case ProblemCode::UnknownTransport:
      case ProblemCode::BadColour:
      case ProblemCode::BadBase:
      case ProblemCode::DuplicateThemeName:
        return inLine();
      }
      return inLine();
    }

  }  // namespace

  MainFrame::~MainFrame() {
    gridTimer_.Stop();
    logTimer_.Stop();
    agentTimer_.Stop();
    updateTimer_.Stop();
    unwatchDisplayOptions(displayToken_);
  }

  MainFrame::MainFrame(AppContext &context)
      : wxFrame(nullptr, wxID_ANY, "Telnetica", wxDefaultPosition,
                wxSize(920, 640)),
        ctx_(context),
        theme_(themeFor(context.settings.get(), context.themes,
                        wxSystemSettings::GetAppearance().IsDark())),
        font_(makeGameFont(context.settings.get().fontFamily,
                           context.settings.get().fontSize)) {
    SetMinClientSize(kMinClientSize);
    setAppIcon(this);
    bridge_ = std::make_shared<SessionBridge<MainFrame>>(this, alive_);

    useUnifiedTitleBar(this);
    band_      = new TitleBand(this, theme_);
    welcome_   = new WelcomePanel(this, ctx_.muds, ctx_.secrets);
    output_    = new OutputView(this, theme_, font_, tr("Game output"));
    separator_ = new wxWindow(this, wxID_ANY, wxDefaultPosition, wxSize(-1, 1));
    separator_->SetBackgroundColour(theme_.separator);
    input_ = new InputLine(this, theme_, font_);

    auto *sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(band_, wxSizerFlags().Expand());
    sizer->Add(welcome_, wxSizerFlags(1).Expand());
    sizer->Add(output_, wxSizerFlags(1).Expand());
    sizer->Add(separator_, wxSizerFlags().Expand());
    sizer->Add(input_, wxSizerFlags().Expand());
    SetSizer(sizer);
    fitTitleBand();
    band_->onStatusClicked = [this](wxPoint where) { showStatusMenu(where); };
    // wx sends the full-screen event when the change starts, before the
    // window's style says full screen; the size events that follow carry the
    // new state, so the band is fitted on every resize too (a no-op unless
    // the title bar's height changed).
    Bind(wxEVT_SIZE, [this](wxSizeEvent &e) {
      fitTitleBand();
      e.Skip();
    });
    Bind(wxEVT_FULLSCREEN, [this](wxFullScreenEvent &e) {
      fitTitleBand();
      e.Skip();
    });
    // The start screen follows the system's light or dark mode as it
    // changes.
    Bind(wxEVT_SYS_COLOUR_CHANGED, [this](wxSysColourChangedEvent &e) {
      if (welcome_->IsShown())
        band_->setTheme(systemTheme());
      e.Skip();
    });
    welcome_->onMudsChanged     = [this] { rebuildConnectTo(); };
    welcome_->onBrowseDirectory = [this] { openDirectory(); };
    welcome_->onNewConnection   = [this] { openNewConnection(); };
    welcome_->onEdit = [this](const std::string &id) { openEditMud(id); };

    welcome_->onConnect = [this](const ConnectRequest &r) {
      // Connecting from the start screen over a live session is deliberate:
      // no confirmation.
      reconnectAsked_.reset();
      connect(r);
    };
    // Back to the session the start screen was opened over, live or ended.
    welcome_->onCancel = [this] {
      if (!session_)
        return false;
      showOutput();
      return true;
    };
    if (!ctx_.problems.empty()) {
      wxString text;
      for (const auto &p : ctx_.problems) {
        const wxString line = problemText(p);
        output_->appendSystem(line);  // shown when the output first appears
        text += (text.empty() ? "" : "\n") + line;
      }
      welcome_->showNotice(text);
    }
    input_->onSubmit = [this](const std::string &line, bool password) {
      submit(line, password);
    };
    input_->onPage   = [this](int pages) { output_->scrollByPages(pages); };
    // A window being dragged to a new size would send one NAWS per step;
    // the server gets the size once it settles.
    gridTimer_.SetOwner(this);
    Bind(
        wxEVT_TIMER, [this](wxTimerEvent &) { sendWindowSize(); },
        gridTimer_.GetId());
    output_->onGridChanged = [this](int, int) {
      gridTimer_.StartOnce(gridSettleMs);
    };
    logTimer_.SetOwner(this);
    Bind(
        wxEVT_TIMER, [this](wxTimerEvent &) { flushLog(); }, logTimer_.GetId());
    // On screen, a system line ends the partial line as it is: so it does in
    // the log.
    output_->onSystemLine = [this](const StyledLine &line) {
      sessionLog_.commitPartial();
      sessionLog_.append(line);
      if (agents_) {
        agents_->transcript().commitPartial();
        agents_->transcript().append(line.text);
      }
    };
    input_->onFocusChanged = [this](bool focused) {
      inputFocused_ = focused;
      paintSeparator();
    };

    // AI agents: started now if Settings has them on.
    agents_ = std::make_unique<AgentService>(ctx_.settings, ctx_.secrets,
                                             ctx_.paths.agentTokenFile(),
                                             agentActions());
    agentTimer_.SetOwner(this);
    Bind(
        wxEVT_TIMER, [this](wxTimerEvent &) { updateAgentMark(); },
        agentTimer_.GetId());
    agentTimer_.Start(1000);

    updates_ =
        std::make_unique<update::Checker>(ctx_.updateFetcher, runningVersion());
    updateTimer_.SetOwner(this);
    Bind(
        wxEVT_TIMER, [this](wxTimerEvent &) { offerPendingUpdate(); },
        updateTimer_.GetId());

    buildMenus();
    applySettings(ctx_.settings.get());
    settingsToken_ = ctx_.settings.subscribe(
        [this](const config::Settings &s) { applySettings(s); });
    // Following the system's contrast: its changes apply at once.
    displayToken_ = watchDisplayOptions([this] { applySettings(ctx_.settings.get()); });
    // A theme saved, added or deleted: the menu lists it, and the one on
    // screen is drawn again.
    themesToken_ = ctx_.themes.subscribe([this] {
      rebuildThemeMenu();
      applyTheme(ctx_.settings.get(), true);
    });
    Bind(wxEVT_CLOSE_WINDOW, &MainFrame::onClose, this);
    showForm();
    updateTitle();
    Centre();
  }

  void MainFrame::buildMenus() {
    auto *connection = new wxMenu;
    connection->Append(IdNewConnection, tr("New Connection…\tCtrl+N"));
    connection->Append(IdBrowseDirectory, tr("Browse Directory…"));
    connectTo_ = new wxMenu;
    connection->AppendSubMenu(connectTo_, tr("Connect To"));
    connection->Append(IdCharacters, tr("Characters…"));
    connection->Append(IdReconnect, tr("Reconnect\tCtrl+R"));
    connection->Append(IdDisconnect, tr("Disconnect\tCtrl+Shift+D"));
    connection->AppendSeparator();
    connection->Append(IdToggleLog, tr("Start Log"));
    connection->Append(IdShowLogsFolder, tr("Show Logs Folder"));
    connection->AppendSeparator();
    connection->Append(IdCommandPalette, tr("Command Palette…\tCtrl+Shift+P"));
    connection->AppendSeparator();
    connection->Append(wxID_CLOSE, tr("Close Window\tCtrl+W"));
    connection->Append(wxID_EXIT);  // macOS moves it to the application menu

    auto *edit = new wxMenu;
    edit->Append(IdUndo, tr("Undo\tCtrl+Z"));
    edit->AppendSeparator();
    edit->Append(IdCut, tr("Cut\tCtrl+X"));
    edit->Append(IdCopy, tr("Copy\tCtrl+C"));
    edit->Append(IdPaste, tr("Paste\tCtrl+V"));
    edit->AppendSeparator();
    edit->Append(IdSelectAll, tr("Select All\tCtrl+A"));
    edit->AppendSeparator();
    edit->Append(wxID_PREFERENCES, tr("Settings…\tCtrl+,"));  // macOS moves it to the application menu

    themeMenu_   = new wxMenu;
    auto *themes = themeMenu_;
    rebuildThemeMenu();
    auto *view = new wxMenu;
    // TRANSLATORS: the colour scheme of the game text (Paper, Night, ...),
    // as a menu name and as the screen reader's name for the list.
    view->AppendSubMenu(themes, tr("Theme"));
    view->AppendCheckItem(IdIncreaseContrast, tr("Increase Contrast"));
    view->AppendSeparator();
    view->Append(IdBigger, tr("Bigger\tCtrl+="));
    view->Append(IdSmaller, tr("Smaller\tCtrl+-"));
    view->Append(IdActualSize, tr("Actual Size\tCtrl+0"));
    view->AppendSeparator();
    view->Append(IdScrollToEnd, tr("Scroll to End"));

    auto *help = new wxMenu;
    help->Append(IdShowDebugLog, tr("Show Debug Log"));
    help->Append(IdThirdPartyNotices, tr("Third-Party Notices"));
#ifndef __WXOSX__
    help->AppendSeparator();
    help->Append(IdCheckUpdates, tr("Check for Updates…"));
#endif
    help->Append(wxID_ABOUT, tr("About Telnetica"));  // macOS moves it to the application menu

    auto *bar = new wxMenuBar;
    bar->Append(connection, tr("&Connection"));
    bar->Append(edit, tr("&Edit"));
    bar->Append(view, tr("&View"));
    bar->Append(help, tr("&Help"));
    SetMenuBar(bar);
#ifdef __WXOSX__
    // In the application menu, under About, as Mac apps have it.
    if (wxMenu *apple = bar->OSXGetAppleMenu()) {
      size_t about = 0;
      apple->FindChildItem(wxApp::s_macAboutMenuItemId, &about)
          ? apple->Insert(about + 1, IdCheckUpdates, tr("Check for Updates…"))
          : apple->Insert(0, IdCheckUpdates, tr("Check for Updates…"));
    }
#endif
    rebuildConnectTo();

    Bind(
        wxEVT_MENU, [this](wxCommandEvent &) { newConnection(); },
        IdNewConnection);
    Bind(
        wxEVT_MENU, [this](wxCommandEvent &) { openDirectory(); },
        IdBrowseDirectory);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { reconnect(); }, IdReconnect);
    Bind(
        wxEVT_MENU, [this](wxCommandEvent &) { openCharacters(); },
        IdCharacters);
    Bind(
        wxEVT_UPDATE_UI,
        [this](wxUpdateUIEvent &e) { e.Enable(!charactersMudId().empty()); },
        IdCharacters);
    Bind(wxEVT_MENU, [this](wxCommandEvent &e) {
      const auto i = static_cast<std::size_t>(e.GetId() - IdConnectToFirst);
      if (i < ctx_.muds.muds().size())
        connectToSaved(ctx_.muds.muds()[i].id);
    }, IdConnectToFirst, IdConnectToLast);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { disconnect(); }, IdDisconnect);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { openPalette(); }, IdCommandPalette);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &) {
          if (sessionLog_.isOpen())
            stopLog();
          else if (canLog())
            startLog(true);
        },
        IdToggleLog);
    Bind(
        wxEVT_UPDATE_UI,
        [this](wxUpdateUIEvent &e) {
          e.SetText(sessionLog_.isOpen() ? tr("Stop Log") : tr("Start Log"));
          e.Enable(sessionLog_.isOpen() || canLog());
        },
        IdToggleLog);
    Bind(
        wxEVT_MENU, [this](wxCommandEvent &) { showLogsFolder(); },
        IdShowLogsFolder);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { Close(); }, wxID_EXIT);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) {
      // The window in front, which is not always this one; this one when
      // none can be told.
      if (auto *window = activeWindow())
        window->Close();
      else
        Close();
    }, wxID_CLOSE);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent &e) {
      e.Enable(state_ != SessionState::Disconnected);
    }, IdDisconnect);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent &e) {
      e.Enable(last_.has_value());
    }, IdReconnect);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { undo(); }, IdUndo);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent &e) {
      e.Enable((focusInText() && focusedTextCanUndo()) || canUndoDelete());
    }, IdUndo);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { copy(); }, IdCopy);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { cut(); }, IdCut);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { selectAll(); }, IdSelectAll);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { about(); }, wxID_ABOUT);
    Bind(
        wxEVT_MENU, [this](wxCommandEvent &) { checkForUpdates(true); },
        IdCheckUpdates);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { openSettings(); }, wxID_PREFERENCES);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) {
      revealInFileManager(wxString::FromUTF8(config::pathToUtf8(ctx_.paths.logFile())));
    }, IdShowDebugLog);
    Bind(wxEVT_MENU, [](wxCommandEvent &) {
      const wxString file = noticesFile();
      if (!wxFileName::FileExists(file) || !wxLaunchDefaultApplication(file))
        revealInFileManager(file);
    }, IdThirdPartyNotices);
    Bind(wxEVT_MENU, [](wxCommandEvent &) {
      if (auto *text = focusedText())
        text->Paste();
    }, IdPaste);
    Bind(wxEVT_MENU, [this](wxCommandEvent &e) {
      const auto i = static_cast<std::size_t>(e.GetId() - IdThemeFirst);
      if (i < themeMenuIds_.size())
        choosePreset(themeMenuIds_[i]);
    }, IdThemeFirst, IdThemeLast);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent &e) {
      const auto i = static_cast<std::size_t>(e.GetId() - IdThemeFirst);
      e.Check(i < themeMenuIds_.size() && themeMenuIds_[i] == appliedPreset_);
    }, IdThemeFirst, IdThemeLast);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { toggleContrast(); }, IdIncreaseContrast);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent &e) {
      e.Check(increasedContrastNow(ctx_.settings.get()));
    }, IdIncreaseContrast);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) {
      changeFontSize(biggerFontSize(ctx_.settings.get().fontSize));
    }, IdBigger);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) {
      changeFontSize(smallerFontSize(ctx_.settings.get().fontSize));
    }, IdSmaller);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) {
      changeFontSize(config::kDefaultFontSize);
    }, IdActualSize);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { output_->scrollToEnd(); }, IdScrollToEnd);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent &e) {
      e.Enable(output_->IsShown());
    }, IdScrollToEnd);
  }

  // The user theme list in View > Theme: built-ins, a separator, the
  // user's own.
  void MainFrame::rebuildThemeMenu() {
    while (themeMenu_->GetMenuItemCount() > 0)
      themeMenu_->Destroy(themeMenu_->FindItemByPosition(0));
    themeMenuIds_.clear();
    bool userSeen = false;
    for (const auto &entry : presetEntries(ctx_.themes)) {
      if (IdThemeFirst + static_cast<int>(themeMenuIds_.size()) > IdThemeLast)
        break;
      if (entry.user && !userSeen) {
        themeMenu_->AppendSeparator();
        userSeen = true;
      }
      themeMenu_->AppendRadioItem(IdThemeFirst +
                                      static_cast<int>(themeMenuIds_.size()),
                                  menuLabel(entry.label));
      themeMenuIds_.push_back(entry.id);
    }
  }

  void MainFrame::applySettings(const config::Settings &s) {
    // Choosing a theme ends the connected MUD's own for this session.
    if (applied_ && applied_->preset != s.preset)
      sessionPreset_.clear();
    applyTheme(s, false);
    output_->setCapacity(s.scrollbackLines);
    output_->setAnnounce(s.announceLines);
    applied_ = s;
  }

  void MainFrame::setSessionPreset(std::string preset) {
    if (preset == sessionPreset_)
      return;
    sessionPreset_ = std::move(preset);
    applyTheme(ctx_.settings.get(), false);
  }

  void MainFrame::applyTheme(const config::Settings &s, bool force) {
    const bool        contrast = increasedContrastNow(s);
    const std::string preset =
        activePreset(s, ctx_.themes, theme_.dark, sessionPreset_);
    const bool looks = force || !applied_ || appliedPreset_ != preset ||
                       applied_->fontFamily != s.fontFamily ||
                       applied_->fontSize != s.fontSize ||
                       appliedContrast_ != contrast;
    appliedPreset_   = preset;
    appliedContrast_ = contrast;
    if (looks) {
      theme_ = themeFor(s, ctx_.themes, theme_.dark, sessionPreset_);
      font_  = makeGameFont(s.fontFamily, s.fontSize);
      output_->setAppearance(theme_, font_);
      input_->setAppearance(theme_, font_);
      // The window's chrome follows the preset's darkness while a session is
      // shown; the start screen keeps the system's colours.
      if (!welcome_->IsShown()) {
        setDarkAppearance(this, theme_.dark);
        band_->setTheme(theme_);
      }
      paintSeparator();
      if (palette_)
        palette_->applyTheme(paletteTheme());
      Layout();
    }
  }

  // Flips the contrast on screen: from then on it no longer follows the
  // system.
  void MainFrame::toggleContrast() {
    const bool on = !increasedContrastNow(ctx_.settings.get());
    ctx_.settings.update([on](config::Settings &s) {
      s.contrast = on ? config::Contrast::On : config::Contrast::Off;
    });
  }

  // Also when it is already the global one: the connected MUD's own theme
  // gives way to the one the player chose.
  void MainFrame::choosePreset(std::string_view id) {
    sessionPreset_.clear();
    ctx_.settings.update([id](config::Settings &s) { s.preset = std::string(id); });
    applyTheme(ctx_.settings.get(), false);
  }

  void MainFrame::changeFontSize(int size) {
    ctx_.settings.update([size](config::Settings &s) { s.fontSize = size; });
  }

  // The line above the input takes the accent while the input has focus: a
  // quiet stand-in for the system focus ring.
  void MainFrame::paintSeparator() {
    separator_->SetBackgroundColour(inputFocused_ ? theme_.accent : theme_.separator);
    separator_->Refresh();
  }

  // The start screen is drawn in the system's colours, whatever the theme.
  void MainFrame::showForm() {
    followSystemAppearance(this);
    band_->setTheme(systemTheme());
    welcome_->reload();  // the list may have changed while it was hidden
    welcome_->Show();
    output_->Hide();
    separator_->Hide();
    input_->Hide();
    Layout();
    welcome_->focus();
  }

  void MainFrame::showOutput() {
    setDarkAppearance(this, theme_.dark);
    band_->setTheme(theme_);
    welcome_->Hide();
    output_->Show();
    separator_->Show();
    input_->Show();
    Layout();
    input_->focus();
  }

  void MainFrame::connect(const ConnectRequest &request) {
    last_ = request;
    running_.requested(request);
    switchHistory(historyFile(request.mudId, request.options.host,
                              request.options.port));
    const bool saved = ctx_.settings.update([&request](config::Settings &s) {
      s.last = config::LastConnection{request.mudId,
                                      request.options.host,
                                      request.options.port,
                                      request.options.encoding,
                                      request.options.transport,
                                      request.options.path,
                                      request.character};
    });
    if (!saved)
      output_->appendSystem(tr("Could not save settings."));
    showOutput();
    if (!session_)
      session_ = ctx_.engine.createSession(bridge_);
    ConnectOptions options = request.options;
    options.localEcho      = ctx_.settings.get().localEcho;
    options.screenReader   = screenReaderActive();
    options.knownHosts     = ctx_.knownHosts;
    options.login          = loginFor(request);
    gridTimer_.Stop();
    sendWindowSize();
    session_->connect(options);
  }

  std::optional<LoginDetails>
  MainFrame::loginFor(const ConnectRequest &request) {
    if (request.character.empty())
      return std::nullopt;
    const config::Mud *mud = ctx_.muds.find(request.mudId);
    const auto        *character =
        mud ? config::findCharacter(*mud, request.character) : nullptr;
    if (!character || !character->autoLogin)
      return std::nullopt;
    LoginDetails login{.name = character->name, .password = {}};
    if (ctx_.secrets.available()) {
      if (auto password = ctx_.secrets.get(mud->id, character->name); !password)
        output_->appendSystem(
            wxString::Format(tr("Could not read the password of %s: only the "
                                "name will be sent."),
                             fromUtf8(character->name)));
      else if (*password)
        login.password = std::move(**password);
    }
    return login;
  }

  std::string MainFrame::charactersMudId() const {
    if (welcome_->IsShown())
      return welcome_->selectedMudId();
    if (last_ && ctx_.muds.find(last_->mudId))
      return last_->mudId;
    return {};
  }

  void MainFrame::openCharacters() {
    if (modalShown())
      return;
    if (welcome_->IsShown()) {
      const std::string id = welcome_->selectedMudId();
      if (id.empty())
        return;
      editCharacters(this, ctx_.muds, ctx_.secrets, id,
                     welcome_->selectedCharacter(), std::nullopt,
                     [this, id](const std::string &chosen) {
                       welcome_->reload(id);
                       if (welcome_->selectedMudId() == id)
                         welcome_->setCharacter(chosen);
                       welcome_->focus();
                     });
      return;
    }
    const std::string id = charactersMudId();
    if (id.empty())
      return;
    editCharacters(this, ctx_.muds, ctx_.secrets, id, last_->character,
                   theme_.dark, [this, id](const std::string &chosen) {
                     // Reconnecting logs in as the character chosen.
                     if (last_ && last_->mudId == id)
                       last_->character = chosen;
                     welcome_->reload(id);
                     input_->focus();
                   });
  }

  std::optional<bool> MainFrame::sheetAppearance() const {
    if (welcome_->IsShown())
      return std::nullopt;
    return theme_.dark;
  }

  Theme MainFrame::paletteTheme() const {
    return welcome_->IsShown() ? systemTheme() : theme_;
  }

  // The menu's New Connection…: the start screen, then the sheet on it.
  void MainFrame::newConnection() {
    if (modalShown())
      return;
    if (!welcome_->IsShown())
      showForm();
    openNewConnection();
  }

  void MainFrame::openNewConnection() {
    if (modalShown())
      return;
    openMudSheet(this, MudSheet::Mode::New, ctx_.muds, ctx_.themes,
                 ctx_.secrets, {}, ctx_.settings.get().defaultEncoding,
                 std::nullopt, [this](const MudSheet &sheet) {
                   if (sheet.outcome() != MudSheet::Outcome::Connect) {
                     welcome_->focus();
                     return;
                   }
                   const ConnectRequest request{sheet.connectOptions(),
                                                sheet.savedId(),
                                                sheet.name(),
                                                {},
                                                sheet.preset()};
                   if (!request.mudId.empty()) {
                     rebuildConnectTo();
                     welcome_->reload(request.mudId);
                   }
                   reconnectAsked_.reset();
                   connect(request);
                 });
  }

  // Back to the list with the MUD selected; also after Cancel, since its
  // characters may have been edited from the sheet.
  void MainFrame::openEditMud(const std::string &id) {
    if (modalShown())
      return;
    openMudSheet(this, MudSheet::Mode::Edit, ctx_.muds, ctx_.themes,
                 ctx_.secrets, id, {}, std::nullopt,
                 [this, id](const MudSheet &sheet) {
                   if (sheet.outcome() == MudSheet::Outcome::Saved)
                     rebuildConnectTo();
                   welcome_->reload(id);
                   welcome_->focus();
                 });
  }

  void MainFrame::openDirectory() {
    if (modalShown())
      return;
    browseDirectory(
        this, ctx_.directoryFetcher, ctx_.paths.directoryCacheFile(), ctx_.muds,
        ctx_.settings.get().defaultEncoding, sheetAppearance(),
        [this](const std::string &id) {
          welcome_->reload(id);
          rebuildConnectTo();
        },
        [this](const config::Mud &mud) {
          // Choosing a MUD in the directory over a live session is
          // deliberate: no confirmation.
          reconnectAsked_.reset();
          connect(requestFor(mud));
        });
  }

  void MainFrame::sendWindowSize() {
    if (!session_)
      return;
    const auto [columns, rows] = output_->gridSize();
    session_->setWindowSize(static_cast<unsigned>(columns),
                            static_cast<unsigned>(rows));
  }

  void MainFrame::reconnect() {
    if (!last_) {
      showForm();
      return;
    }
    if (!confirmDroppingLive())
      return;
    connect(*last_);
  }

  // Dropping a live session needs a second press, so a stray shortcut never
  // cuts the player off. True when there is nothing live or this is the
  // second press.
  bool MainFrame::confirmDroppingLive() {
    const ConnectRequest *live = running_.current();
    if (state_ != SessionState::Disconnected && live) {
      const auto now = std::chrono::steady_clock::now();
      if (!reconnectAsked_ || now - *reconnectAsked_ > reconnectConfirmWindow) {
        reconnectAsked_ = now;
        output_->appendSystem(
            wxString::Format(tr("Still connected to %s:%u."),
                             fromUtf8(live->options.host),
                             static_cast<unsigned>(live->options.port)) +
            " " + reconnectAgainHint());
        return false;
      }
    }
    reconnectAsked_.reset();
    return true;
  }

  void MainFrame::disconnect() {
    if (session_ && state_ != SessionState::Disconnected)
      session_->disconnect();
  }

  void MainFrame::submit(const std::string &line, bool password) {
    if (session_ && state_ == SessionState::Connected)
      session_->sendInput(line, password ? InputKind::Password : InputKind::Command);
    else
      output_->appendSystem(tr("Not connected.") + " " + reconnectHint());
  }

  void MainFrame::copy() {
    auto *text = focusedText();
    if (text && isPassword(text))
      return;
    if (text && !text->GetStringSelection().empty())
      text->Copy();
    else if (inThisWindow() && output_->hasSelection())
      output_->copySelection();
  }

  void MainFrame::cut() {
    if (auto *text = focusedText(); text && !isPassword(text))
      text->Cut();
  }

  void MainFrame::selectAll() {
    if (auto *text = focusedText(); text && !text->IsEmpty())
      text->SelectAll();
    else if (inThisWindow())
      output_->selectAll();
  }

  // Cmd+Z: in a text field with edits of its own, that field's undo, so
  // typing is never overwritten; otherwise the last deleted MUD. Deleting the
  // only one hides the list and puts the focus in Host, which has none.
  void MainFrame::undo() {
    if (focusInText() && focusedTextCanUndo())
      focusedTextUndo();
    else if (canUndoDelete())
      welcome_->undoDelete();
  }

  bool MainFrame::canUndoDelete() const {
    return inThisWindow() && welcome_->IsShown() && ctx_.muds.canUndo();
  }

  // Whether menu commands are meant for this window and not another one in
  // front (Settings, say).
  bool MainFrame::inThisWindow() const {
    return activeWindow() == this;
  }

  void MainFrame::about() {
    wxAboutDialogInfo info;
    info.SetName("Telnetica");
    info.SetVersion(TELNETICA_VERSION);
    info.SetDescription(tr("A MUD client."));
    info.SetCopyright(wxString::FromUTF8("© 2026 Ivan Alonso (neverbot)"));
    wxAboutBox(info, this);
  }

  void MainFrame::checkForUpdatesAtStartup() {
    if (!ctx_.updateChecks || !updates_->available())
      return;
    const auto state = update::loadUpdateState(ctx_.paths.updateStateFile());
    if (!update::shouldCheckAtStartup(ctx_.settings.get().checkUpdates,
                                      state.lastChecked,
                                      std::chrono::system_clock::now())) {
      log::write("update",
                 "not checking at start: off, or checked in the last day");
      return;
    }
    checkForUpdates(false);
  }

  void MainFrame::checkForUpdates(bool manual) {
    if (manual && !ctx_.updateChecks) {
      wxMessageDialog dialog(this, tr("Update checks are turned off"),
                             tr("Software Update"), wxOK | wxICON_INFORMATION);
      dialog.SetExtendedMessage(
          tr("The environment variable TELNETICA_NO_UPDATE_CHECK is set, or "
             "this is a demo."));
      dialog.ShowModal();
      return;
    }
    if (manual && !updates_->available()) {
      wxMessageDialog dialog(this, tr("Could not check for updates"),
                             tr("Software Update"), wxOK | wxICON_WARNING);
      dialog.SetExtendedMessage(
          tr("This build of Telnetica cannot make secure connections, so it "
             "cannot check for updates."));
      dialog.ShowModal();
      return;
    }
    // A check already running answers this one too.
    if (manual)
      manualCheck_ = true;
    updates_->start(
        [alive = std::weak_ptr<int>(alive_), this](update::CheckResult result) {
          wxTheApp->CallAfter([alive, this, result = std::move(result)] {
            if (!alive.expired())
              onUpdateChecked(result);
          });
        });
  }

  void MainFrame::onUpdateChecked(const update::CheckResult &result) {
    const bool manual = std::exchange(manualCheck_, false);
    const auto file   = ctx_.paths.updateStateFile();
    auto       state  = update::loadUpdateState(file);
    if (result.outcome != update::Outcome::Failed) {
      state = update::afterCheck(std::move(state), result,
                                 std::chrono::system_clock::now());
      update::saveUpdateState(file, state);
    }
    switch (result.outcome) {
    case update::Outcome::Newer:
      if (!update::shouldAnnounce(result.release->version, state.skippedVersion,
                                  manual)) {
        log::write("update", result.release->tag + " was skipped: not shown");
        return;
      }
      pendingUpdate_ = result.release;
      if (manual)
        updateTimer_.Stop();
      offerPendingUpdate();
      return;
    case update::Outcome::UpToDate:
      if (manual) {
        wxMessageDialog dialog(this, tr("You're up to date"),
                               tr("Software Update"),
                               wxOK | wxICON_INFORMATION);
        dialog.SetExtendedMessage(wxString::Format(
            // TRANSLATORS: %s is the version running, as in 0.1.1.
            tr("Telnetica %s is the newest version available."),
            TELNETICA_VERSION));
        dialog.ShowModal();
      }
      return;
    case update::Outcome::Failed:
      if (manual && result.failure != update::Failure::Cancelled) {
        wxMessageDialog dialog(this, tr("Could not check for updates"),
                               tr("Software Update"), wxOK | wxICON_WARNING);
        dialog.SetExtendedMessage(updateFailureText(result.failure));
        dialog.ShowModal();
      }
      return;
    }
  }

  void MainFrame::offerPendingUpdate() {
    if (!pendingUpdate_)
      return;
    // Never over a modal dialog: once it closes.
    if (modalShown()) {
      if (!updateTimer_.IsRunning())
        updateTimer_.Start(1000);
      return;
    }
    updateTimer_.Stop();
    const update::Release release = std::move(*pendingUpdate_);
    pendingUpdate_.reset();
    if (updateDialog_) {
      if (auto *open = dynamic_cast<UpdateDialog *>(updateDialog_.get());
          open && open->tag() == release.tag) {
        updateDialog_->Raise();
        return;
      }
      updateDialog_->Destroy();
    }
    auto *dialog =
        new UpdateDialog(this, release, TELNETICA_VERSION, theme_.dark,
                         [file    = ctx_.paths.updateStateFile(),
                          version = update::toString(release.version)] {
                           auto state           = update::loadUpdateState(file);
                           state.skippedVersion = version;
                           update::saveUpdateState(file, state);
                           log::write("update", version + " skipped");
                         });
    updateDialog_ = dialog;
    dialog->Show();
    dialog->Raise();
  }

  void MainFrame::onLines(std::vector<StyledLine> lines) {
    for (const auto &line : lines) {
      sessionLog_.append(line);
      agents_->transcript().append(line.text);
    }
    output_->appendLines(std::move(lines));
  }

  void MainFrame::onPartial(StyledLine line) {
    sessionLog_.setPartial(line);
    agents_->transcript().setPartial(line.text);
    output_->setPartial(std::move(line));
  }

  // A session to log: connecting or connected.
  bool MainFrame::canLog() const {
    return state_ != SessionState::Disconnected && running_.current();
  }

  // Opens a new log for the running session; on demand, it starts with
  // what the output holds.
  void MainFrame::startLog(bool withScrollback) {
    const ConnectRequest *r = running_.current();
    if (!r || sessionLog_.isOpen())
      return;
    const auto file =
        ctx_.paths.sessionLogsDir() /
        config::pathFromUtf8(log::sessionLogName(r->name, localNow()));
    std::string error;
    if (!sessionLog_.open(file, &error)) {
      log::write("log",
                 "could not open " + config::pathToUtf8(file) + ": " + error);
      output_->appendSystem(wxString::Format(
          tr("Could not create the log file %s."), pathText(file)));
      return;
    }
    log::write("log", "logging to " + config::pathToUtf8(file));
    if (withScrollback) {
      const Scrollback &lines = output_->scrollback();
      const auto        end   = lines.firstSeq() + lines.lineCount();
      for (auto seq = lines.firstSeq(); seq < end; ++seq)
        sessionLog_.append(lines.line(seq));
      if (lines.hasPartial())
        sessionLog_.setPartial(lines.line(end));
    }
    output_->appendSystem(
        wxString::Format(tr("Logging to %s."), pathText(file)));
    logTimer_.Start(logFlushMs);
  }

  void MainFrame::stopLog() {
    if (!sessionLog_.isOpen())
      return;
    logTimer_.Stop();
    const auto file = sessionLog_.file();
    if (!sessionLog_.close()) {
      logFailed(file);
      return;
    }
    log::write("log", "stopped logging to " + config::pathToUtf8(file));
    output_->appendSystem(tr("Logging stopped."));
  }

  void MainFrame::flushLog() {
    const auto file = sessionLog_.file();
    if (!sessionLog_.flush()) {
      logTimer_.Stop();
      logFailed(file);
    }
  }

  // A write failed: the log is closed already, and the session goes on.
  void MainFrame::logFailed(const std::filesystem::path &file) {
    log::write("log", "could not write " + config::pathToUtf8(file) +
                          "; logging stopped");
    output_->appendSystem(wxString::Format(
        tr("Could not write to the log file %s, so logging stopped."),
        pathText(file)));
  }

  void MainFrame::showLogsFolder() {
    const auto      dir = ctx_.paths.sessionLogsDir();
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec || !wxLaunchDefaultApplication(pathText(dir)))
      revealInFileManager(pathText(dir));
  }

  void MainFrame::onEcho(bool hidden) {
    inputHidden_ = hidden;
    input_->setPasswordMode(hidden);
  }

  void MainFrame::onEncodingChanged(std::string id) {
    encoding_        = std::move(id);
    const auto *info = encoding::findEncoding(encoding_);
    output_->appendSystem(wxString::Format(
        tr("The server changed the encoding to %s."),
        info ? fromUtf8(info->displayName) : fromUtf8(encoding_)));
    updateTitle();
  }

  void MainFrame::onCertificateNeedsTrust(net::CertificateInfo c) {
    if (!session_ || state_ != SessionState::Connecting)
      return;
    const wxString host = fromUtf8(c.host);
    const wxString where =
        wxString::Format("%s:%u", host, static_cast<unsigned>(c.port));
    wxString details;
    for (const auto problem : c.problems) {
      switch (problem) {
      case net::CertificateProblem::SelfSigned:
        details += tr("It is self-signed: it vouches for itself.");
        break;
      case net::CertificateProblem::UnknownIssuer:
        details +=
            tr("It was issued by an authority this computer does not know.");
        break;
      case net::CertificateProblem::NameMismatch:
        details += wxString::Format(
            tr("It was issued for another name than %s."), host);
        break;
      case net::CertificateProblem::Expired:
        details +=
            wxString::Format(tr("It expired on %s."), fromUtf8(c.validUntil));
        break;
      case net::CertificateProblem::NotYetValid:
        details += wxString::Format(tr("It is not valid until %s."),
                                    fromUtf8(c.validFrom));
        break;
      case net::CertificateProblem::Other:
        details += tr("It could not be verified.");
        break;
      }
      details += "\n";
    }
    // 32 pairs: two lines of 16, so the dialog does not break them anywhere.
    const wxString fingerprint = fromUtf8(c.fingerprint);
    details += "\n" + tr("Fingerprint (SHA-256):") + "\n" +
               fingerprint.Left(47) + "\n" + fingerprint.Mid(48) + "\n\n";
    if (!c.subject.empty())
      details +=
          wxString::Format(tr("Issued to: %s"), fromUtf8(c.subject)) + "\n";
    if (!c.issuer.empty())
      details +=
          wxString::Format(tr("Issued by: %s"), fromUtf8(c.issuer)) + "\n";
    if (!c.validFrom.empty() && !c.validUntil.empty())
      details +=
          wxString::Format(tr("Valid from %s to %s"), fromUtf8(c.validFrom),
                           fromUtf8(c.validUntil)) +
          "\n";
    details +=
        "\n" +
        tr("Connect only if you expected it, for example because the MUD "
           "publishes this fingerprint. Telnetica will remember it for this "
           "server and refuse to connect if it changes.");
    wxMessageDialog dialog(
        this,
        wxString::Format(
            tr("The certificate of %s is not signed by an authority this "
               "computer trusts. Trust it for this server?"),
            where),
        tr("Trust this certificate?"),
        wxYES_NO | wxNO_DEFAULT | wxICON_WARNING);
    dialog.SetExtendedMessage(details);
    dialog.SetYesNoLabels(tr("Connect"), tr("Cancel"));
    const bool trust = dialog.ShowModal() == wxID_YES;
    if (trust)
      output_->appendSystem(
          wxString::Format(tr("Trusted the certificate of %s."), where));
    if (session_)
      session_->trustCertificate(std::move(c), trust);
  }

  void MainFrame::onState(SessionState state, Failure failure, NetworkError error) {
    const bool wasConnected = state_ == SessionState::Connected;
    state_ = state;
    agents_->transcript().setConnected(state == SessionState::Connected);
    switch (state) {
    case SessionState::Connecting:
      running_.started();
      lastFailure_ = Failure::None;
      // The MUD's own theme, or the global one, from now on.
      setSessionPreset(running_.current() ? running_.current()->preset
                                          : std::string());
      if (ctx_.settings.get().logSessions)
        startLog(false);
      if (const auto *r = running_.current()) {
        encoding_ = r->options.encoding;
        if (isWebSocket(r->options.transport))
          output_->appendSystem(
              wxString::Format(tr("Connecting to %s over WebSocket…"),
                               fromUtf8(webSocketUrl(r->options))));
        else
          output_->appendSystem(
              wxString::Format(r->options.transport == TransportKind::Tls
                                   ? tr("Connecting to %s:%u over TLS…")
                                   : tr("Connecting to %s:%u…"),
                               fromUtf8(r->options.host),
                               static_cast<unsigned>(r->options.port)));
      }
      break;
    case SessionState::Connected:
      output_->appendSystem(tr("Connected."));
      if (const auto *r = running_.current(); r && !r->mudId.empty()) {
        if (!ctx_.muds.markConnected(r->mudId, r->character,
                                     std::chrono::system_clock::now()))
          log::write("muds", "could not record the connection to " + r->mudId);
        // Over a start screen opened while connecting, the selection stays
        // where the player put it.
        else
          welcome_->reload(welcome_->IsShown() ? std::string_view()
                                               : std::string_view(r->mudId));
      }
      break;
    case SessionState::Disconnected:
      storeHistory();
      // Also when a new connection replaces it: the player reads which one
      // closed, before the new one starts. No reconnect hint then: Cmd+R
      // would go to the new one.
      if (failure == Failure::None && running_.replaced()) {
        if (const auto *r = running_.current())
          output_->appendSystem(wxString::Format(
              tr("Disconnected from %s:%u."), fromUtf8(r->options.host),
              static_cast<unsigned>(r->options.port)));
      } else {
        output_->appendSystem(failureText(failure, error, wasConnected) + " " +
                              reconnectHint());
      }
      stopLog();
      lastFailure_ = failure;
      inputHidden_ = false;
      input_->setPasswordMode(false);
      // The MUD's theme ends with its session; a connection that follows
      // brings its own.
      if (!running_.replaced())
        setSessionPreset({});
      break;
    }
    updateTitle();
  }

  wxString MainFrame::failureText(Failure failure, NetworkError error,
                                  bool wasConnected) const {
    const ConnectRequest *r    = running_.current();
    const wxString        host = r ? fromUtf8(r->options.host) : wxString();
    const wxString        where =
        r ? wxString::Format("%s:%u", host,
                             static_cast<unsigned>(r->options.port))
          : wxString();
    switch (failure) {
    case Failure::None:
      return tr("Disconnected.");
    case Failure::HostNotFound:
      return wxString::Format(tr("Host not found: %s."), host);
    case Failure::Refused:
      return wxString::Format(tr("Connection refused by %s."), where);
    case Failure::TimedOut:
      return wxString::Format(tr("No answer from %s."), where);
    case Failure::HostUnreachable:
      return wxString::Format(tr("%s is unreachable."), where);
    case Failure::NetworkUnreachable:
      return tr("The network is not available.");
    case Failure::ClosedByServer:
      return tr("The server closed the connection.");
    case Failure::Reset:
      return wxString::Format(tr("The connection to %s was interrupted."), where);
    case Failure::Compression:
      return tr("The compressed stream from the server was corrupted.");
    case Failure::WebSocketNotFound:
      return wxString::Format(tr("%s has no WebSocket at %s. Check the path."),
                              where,
                              fromUtf8(r ? r->options.path : std::string("/")));
    case Failure::WebSocketForbidden:
      return wxString::Format(
          tr("%s refused the WebSocket connection: access is not allowed."),
          where);
    case Failure::NotWebSocket:
      return wxString::Format(tr("%s did not answer as a WebSocket server. "
                                 "Check the port and the connection type."),
                              where);
    case Failure::TlsHandshake:
      if (!tlsAvailable())
        return tr("This build of Telnetica cannot make TLS connections.");
      return wxString::Format(tr("Could not set up a secure connection with "
                                 "%s. Check that the port takes TLS."),
                              where);
    case Failure::CertificateChanged:
      return wxString::Format(tr("The certificate of %s has a different key "
                                 "from the one you trusted. Someone "
                                 "may be intercepting the connection, so "
                                 "Telnetica did not connect. If the "
                                 "server changed its certificate, remove the "
                                 "old one in Settings, Connections, "
                                 "and connect again."),
                              where);
    case Failure::CertificateRejected:
      return wxString::Format(
          tr("Did not connect: the certificate of %s was not trusted."), where);
    case Failure::Other: {
      // The system's own text for the error is English: it goes to the
      // debug log, and the user gets its number when the system gave one.
      const wxString reason = error.system
                                  ? wxString::Format(tr("network error %d"), error.code)
                                  : tr("a network error");
      if (wasConnected)
        return wxString::Format(tr("Connection lost: %s."), reason);
      return wxString::Format(tr("Could not connect to %s: %s."), where, reason);
    }
    }
    return {};
  }

  void MainFrame::updateTitle() {
    const ConnectRequest *r = running_.current();
    // TRANSLATORS: after the title while an AI agent uses Telnetica
    // ("Maldorne, connected, AI agent").
    const wxString agent = agentShown_ ? ", " + tr("AI agent") : wxString();
    if (!r) {
      SetTitle("Telnetica" + agent);
      band_->setStatus(std::nullopt);
      return;
    }
    wxString status;
    switch (state_) {
    case SessionState::Connecting:
      // TRANSLATORS: connection status after the MUD's name, in the window
      // title and for the screen reader ("Maldorne, connecting"). Lower
      // case; an adjective or participle that fits any MUD name.
      status = tr("connecting");
      break;
    case SessionState::Connected:
      // TRANSLATORS: connection status after the MUD's name ("Maldorne,
      // connected"). Lower case.
      status = tr("connected");
      break;
    case SessionState::Disconnected:
      // TRANSLATORS: connection status after the MUD's name ("Maldorne,
      // disconnected"). Lower case.
      status = tr("disconnected");
      break;
    }
    const wxString name = fromUtf8(r->name);
    const auto    *info = encoding::findEncoding(
        encoding_.empty() ? r->options.encoding : encoding_);
#ifdef __WXOSX__
    SetTitle(name + ", " + status +
             agent);  // hidden; read by VoiceOver and the Window menu
#else
    SetTitle(name + wxString::FromUTF8(" · ") + status +
             (agentShown_ ? wxString::FromUTF8(" · ") + tr("AI agent")
                          : wxString()));
#endif
    band_->setStatus(TitleStatus{state_, name,
                                 info ? fromUtf8(info->id).Upper() : wxString(),
                                 transportTag(r->options.transport)});
  }

  void MainFrame::rebuildConnectTo() {
    while (connectTo_->GetMenuItemCount() > 0)
      connectTo_->Destroy(connectTo_->FindItemByPosition(0));
    const auto &muds = ctx_.muds.muds();
    if (muds.empty()) {
      connectTo_->Append(wxID_ANY, tr("No saved MUDs"))->Enable(false);
      return;
    }
    const auto count = std::min<std::size_t>(muds.size(), IdConnectToLast - IdConnectToFirst + 1);
    for (std::size_t i = 0; i < count; ++i)
      connectTo_->Append(IdConnectToFirst + static_cast<int>(i), menuLabel(fromUtf8(muds[i].name)));
  }

  void MainFrame::connectToSaved(const std::string &mudId) {
    const auto *mud = ctx_.muds.find(mudId);
    if (!mud)
      return;
    const ConnectRequest  request = requestFor(*mud);
    const bool live = state_ != SessionState::Disconnected;
    const ConnectRequest *running = running_.current();
    if (live && running && running->mudId == mud->id) {
      // The MUD that is live: that is a reconnect, and it asks twice like one.
      if (!confirmDroppingLive())
        return;
    } else {
      // Choosing another MUD over a live session is deliberate, from a menu
      // with no shortcut: no confirmation.
      reconnectAsked_.reset();
    }
    connect(request);
  }

  ConnectRequest MainFrame::requestFor(const config::Mud &mud) const {
    ConnectRequest request;
    request.options.host        = mud.host;
    request.options.port        = mud.port;
    request.options.encoding    = mud.encoding;
    request.options.transport   = mud.transport;
    request.options.path        = mud.path;
    request.options.subprotocol = mud.subprotocol;
    request.mudId               = mud.id;
    request.name                = mud.name;
    request.character           = defaultCharacter(mud);
    request.preset              = mud.preset;
    return request;
  }

  // The band matches the system title bar; the usable area below it keeps
  // its minimum size.
  void MainFrame::fitTitleBand() {
    if (!band_->fitTitleBar())
      return;
    SetMinClientSize(kMinClientSize + wxSize(0, band_->height()));
    Layout();
  }

  void MainFrame::showStatusMenu(wxPoint where) {
    wxMenu menu;
    if (state_ != SessionState::Disconnected)
      menu.Append(IdDisconnect, tr("Disconnect"));
    if (last_)
      menu.Append(IdReconnect, tr("Reconnect"));
    auto *saved = new wxMenu;
    const auto &muds = ctx_.muds.muds();
    for (std::size_t i = 0; i < muds.size() && IdConnectToFirst + static_cast<int>(i) <= IdConnectToLast; ++i)
      saved->Append(IdConnectToFirst + static_cast<int>(i), menuLabel(fromUtf8(muds[i].name)));
    if (muds.empty())
      saved->Append(wxID_ANY, tr("No saved MUDs"))->Enable(false);
    menu.AppendSubMenu(saved, tr("Connect To"));
    menu.Append(IdNewConnection, tr("New Connection…"));
    band_->PopupMenu(&menu, where);  // its events reach this frame's handlers
  }

  // Saves the current history and loads the one in `file`.
  void MainFrame::switchHistory(const std::filesystem::path &file) {
    if (file == historyFile_)
      return;
    storeHistory();
    historyFile_ = file;
    input_->history().replace(loadHistory(ctx_.paths.historyDir() / file,
                                          input_->history().capacity()));
  }

  // Like "Could not save settings.", the notice goes to the output, which
  // keeps it until it is shown.
  void MainFrame::storeHistory() {
    if (historyFile_.empty())
      return;
    if (!saveHistory(ctx_.paths.historyDir() / historyFile_, input_->history()))
      output_->appendSystem(tr("Could not save the command history."));
  }

  void MainFrame::openSettings() {
    if (!settingsWindow_)
      settingsWindow_ = std::make_unique<SettingsWindow>(
          ctx_.settings, ctx_.themes, ctx_.knownHosts, *agents_,
          [this] { showLogsFolder(); });
    settingsWindow_->show(this);
  }

  std::vector<PaletteCommand> MainFrame::paletteCommands() {
    std::vector<PaletteCommand> commands;
    for (const auto &mud : ctx_.muds.muds())
      commands.push_back({wxString::Format(tr("Connect to %s"), fromUtf8(mud.name)), {}, {},
                          [this, id = mud.id] { connectToSaved(id); }});
    commands.push_back({tr("New Connection"), shortcutLabel('N', false),
                        spokenShortcut('N', false),
                        [this] { newConnection(); }});
    commands.push_back(
        {tr("Browse Directory"), {}, {}, [this] { openDirectory(); }});
    if (const auto *mud = ctx_.muds.find(charactersMudId()))
      // TRANSLATORS: %s is the name of a saved MUD.
      commands.push_back(
          {wxString::Format(tr("Characters on %s"), fromUtf8(mud->name)),
           {},
           {},
           [this] { openCharacters(); }});
    if (state_ != SessionState::Disconnected)
      commands.push_back({tr("Disconnect"), shortcutLabel('D', true), spokenShortcut('D', true), [this] { disconnect(); }});
    if (last_)
      commands.push_back({tr("Reconnect"), shortcutLabel('R', false), spokenShortcut('R', false), [this] { reconnect(); }});
    if (sessionLog_.isOpen())
      commands.push_back({tr("Stop Log"), {}, {}, [this] { stopLog(); }});
    else if (canLog())
      commands.push_back({tr("Start Log"), {}, {}, [this] { startLog(true); }});
    commands.push_back(
        {tr("Show Logs Folder"), {}, {}, [this] { showLogsFolder(); }});
    // The theme on screen is left out: the connected MUD's own while it
    // shows, else the chosen one (the default while none is chosen).
    for (const auto &p : presetEntries(ctx_.themes))
      if (p.id != appliedPreset_)
        commands.push_back({wxString::Format(tr("Theme: %s"), p.label),
                            {},
                            {},
                            [this, id = p.id] { choosePreset(id); }});
    commands.push_back({increasedContrastNow(ctx_.settings.get()) ? tr("Normal contrast")
                                                                  : tr("Increase contrast"),
                        {}, {}, [this] { toggleContrast(); }});
    commands.push_back({tr("Settings"), shortcutLabel(',', false), spokenShortcut(',', false), [this] { openSettings(); }});
    commands.push_back(
        {tr("Check for Updates"), {}, {}, [this] { checkForUpdates(true); }});
    return commands;
  }

  void MainFrame::openPalette() {
    if (palette_) {
      palette_->Raise();
      return;
    }
    // Weak: the focused control may be destroyed while the panel is open.
    const wxWeakRef<wxWindow> focused(wxWindow::FindFocus());
    palette_           = new CommandPalette(this, paletteCommands());
    palette_->onClosed = [this, focused](bool restoreFocus) {
      palette_ = nullptr;
      // Closed by a click elsewhere: the focus stays where the user put it.
      if (!restoreFocus)
        return;
      // Back to where the user was: the input line, or the form.
      wxWindow *previous = focused.get();
      if (output_->IsShown())
        input_->focus();
      else if (previous && wxGetTopLevelParent(previous) == this &&
               previous->IsShownOnScreen())
        previous->SetFocus();
      else
        welcome_->focus();
    };
    palette_->applyTheme(paletteTheme());
    palette_->popup();
  }

  void MainFrame::onClose(wxCloseEvent &event) {
    if (palette_) {
      // Closing on its own, with nothing left to give the focus back to.
      palette_->onClosed = nullptr;
      palette_->Close();
      palette_ = nullptr;
    }
    ctx_.settings.unsubscribe(settingsToken_);
    ctx_.themes.unsubscribe(themesToken_);
    unwatchDisplayOptions(displayToken_);
    displayToken_ = 0;
    if (settingsWindow_)
      settingsWindow_->dismiss();
    settingsWindow_.reset();
    storeHistory();
    logTimer_.Stop();
    sessionLog_.close();  // a write error there is past telling
    agentTimer_.Stop();
    agents_->shutdown();  // before the session goes: no agent drives it now
    if (session_) {
      session_->disconnect();
      session_.reset();
    }
    alive_.reset();  // late session events are dropped from here on
    event.Skip();
  }

}  // namespace telnetica::app
