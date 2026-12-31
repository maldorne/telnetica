#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <wx/dialog.h>

#include "core/config/mud.hpp"
#include "core/config/user_themes.hpp"
#include "core/model/connect_form.hpp"
#include "core/secrets/secret_store.hpp"
#include "core/session/session.hpp"

class wxButton;
class wxChoice;
class wxListBox;
class wxStaticText;
class wxTextCtrl;

namespace telnetica::app {

  // A saved MUD's fields, as a sheet on the window (a dialog elsewhere), in
  // system colours. New Connection: Name, Host, Port and Connection, Path
  // (WebSocket only), Encoding, Theme; Cancel, Connect (without saving) and
  // Save and Connect. Edit MUD: the same for one saved MUD plus its
  // characters, listed with Characters… to edit them; Cancel and Save.
  // A wss:// or ws:// URL typed in Host is spread over the fields.
  class MudSheet : public wxDialog {
  public:
    enum class Mode : std::uint8_t {
      New,
      Edit
    };

    // `mudId`: the MUD to edit (Edit only). `encoding`: the one New starts
    // with. `dark`: the appearance the sheet takes; empty for the system's
    // (see applyAppearance).
    MudSheet(wxWindow *parent, Mode mode, config::MudLibrary &muds,
             const config::ThemeLibrary &themes, secrets::SecretStore &secrets,
             std::string mudId, std::string encoding, std::optional<bool> dark);

    // How the sheet closed. Connect: connectOptions() and name() describe
    // the connection (savedId() set after Save and Connect). Saved: Edit's
    // Save. Cancelled: nothing changed.
    enum class Outcome : std::uint8_t {
      Cancelled,
      Saved,
      Connect
    };
    Outcome outcome() const {
      return outcome_;
    }
    const ConnectOptions &connectOptions() const {
      return options_;
    }
    // The MUD's name, or the host.
    const std::string &name() const {
      return name_;
    }
    const std::string &savedId() const {
      return savedId_;
    }
    // The theme chosen, empty for the global one.
    const std::string &preset() const {
      return preset_;
    }

  private:
    FormFields         fields() const;
    const config::Mud *editedMud() const;  // Edit only; null when gone
    void               fill(const config::Mud &mud);
    void               fillCharacters();
    void               editCharacters();
    // The Theme choice, `select` chosen.
    void          fillThemes(std::string_view select);
    TransportKind transport() const;
    void          setTransport(TransportKind kind);
    void          transportChosen();
    void          showPath(bool shown);
    void          spreadTypedUrl();
    void          relayout();
    void          connectOnly();     // New: Connect
    void          saveAndConnect();  // New: Save and Connect
    void          saveEdits();       // Edit: Save
    void updateButtons();  // the default button needs a valid host and port
    void showError(const wxString &message, wxWindow *field,
                   wxStaticText *where);
    void showFormError(FormError error);
    void showMudError(config::MudError error, const wxString &name);
    void clearErrors();

    Mode                        mode_;
    config::MudLibrary         &muds_;
    const config::ThemeLibrary &themes_;
    secrets::SecretStore       &secrets_;
    std::optional<bool>         dark_;
    std::string                 mudId_;
    Outcome                     outcome_ = Outcome::Cancelled;
    ConnectOptions              options_;
    std::string                 name_, savedId_, preset_;
    wxTextCtrl                 *nameField_;
    wxTextCtrl                 *host_;
    wxTextCtrl                 *port_;
    wxChoice                   *transport_;
    std::vector<TransportKind>  choices_;  // the kinds this build offers
    TransportKind               shownTransport_ = TransportKind::Telnet;
    wxStaticText               *pathLabel_;
    wxTextCtrl                 *path_;
    wxChoice                   *encoding_;
    wxChoice                   *themeChoice_;
    std::vector<std::string>    themeIds_;  // "" first: the global theme
    wxListBox                  *characterList_ = nullptr;  // Edit only
    wxButton                   *characters_    = nullptr;  // Edit only
    std::vector<std::string>    characterNames_;
    wxStaticText               *nameError_;
    wxStaticText               *hostError_;
    wxStaticText               *portError_;
    wxStaticText               *pathError_;
    wxStaticText               *error_;  // saving failures
    wxButton                   *ok_;
    wxButton                   *connect_ = nullptr;  // New only
  };

  // Opens the sheet on `parent` (a sheet on macOS, a window-modal dialog
  // elsewhere); `done` runs after it closes, with the sheet still alive. Edit
  // of a MUD that is not in the library opens nothing.
  void openMudSheet(wxWindow *parent, MudSheet::Mode mode,
                    config::MudLibrary         &muds,
                    const config::ThemeLibrary &themes,
                    secrets::SecretStore &secrets, std::string mudId,
                    std::string encoding, std::optional<bool> dark,
                    std::function<void(const MudSheet &)> done);

}  // namespace telnetica::app
