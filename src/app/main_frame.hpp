#pragma once

#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <wx/frame.h>

#include "app/session_bridge.hpp"
#include "app/theme.hpp"
#include "core/session/engine.hpp"

namespace telnetica::app {

  class ConnectPanel;
  class InputLine;
  class OutputView;

  // The one window: the connection form or the output, and the input line.
  // No toolbar, no status bar; state shows in the title and as system lines.
  class MainFrame : public wxFrame {
  public:
    explicit MainFrame(Engine &engine);

    // Session events, on the UI thread (see SessionBridge).
    void onLines(std::vector<StyledLine> lines);
    void onPartial(StyledLine line);
    void onState(SessionState state, Failure failure, const std::string &detail);
    void onEcho(bool hidden);

  private:
    void     buildMenus();
    void     showForm();
    void     showOutput();
    void     connect(const ConnectOptions &options);
    void     reconnect();
    void     disconnect();
    void     submit(const std::string &line);
    void     copy();
    void     cut();
    void     selectAll();
    void     about();
    void     updateTitle();
    wxString failureText(Failure failure, const std::string &detail) const;
    void     onClose(wxCloseEvent &event);

    Engine                                    &engine_;
    Theme                                      theme_;
    std::shared_ptr<int>                       alive_ = std::make_shared<int>(0);
    std::shared_ptr<SessionBridge<MainFrame>>  bridge_;
    std::shared_ptr<Session>                   session_;
    std::optional<ConnectOptions>              last_;
    SessionState   state_     = SessionState::Disconnected;
    bool           reconnecting_ = false;
    std::optional<std::chrono::steady_clock::time_point> reconnectAsked_;
    ConnectPanel  *form_      = nullptr;
    OutputView    *output_    = nullptr;
    wxWindow      *separator_ = nullptr;
    InputLine     *input_     = nullptr;
  };

}  // namespace telnetica::app
