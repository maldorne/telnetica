#include "app/characters_dialog.hpp"

#include <algorithm>
#include <utility>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/listbox.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/weakref.h>
#include <wx/windowptr.h>

#include "app/platform.hpp"
#include "app/sheets.hpp"
#include "app/text.hpp"
#include "core/text/fold.hpp"

namespace telnetica::app {

  namespace {

    // Where the passwords go, in the words of each system.
    wxString storeNote(bool available) {
      if (!available)
        return tr("No keyring found: characters log in with their name only");
#if defined(__WXOSX__)
      return tr("Passwords are kept in your login keychain");
#elif defined(__WXMSW__)
      return tr("Passwords are kept in Windows Credential Manager");
#else
      return tr("Passwords are kept in your keyring");
#endif
    }

  }  // namespace

  CharactersDialog::CharactersDialog(wxWindow *parent, config::MudLibrary &muds,
                                     secrets::SecretStore &store,
                                     std::string mudId, std::string_view select,
                                     std::optional<bool> dark)
      : wxDialog(parent, wxID_ANY, tr("Characters")), muds_(muds),
        store_(store), mudId_(std::move(mudId)) {
    const config::Mud *mud       = muds_.find(mudId_);
    const bool         available = store_.available();
    if (mud)
      for (const auto &c : mud->characters)
        rows_.push_back({.original  = c.name,
                         .name      = c.name,
                         .autoLogin = c.autoLogin,
                         .stored = available &&
                                   store_.has(mudId_, c.name).value_or(false)});

    auto *heading = new wxStaticText(
        this, wxID_ANY,
        // TRANSLATORS: %s is the name of a saved MUD.
        wxString::Format(tr("Characters on %s"),
                         mud ? fromUtf8(mud->name) : wxString()));
    heading->SetFont(heading->GetFont().Bold());

    list_ = new wxListBox(this, wxID_ANY, wxDefaultPosition,
                          wxSize(FromDIP(170), FromDIP(150)), 0, nullptr,
                          wxLB_SINGLE);
    setAccessibleLabel(list_, tr("Characters"));
    for (const auto &row : rows_)
      list_->Append(display(row));
    add_    = new wxButton(this, wxID_ANY, tr("Add"));
    remove_ = new wxButton(this, wxID_ANY, tr("Remove"));
    setAccessibleLabel(add_, tr("Add Character"));
    setAccessibleLabel(remove_, tr("Remove Character"));

    nameLabel_ = new wxStaticText(this, wxID_ANY, tr("Name"));
    name_      = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition,
                                wxSize(FromDIP(200), -1));
    setAccessibleLabel(name_, tr("Name"));
    passwordLabel_ = new wxStaticText(this, wxID_ANY, tr("Password"));
    password_      = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition,
                                    wxSize(FromDIP(200), -1), wxTE_PASSWORD);
    setAccessibleLabel(password_, tr("Password"));
    // TRANSLATORS: a button that deletes the saved password of a character.
    forget_ = new wxButton(this, wxID_ANY, tr("Forget"));
    setAccessibleLabel(forget_, tr("Forget Password"));
    auto *noteText = new wxStaticText(this, wxID_ANY, storeNote(available));
    noteText->SetForegroundColour(secondaryText());
    noteText->SetFont(noteText->GetFont().Smaller());
    autoLogin_ = new wxCheckBox(this, wxID_ANY, tr("Log in automatically"));
    error_     = new wxStaticText(this, wxID_ANY, "");
    error_->Hide();

    auto *listButtons = new wxBoxSizer(wxHORIZONTAL);
    listButtons->Add(add_, wxSizerFlags().Border(wxRIGHT, 8));
    listButtons->Add(remove_);
    auto *left = new wxBoxSizer(wxVERTICAL);
    left->Add(list_, wxSizerFlags(1).Expand());
    left->Add(listButtons, wxSizerFlags().Border(wxTOP, 8));

    auto *grid = new wxFlexGridSizer(2, wxSize(12, 8));
    grid->AddGrowableCol(1);
    grid->Add(nameLabel_, wxSizerFlags().CenterVertical().Right());
    grid->Add(name_, wxSizerFlags().Expand());
    grid->Add(passwordLabel_, wxSizerFlags().CenterVertical().Right());
    auto *passwordRow = new wxBoxSizer(wxHORIZONTAL);
    passwordRow->Add(password_, wxSizerFlags(1).CenterVertical());
    passwordRow->Add(forget_,
                     wxSizerFlags().CenterVertical().Border(wxLEFT, 8));
    grid->Add(passwordRow, wxSizerFlags().Expand());
    grid->AddSpacer(0);
    grid->Add(noteText);
    grid->AddSpacer(0);
    grid->Add(autoLogin_, wxSizerFlags().Border(wxTOP, 6));

    auto *body = new wxBoxSizer(wxHORIZONTAL);
    body->Add(left, wxSizerFlags().Expand());
    body->Add(grid, wxSizerFlags(1).Border(wxLEFT, 20));

    auto *buttons    = new wxStdDialogButtonSizer;
    auto *saveButton = new wxButton(this, wxID_OK, tr("Save"));
    saveButton->SetDefault();
    buttons->SetAffirmativeButton(saveButton);
    buttons->SetCancelButton(new wxButton(this, wxID_CANCEL, tr("Cancel")));
    buttons->Realize();

    auto *outer = new wxBoxSizer(wxVERTICAL);
    outer->Add(heading, wxSizerFlags().Border(wxLEFT | wxRIGHT | wxTOP, 20));
    outer->Add(body, wxSizerFlags(1).Expand().Border(wxALL, 20));
    outer->Add(error_, wxSizerFlags().Border(wxLEFT | wxRIGHT | wxBOTTOM, 20));
    outer->Add(buttons,
               wxSizerFlags().Expand().Border(wxLEFT | wxRIGHT | wxBOTTOM, 20));
    SetSizerAndFit(outer);
    applyAppearance(this, dark);

    list_->Bind(wxEVT_LISTBOX, [this](wxCommandEvent &) { show(current()); });
    list_->Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent &event) {
      if (event.GetModifiers() == wxMOD_NONE &&
          (event.GetKeyCode() == WXK_DELETE || event.GetKeyCode() == WXK_BACK))
        remove();
      else
        event.Skip();
    });
    add_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { add(); });
    remove_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { remove(); });
    forget_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { forget(); });
    name_->Bind(wxEVT_TEXT, [this](wxCommandEvent &) {
      const int at = current();
      if (at == wxNOT_FOUND)
        return;
      auto &row = rows_[static_cast<std::size_t>(at)];
      row.name  = name_->GetValue().utf8_string();
      list_->SetString(static_cast<unsigned>(at), display(row));
    });
    password_->Bind(wxEVT_TEXT, [this](wxCommandEvent &) {
      const int at = current();
      if (at == wxNOT_FOUND)
        return;
      rows_[static_cast<std::size_t>(at)].typed =
          password_->GetValue().utf8_string();
      updateControls();
    });
    autoLogin_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent &) {
      const int at = current();
      if (at != wxNOT_FOUND)
        rows_[static_cast<std::size_t>(at)].autoLogin = autoLogin_->GetValue();
    });
    saveButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { save(); });

    int first = rows_.empty() ? wxNOT_FOUND : 0;
    if (mud)
      if (const auto *c = config::findCharacter(*mud, select))
        first = static_cast<int>(c - mud->characters.data());
    show(first);
    if (rows_.empty())
      add_->SetFocus();
    else
      list_->SetFocus();
  }

  int CharactersDialog::current() const {
    const int at = list_->GetSelection();
    return at >= 0 && at < static_cast<int>(rows_.size()) ? at : wxNOT_FOUND;
  }

  wxString CharactersDialog::display(const Row &row) const {
    const std::string_view name = trimAscii(row.name);
    // TRANSLATORS: a character in the list whose name is still empty.
    return name.empty() ? tr("New Character") : fromUtf8(name);
  }

  void CharactersDialog::show(int at) {
    if (at == wxNOT_FOUND)
      list_->SetSelection(wxNOT_FOUND);
    else
      list_->SetSelection(at);
    if (at == wxNOT_FOUND) {
      name_->ChangeValue("");
      password_->ChangeValue("");
      autoLogin_->SetValue(false);
    } else {
      const auto &row = rows_[static_cast<std::size_t>(at)];
      name_->ChangeValue(fromUtf8(row.name));
      password_->ChangeValue(fromUtf8(row.typed));
      autoLogin_->SetValue(row.autoLogin);
    }
    updateControls();
  }

  void CharactersDialog::updateControls() {
    const int  at        = current();
    const bool any       = at != wxNOT_FOUND;
    const bool available = store_.available();
    remove_->Enable(any);
    for (wxWindow *w :
         std::initializer_list<wxWindow *>{nameLabel_, name_, autoLogin_})
      w->Enable(any);
    passwordLabel_->Enable(any && available);
    password_->Enable(any && available);
    if (!any) {
      forget_->Enable(false);
      password_->SetHint(wxString());
      return;
    }
    const auto &row   = rows_[static_cast<std::size_t>(at)];
    const bool  saved = row.stored && !row.forgotten;
    forget_->Enable(available && (saved || !row.typed.empty()));
    // The saved password is never shown: the field says there is one.
    password_->SetHint(saved ? tr("Password saved") : wxString());
  }

  void CharactersDialog::add() {
    rows_.push_back({});
    list_->Append(display(rows_.back()));
    show(static_cast<int>(rows_.size()) - 1);
    name_->SetFocus();
  }

  void CharactersDialog::remove() {
    const int at = current();
    if (at == wxNOT_FOUND)
      return;
    rows_.erase(rows_.begin() + at);
    list_->Delete(static_cast<unsigned>(at));
    show(rows_.empty() ? wxNOT_FOUND
                       : std::min(at, static_cast<int>(rows_.size()) - 1));
    if (rows_.empty())
      add_->SetFocus();
    else
      list_->SetFocus();
  }

  void CharactersDialog::forget() {
    const int at = current();
    if (at == wxNOT_FOUND)
      return;
    auto &row     = rows_[static_cast<std::size_t>(at)];
    row.forgotten = true;
    row.typed.clear();
    password_->ChangeValue("");
    updateControls();
    password_->SetFocus();
    announce(this, tr("Password forgotten"));
  }

  void CharactersDialog::fail(const wxString &message, int at) {
    error_->SetLabel(message);
    error_->Show();
    Layout();
    Fit();
    if (at != wxNOT_FOUND) {
      show(at);
      name_->SetFocus();
      name_->SelectAll();
    }
    announce(this, message);
  }

  void CharactersDialog::save() {
    using Password = secrets::CharacterEdit::Password;
    // The rows checked here, as saving would, so the one at fault is shown.
    std::vector<std::string> seen;
    for (std::size_t i = 0; i < rows_.size(); ++i) {
      const std::string_view name = trimAscii(rows_[i].name);
      const int              at   = static_cast<int>(i);
      if (name.empty()) {
        fail(tr("Enter a name for every character."), at);
        return;
      }
      if (std::ranges::any_of(name, [](char c) {
            return static_cast<unsigned char>(c) < 0x20 || c == 0x7F;
          })) {
        fail(tr("Enter a name without line breaks or tabs."), at);
        return;
      }
      std::string key = foldForSearch(name);
      if (std::ranges::find(seen, key) != seen.end()) {
        fail(wxString::Format(tr("There is already a character called %s."),
                              fromUtf8(name)),
             at);
        return;
      }
      seen.push_back(std::move(key));
    }
    std::vector<secrets::CharacterEdit> edits;
    for (const auto &row : rows_) {
      secrets::CharacterEdit edit{
          .original  = row.original,
          .character = {.name = row.name, .autoLogin = row.autoLogin}};
      if (!row.typed.empty()) {
        edit.password    = Password::Set;
        edit.newPassword = row.typed;
      } else if (row.forgotten) {
        edit.password = Password::Forget;
      }
      edits.push_back(std::move(edit));
    }
    const auto result =
        secrets::applyCharacterEdits(muds_, store_, mudId_, edits);
    if (result.mudError) {
      fail(tr("Could not save the characters."), wxNOT_FOUND);
      return;
    }
    if (const int at = current(); at != wxNOT_FOUND)
      chosen_ =
          std::string(trimAscii(rows_[static_cast<std::size_t>(at)].name));
    if (!result.passwordFailures.empty()) {
      wxString names;
      for (const auto &name : result.passwordFailures)
        names += (names.empty() ? "" : ", ") + fromUtf8(name);
      wxMessageDialog message(
          this,
          wxString::Format(
              tr("The characters were saved, but the password of %s could "
                 "not be stored."),
              names),
          tr("Characters"), wxOK | wxICON_WARNING);
      message.ShowModal();
    }
    EndModal(wxID_OK);
  }

  void editCharacters(wxWindow *parent, config::MudLibrary &muds,
                      secrets::SecretStore &store, const std::string &mudId,
                      std::string_view select, std::optional<bool> dark,
                      std::function<void(const std::string &chosen)> saved) {
    if (!muds.find(mudId))
      return;
    const wxWindowPtr<CharactersDialog> dialog(
        new CharactersDialog(parent, muds, store, mudId, select, dark));
    dialog->ShowWindowModalThenDo([dialog, saved = std::move(saved)](int code) {
      if (code == wxID_OK && saved && !beingDestroyed(dialog.get()))
        saved(dialog->chosen());
    });
  }

}  // namespace telnetica::app
