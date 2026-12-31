#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include <wx/panel.h>

#include "core/config/mud.hpp"
#include "core/model/welcome.hpp"
#include "core/secrets/secret_store.hpp"
#include "core/session/session.hpp"

class wxBoxSizer;
class wxButton;
class wxDataViewEvent;
class wxDataViewListCtrl;
class wxSizer;
class wxStaticBitmap;
class wxStaticText;

namespace telnetica::app {

  // What Connect asks for: where to go, and which saved MUD it is (empty id
  // when it is not one). `name` is the MUD's name, or the host. `character`
  // is one of the saved MUD's characters, or empty; the login itself is
  // added on connecting, with the password read then.
  struct ConnectRequest {
    ConnectOptions options;
    std::string    mudId;
    std::string    name;
    std::string    character;
    // A saved MUD's theme, drawn while connected; empty for the global one.
    std::string preset{};
  };

  // Shown in place of the output while disconnected, in system colours. A
  // centred column: the app icon, "Telnetica" and the version; "Saved MUDs"
  // and the list (two lines a row: the name; address, last character and how
  // long ago), most recently played first, filling the height and
  // scrolling; + − Edit… under it; Browse Directory… on the left and New
  // Connection… and Connect on the right. Connect says "Connect as <name>"
  // for a MUD with characters, with an arrow after it that lists them and
  // "No character". Enter and double-click connect; Delete removes (⌘Z
  // undoes); the context menu has Edit and Delete. With no saved MUDs the
  // list gives way to "No saved MUDs yet". Notices show under the buttons
  // and are spoken.
  class WelcomePanel : public wxPanel {
  public:
    WelcomePanel(wxWindow *parent, config::MudLibrary &muds,
                 secrets::SecretStore &secrets);
    // A deleted MUD's passwords are kept for undo until another is deleted
    // or the window closes.
    ~WelcomePanel() override;

    void focus();
    // Rebuilds the list from the library and selects `selectId` (or keeps
    // the selection, and the character chosen for it).
    void reload(std::string_view selectId = {});
    void showNotice(const wxString &text);
    // Restores the last deleted MUD; false when there is none or it could
    // not be restored (the notice line says so).
    bool undoDelete();
    // The saved MUD selected in the list, or empty.
    std::string selectedMudId() const;
    // The character Connect would use, or empty.
    std::string selectedCharacter() const;
    // Connect uses `name` (one of the selected MUD's characters; empty or
    // unknown for none).
    void setCharacter(std::string_view name);

    std::function<void(const ConnectRequest &)> onConnect;
    std::function<void()>                       onMudsChanged;
    // Browse Directory…: opens the shared MUD directory.
    std::function<void()> onBrowseDirectory;
    // + and New Connection…: opens the New Connection sheet.
    std::function<void()> onNewConnection;
    // Edit… and the context menu's Edit: opens Edit MUD for `id`.
    std::function<void(const std::string &id)> onEdit;
    // Escape: leaves the screen when there is somewhere to go back to;
    // false when there is not, and the key goes on.
    std::function<bool()> onCancel;

  private:
    const config::Mud *selected() const;
    // Selects `row`; the character goes back to the MUD's default.
    void     select(int row);
    void     restyleRows();      // the selected row's subtitle undimmed
    void     updateConnect();    // label, arrow, enabled
    void     chooseCharacter();  // the arrow's menu
    void     submit();
    void     remove();
    void     fitColumn();
    void     applySystemColours();
    void     onKey(wxKeyEvent &event);
    void     onContextMenu(wxDataViewEvent &event);
    wxString rowText(const config::Mud &mud, bool chosen) const;
    wxString subtitle(const config::Mud &mud) const;
    wxString agoText(const Ago &ago) const;

    config::MudLibrary      &muds_;
    secrets::SecretStore    &secrets_;
    std::vector<std::string> rowIds_;
    std::string              character_;  // chosen for the selected MUD
    bool                     reloading_ = false;
    wxBoxSizer              *column_;
    wxSizer                 *listButtons_, *emptyBox_;
    wxStaticBitmap          *icon_;
    wxStaticText            *listLabel_, *empty_, *notice_;
    wxDataViewListCtrl      *list_;
    wxButton                *add_, *remove_, *edit_;
    wxButton                *browse_, *newConnection_, *connect_;
    wxButton                *chooseCharacter_;  // the arrow
  };

}  // namespace telnetica::app
