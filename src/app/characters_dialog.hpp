#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <wx/dialog.h>

#include "core/config/mud.hpp"
#include "core/secrets/secret_store.hpp"

class wxButton;
class wxCheckBox;
class wxListBox;
class wxStaticText;
class wxTextCtrl;

namespace telnetica::app {

  // The characters of one saved MUD, as a sheet on its window: the list on
  // the left with Add and Remove under it; the selected character's name,
  // password (a secure field; the saved one is never shown, only replaced
  // or forgotten) and auto-login on the right. Nothing is saved until Save;
  // Cancel and Escape leave everything as it was.
  class CharactersDialog : public wxDialog {
  public:
    // `select`: the character selected at first (by name), if any. `dark`:
    // the appearance; empty for the system's (see applyAppearance).
    CharactersDialog(wxWindow *parent, config::MudLibrary &muds,
                     secrets::SecretStore &store, std::string mudId,
                     std::string_view select, std::optional<bool> dark);

    // After Save: the character selected when the sheet closed (empty when
    // there are none).
    const std::string &chosen() const {
      return chosen_;
    }

  private:
    struct Row {
      std::string original;  // as saved; empty for a new character
      std::string name;
      bool        autoLogin = true;
      bool        stored    = false;  // a password is kept for it
      bool        forgotten = false;  // Forget was pressed
      std::string typed;              // a new password
    };

    int      current() const;
    void     show(int row);
    void     add();
    void     remove();
    void     forget();
    void     save();
    void     updateControls();
    void     fail(const wxString &message, int row);
    wxString display(const Row &row) const;

    config::MudLibrary   &muds_;
    secrets::SecretStore &store_;
    std::string           mudId_;
    std::vector<Row>      rows_;
    std::string           chosen_;
    wxListBox            *list_;
    wxButton             *add_;
    wxButton             *remove_;
    wxStaticText         *nameLabel_;
    wxTextCtrl           *name_;
    wxStaticText         *passwordLabel_;
    wxTextCtrl           *password_;
    wxButton             *forget_;
    wxCheckBox           *autoLogin_;
    wxStaticText         *error_;
  };

  // Opens the sheet for `mudId` on `parent` and calls `saved` with the
  // character chosen when the user saves; nothing when they cancel.
  void editCharacters(wxWindow *parent, config::MudLibrary &muds,
                      secrets::SecretStore &store, const std::string &mudId,
                      std::string_view select, std::optional<bool> dark,
                      std::function<void(const std::string &chosen)> saved);

}  // namespace telnetica::app
