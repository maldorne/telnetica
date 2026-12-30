#pragma once

#include <functional>
#include <optional>

#include <wx/window.h>

#include "app/theme.hpp"
#include "core/session/session.hpp"

class wxTopLevelWindow;

namespace telnetica::app {

  struct TitleStatus {
    SessionState state = SessionState::Disconnected;
    wxString     name;      // the MUD's name, or its host
    wxString     encoding;  // e.g. "UTF-8"
    // How the connection goes when not plain telnet ("TLS", "wss", "ws"),
    // after the encoding.
    wxString transport;
  };

  // The strip under the macOS traffic lights, painted with the preset so the
  // window reads as one piece. Shows the connection status centred, and a
  // small "Agent" mark at the right end while an AI agent uses Telnetica; a
  // click on the status asks for the status menu, a press elsewhere drags
  // the window. Hidden where the system draws its own title bar.
  class TitleBand : public wxWindow {
  public:
    TitleBand(wxTopLevelWindow *frame, const Theme &theme);

    void setTheme(const Theme &theme);
    // Nothing is drawn before the first connection.
    void setStatus(std::optional<TitleStatus> status);
    // Shows or hides the "Agent" mark.
    void setAgent(bool present);
    // Matches the system title bar's height (0 in full screen). True when
    // the height changed and the parent needs a new layout.
    bool fitTitleBar();
    int  height() const {
      return height_;
    }

    std::function<void(wxPoint where)> onStatusClicked;

    bool AcceptsFocus() const override {
      return false;
    }
    bool AcceptsFocusFromKeyboard() const override {
      return false;
    }

  private:
    void onPaint(wxPaintEvent &event);
    void onLeftDown(wxMouseEvent &event);
    void onDoubleClick(wxMouseEvent &event);
    void onMotion(wxMouseEvent &event);
    void updateAccessibleText();

    wxTopLevelWindow          *frame_;
    Theme                      theme_;
    std::optional<TitleStatus> status_;
    wxRect                     hit_;  // where the status was drawn
    bool                       agent_ = false;
    wxRect                     agentRect_;  // where the agent mark was drawn
    bool                       tipShown_ = false;
    int                        height_ = -1;
  };

  // ● connected, ◌ connecting, ○ disconnected: the state is never shown by
  // colour alone.
  wxString statusSymbol(SessionState state);

}  // namespace telnetica::app
