#pragma once

#include <functional>
#include <string>

#include <wx/panel.h>

#include "app/theme.hpp"
#include "core/session/history.hpp"

class wxStaticText;
class wxTextCtrl;

namespace telnetica::app {

  // The command line under the output: Enter sends, Up and Down walk the
  // history, Page Up and Page Down scroll the output. In password mode the
  // text is masked and kept out of history.
  class InputLine : public wxPanel {
  public:
    InputLine(wxWindow *parent, const Theme &theme, const wxFont &font);

    void        setPasswordMode(bool on);
    void        focus();
    wxTextCtrl *activeControl() const;
    void        setAppearance(const Theme &theme, const wxFont &font);
    History    &history() {
      return history_;
    }

    // UTF-8; `password` when typed in the hidden field.
    std::function<void(const std::string &, bool password)> onSubmit;
    std::function<void(int pages)>           onPage;
    std::function<void(bool focused)>        onFocusChanged;

  private:
    void submit();
    void onKey(wxKeyEvent &event);
    void show(const std::string &text);
    void styleField(wxTextCtrl *ctrl, bool editing);

    wxStaticText *lock_;
    wxTextCtrl   *text_;
    wxTextCtrl   *secret_;
    History       history_;
    bool          password_ = false;
    wxColour      background_, foreground_, caret_;
  };

}  // namespace telnetica::app
