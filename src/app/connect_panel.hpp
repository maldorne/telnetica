#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include <wx/colour.h>
#include <wx/panel.h>

#include "core/config/mud.hpp"
#include "core/config/settings.hpp"
#include "core/config/user_themes.hpp"
#include "core/model/connect_form.hpp"
#include "core/secrets/secret_store.hpp"
#include "core/session/session.hpp"

class wxButton;
class wxChoice;
class wxDataViewEvent;
class wxDataViewListCtrl;
class wxStaticText;
class wxTextCtrl;

namespace telnetica::app {

  struct Theme;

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

  // Shown in place of the output while disconnected. The saved MUDs first
  // (arrows move, Enter connects, Delete removes, context menu: Edit and
  // Delete), then name, host, port and encoding with Connect, Save and Save
  // as New, and Browse Directory… apart on the left; the connection type
  // (Telnet, Telnet over TLS, WebSocket wss or ws) sits beside the port, and a
  // Path field shows under it for WebSocket. A wss:// or ws:// URL typed in the
  // host field is spread over the fields. A saved MUD shows its characters in a
  // Character choice, with Characters… beside it to edit them, and its theme in
  // a Theme choice. Messages that would be system lines appear in the notice
  // line under the buttons and are spoken.
  class ConnectPanel : public wxPanel {
  public:
    ConnectPanel(wxWindow *parent, config::MudLibrary &muds,
                 const config::ThemeLibrary  &themes,
                 secrets::SecretStore        &secrets,
                 const config::SettingsStore &settings);
    // A deleted MUD's passwords are kept for undo until another is deleted
    // or the window closes.
    ~ConnectPanel() override;

    void focus();
    // Rebuilds the list from the library and selects `selectId` (or keeps
    // the selection).
    void reload(std::string_view selectId = {});
    // Selects the last saved MUD used, or fills in the last connection, or
    // just the default encoding.
    void prefill(const config::Settings &settings);
    void showNotice(const wxString &text);
    void applyTheme(const Theme &theme);
    // Restores the last deleted MUD; false when there is none or it could
    // not be restored (the notice line says so).
    bool undoDelete();
    // The saved MUD selected in the list, or empty.
    std::string selectedMudId() const;
    // The character chosen for it, or empty.
    std::string selectedCharacter() const;
    // Opens the Characters sheet for the selected MUD.
    void editCharacters();
    // The themes changed: the Theme choice lists them again, keeping its
    // choice.
    void refreshThemes();

    std::function<void(const ConnectRequest &)> onConnect;
    std::function<void()>                       onMudsChanged;
    // Browse Directory…: opens the shared MUD directory.
    std::function<void()> onBrowseDirectory;
    // Escape: leaves the form when there is somewhere to go back to; false
    // when there is not, and the key goes on.
    std::function<bool()>                       onCancel;

  private:
    FormFields         fields() const;
    const config::Mud *selected() const;
    void               select(int row);
    void               fill(const config::Mud &mud);
    void fillCharacters(const config::Mud *mud, std::string_view select);
    // The Theme row for `mud` (hidden without one), `select` chosen.
    void fillThemes(const config::Mud *mud, std::string_view select);
    TransportKind      transport() const;
    void               setTransport(TransportKind kind);
    void               transportChosen();
    void               showPath(bool shown);
    void               spreadTypedUrl();
    void               updateButtons();
    wxString           whereText(const config::Mud &mud) const;
    void               submit();
    void               save();
    void               saveAsNew();
    void               remove();
    void               editSelected();
    void               showError(const wxString &message, wxWindow *field,
                                 wxStaticText *where);
    void               showFormError(FormError error);
    void               showMudError(config::MudError error, const wxString &name);
    void               clearErrors();
    void               onKey(wxKeyEvent &event);
    void               onContextMenu(wxDataViewEvent &event);

    config::MudLibrary          &muds_;
    const config::ThemeLibrary  &themes_;
    secrets::SecretStore        &secrets_;
    const config::SettingsStore &settings_;
    bool                         dark_ = false;
    std::vector<std::string> rowIds_;
    wxStaticText            *heading_;
    wxStaticText            *listLabel_;
    wxDataViewListCtrl      *list_;
    std::vector<wxStaticText *> labels_;
    wxTextCtrl              *name_;
    wxTextCtrl              *host_;
    wxTextCtrl              *port_;
    wxChoice                   *transport_;
    std::vector<TransportKind>  choices_;  // the kinds this build offers
    TransportKind               shownTransport_ = TransportKind::Telnet;
    wxStaticText               *pathLabel_;
    wxTextCtrl                 *path_;
    wxChoice                *encoding_;
    wxStaticText                *characterLabel_;
    wxChoice                    *character_;
    wxButton                    *characters_;
    std::vector<std::string>     characterNames_;  // after "None" in the choice
    wxStaticText                *themeLabel_;
    wxChoice                    *themeChoice_;
    std::vector<std::string>     themeIds_;  // "" first: the global theme
    wxStaticText            *nameError_;
    wxStaticText            *error_;
    wxStaticText            *notice_;
    wxButton                *connect_;
    wxButton                *save_;
    wxButton                *saveAsNew_;
    wxButton                    *browse_;
    wxColour                 dim_;  // the host:port column
  };

}  // namespace telnetica::app
