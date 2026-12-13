#pragma once

#include <functional>

#include <wx/panel.h>

#include "core/session/session.hpp"

class wxButton;
class wxChoice;
class wxStaticText;
class wxTextCtrl;

namespace telnetica::app {

  // Shown in place of the output while disconnected: host, port, encoding.
  // An empty port field means 4000, the hinted port. Native controls in the system's own colours. Saved MUDs join it in 1B.
  class ConnectPanel : public wxPanel {
  public:
    explicit ConnectPanel(wxWindow *parent);

    void focus();

    std::function<void(const ConnectOptions &)> onConnect;

  private:
    void submit();
    void showError(const wxString &message);

    wxTextCtrl   *host_;
    wxTextCtrl   *port_;
    wxChoice     *encoding_;
    wxStaticText *error_;
  };

}  // namespace telnetica::app
