#include "app/input_line.hpp"

#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include "app/platform.hpp"
#include "app/text.hpp"

namespace telnetica::app {

  InputLine::InputLine(wxWindow *parent, const Theme &theme,
                       const wxFont &font)
      : wxPanel(parent) {
    const long style = wxTE_PROCESS_ENTER | wxBORDER_NONE;
    text_   = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition,
                             wxDefaultSize, style);
    secret_ = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition,
                             wxDefaultSize, style | wxTE_PASSWORD);
    lock_   = new wxStaticText(this, wxID_ANY, tr("Password"));
    setAppearance(theme, font);
    text_->SetName(tr("Command"));
    secret_->SetName(tr("Password"));
    setAccessibleLabel(text_, tr("Command"));
    setAccessibleLabel(secret_, tr("Password"));

    for (wxTextCtrl *ctrl : {text_, secret_}) {
      ctrl->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent &) { submit(); });
      ctrl->Bind(wxEVT_KEY_DOWN, &InputLine::onKey, this);
      // The field is bare text on the theme, with no bezel and no blue
      // ring: the whole strip under the separator reads as the input, and
      // the separator takes the accent while it has focus.
      ctrl->Bind(wxEVT_SET_FOCUS, [this, ctrl](wxFocusEvent &event) {
        if (onFocusChanged)
          onFocusChanged(true);
        // AppKit attaches the field editor after the focus event.
        CallAfter([this, ctrl] { styleField(ctrl, ctrl->HasFocus()); });
        event.Skip();
      });
      ctrl->Bind(wxEVT_KILL_FOCUS, [this, ctrl](wxFocusEvent &event) {
        if (onFocusChanged)
          onFocusChanged(false);
        styleField(ctrl, false);
        event.Skip();
      });
    }
    // A click anywhere in the strip puts the caret in the field.
    Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent &) { focus(); });
    lock_->Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent &) { focus(); });
    secret_->Hide();
    lock_->Hide();

    auto *row = new wxBoxSizer(wxHORIZONTAL);
    row->AddSpacer(6);
    row->Add(lock_, wxSizerFlags().CenterVertical().Border(wxRIGHT, 8));
    row->Add(text_, wxSizerFlags(1).CenterVertical());
    row->Add(secret_, wxSizerFlags(1).CenterVertical());
    row->AddSpacer(6);
    auto *outer = new wxBoxSizer(wxVERTICAL);
    outer->Add(row, wxSizerFlags().Expand().Border(wxALL, 8));
    SetSizer(outer);
  }

  void InputLine::setAppearance(const Theme &theme, const wxFont &font) {
    SetBackgroundColour(theme.background);
    lock_->SetForegroundColour(theme.muted);
    lock_->SetBackgroundColour(theme.background);
    background_ = theme.background;
    foreground_ = theme.foreground;
    caret_      = theme.cursor;
    for (wxTextCtrl *ctrl : {text_, secret_}) {
      ctrl->SetFont(font);
      ctrl->SetBackgroundColour(theme.background);
      ctrl->SetForegroundColour(theme.foreground);
      styleField(ctrl, ctrl->HasFocus());
    }
    Layout();
    Refresh();
  }

  void InputLine::styleField(wxTextCtrl *ctrl, bool editing) {
    styleBareTextField(ctrl, background_, foreground_, caret_, editing);
  }

  wxTextCtrl *InputLine::activeControl() const {
    return password_ ? secret_ : text_;
  }

  void InputLine::focus() {
    if (IsShownOnScreen())
      activeControl()->SetFocus();
  }

  void InputLine::setPasswordMode(bool on) {
    if (on == password_)
      return;
    password_ = on;
    secret_->Clear();
    // What was typed before the MUD asked for a password stays in the
    // hidden normal field and comes back when the prompt is over.
    if (on)
      history_.add("");  // empty entry only rewinds the cursor
    text_->Show(!on);
    secret_->Show(on);
    lock_->Show(on);
    Layout();
    focus();
  }

  void InputLine::submit() {
    wxTextCtrl       *ctrl  = activeControl();
    const std::string value = ctrl->GetValue().utf8_string();
    if (!password_)
      history_.add(value);
    ctrl->Clear();
    if (onSubmit)
      onSubmit(value, password_);
  }

  void InputLine::show(const std::string &text) {
    text_->ChangeValue(fromUtf8(text));
    text_->SetInsertionPointEnd();
  }

  void InputLine::onKey(wxKeyEvent &event) {
    if (event.GetModifiers() != wxMOD_NONE) {
      event.Skip();
      return;
    }
    switch (event.GetKeyCode()) {
    case WXK_UP:
      if (!password_) {
        if (const auto entry = history_.previous(text_->GetValue().utf8_string()))
          show(*entry);
      }
      return;
    case WXK_DOWN:
      if (!password_) {
        if (const auto entry = history_.next())
          show(*entry);
      }
      return;
    case WXK_PAGEUP:
      if (onPage)
        onPage(-1);
      return;
    case WXK_PAGEDOWN:
      if (onPage)
        onPage(1);
      return;
    default:
      event.Skip();
    }
  }

}  // namespace telnetica::app
