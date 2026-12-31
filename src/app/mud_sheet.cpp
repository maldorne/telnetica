#include "app/mud_sheet.hpp"

#include <algorithm>
#include <utility>

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/listbox.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/windowptr.h>

#include "app/characters_dialog.hpp"
#include "app/platform.hpp"
#include "app/sheets.hpp"
#include "app/text.hpp"
#include "app/theme.hpp"
#include "core/encoding/encoding.hpp"
#include "core/text/fold.hpp"

namespace telnetica::app {

  namespace {

    constexpr int kCharacterRows = 4;

    int encodingIndex(std::string_view id) {
      const auto  all  = encoding::encodings();
      const auto *info = encoding::findEncoding(id);
      return info ? static_cast<int>(info - all.data()) : 0;
    }

  }  // namespace

  MudSheet::MudSheet(wxWindow *parent, Mode mode, config::MudLibrary &muds,
                     const config::ThemeLibrary &themes,
                     secrets::SecretStore &secrets, std::string mudId,
                     std::string encoding, std::optional<bool> dark)
      : wxDialog(parent, wxID_ANY,
                 mode == Mode::New ? tr("New Connection") : tr("Edit MUD")),
        mode_(mode), muds_(muds), themes_(themes), secrets_(secrets),
        dark_(dark), mudId_(std::move(mudId)) {
    // Each label precedes its control, so tab and screen-reader order match.
    auto *nameLabel = new wxStaticText(this, wxID_ANY, tr("Name"));
    nameField_      = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition,
                                     wxSize(FromDIP(280), -1));
    setAccessibleLabel(nameField_, tr("Name"));
    if (mode_ == Mode::New)
      nameField_->SetHint(tr("Needed only to save"));
    nameError_ = new wxStaticText(this, wxID_ANY, "");
    nameError_->Hide();
    auto *hostLabel = new wxStaticText(this, wxID_ANY, tr("Host"));
    host_           = new wxTextCtrl(this, wxID_ANY, "");
    setAccessibleLabel(host_, tr("Host"));
    host_->SetHint("mud.example.org");
    auto *portLabel = new wxStaticText(this, wxID_ANY, tr("Port"));
    port_           = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition,
                                     wxSize(FromDIP(90), -1));
    setAccessibleLabel(port_, tr("Port"));
    port_->SetHint(std::to_string(kDefaultPort));  // empty means this port
    // Builds without TLS offer only the plain kinds.
    auto *transportLabel = new wxStaticText(this, wxID_ANY, tr("Connection"));
    transport_           = new wxChoice(this, wxID_ANY);
    for (const auto kind : {TransportKind::Telnet, TransportKind::Tls,
                            TransportKind::Wss, TransportKind::Ws}) {
      if (!transportAvailable(kind))
        continue;
      choices_.push_back(kind);
      switch (kind) {
      case TransportKind::Telnet:
        transport_->Append(tr("Telnet"));
        break;
      case TransportKind::Tls:
        // TRANSLATORS: a connection type: telnet inside an encrypted TLS
        // connection.
        transport_->Append(tr("Telnet over TLS"));
        break;
      case TransportKind::Wss:
        // TRANSLATORS: a connection type: WebSocket encrypted with TLS, as
        // web clients use (wss:// addresses).
        transport_->Append(tr("WebSocket (wss)"));
        break;
      case TransportKind::Ws:
        // TRANSLATORS: a connection type: WebSocket without encryption
        // (ws:// addresses).
        transport_->Append(tr("WebSocket (ws)"));
        break;
      }
    }
    transport_->SetSelection(0);
    setAccessibleLabel(transport_, tr("Connection"));
    // TRANSLATORS: the path of a WebSocket address, e.g. /ws in
    // wss://mud.example.org/ws.
    pathLabel_ = new wxStaticText(this, wxID_ANY, tr("Path"));
    path_      = new wxTextCtrl(this, wxID_ANY, "");
    setAccessibleLabel(path_, tr("Path"));
    path_->SetHint("/");
    auto *encodingLabel = new wxStaticText(this, wxID_ANY, tr("Encoding"));
    encoding_           = new wxChoice(this, wxID_ANY);
    setAccessibleLabel(encoding_, tr("Encoding"));
    for (const auto &info : encoding::encodings())
      encoding_->Append(fromUtf8(info.displayName));
    encoding_->SetSelection(encodingIndex(encoding));
    // The MUD's theme while connected to it; "Default" is the one chosen in
    // Settings.
    auto *themeLabel = new wxStaticText(this, wxID_ANY, tr("Theme"));
    themeChoice_     = new wxChoice(this, wxID_ANY);
    setAccessibleLabel(themeChoice_, tr("Theme"));
    // A saved MUD's characters: listed here, edited in their own sheet.
    wxStaticText *charactersLabel = nullptr;
    if (mode_ == Mode::Edit) {
      charactersLabel = new wxStaticText(this, wxID_ANY, tr("Characters"));
      characterList_  = new wxListBox(this, wxID_ANY, wxDefaultPosition,
                                      wxDefaultSize, 0, nullptr, wxLB_SINGLE);
      setAccessibleLabel(characterList_, tr("Characters"));
      characters_ = new wxButton(this, wxID_ANY, tr("Characters…"));
      setAccessibleLabel(characters_, tr("Characters…"));
    }
    // Each field's error shows under it; error_ is for saving failures.
    hostError_ = new wxStaticText(this, wxID_ANY, "");
    portError_ = new wxStaticText(this, wxID_ANY, "");
    pathError_ = new wxStaticText(this, wxID_ANY, "");
    error_     = new wxStaticText(this, wxID_ANY, "");
    for (wxStaticText *text : {hostError_, portError_, pathError_, error_})
      text->Hide();

    auto *grid = new wxFlexGridSizer(2, wxSize(12, 8));
    grid->AddGrowableCol(1);
    // Each error shares its field's cell: a row of its own would keep the
    // grid's gap while hidden and space the rows twice as far apart. The
    // label is centred on the field alone, so a shown error does not move
    // it down.
    const auto addRow = [grid](wxStaticText *label, wxSizer *content,
                               wxStaticText *error, bool expand) {
      auto *cell = new wxBoxSizer(wxVERTICAL);
      cell->Add(content, expand ? wxSizerFlags().Expand() : wxSizerFlags());
      cell->Add(error, wxSizerFlags().Border(wxTOP, 4));
      const int drop =
          std::max(0, (content->CalcMin().y - label->GetBestSize().y) / 2);
      grid->Add(label, wxSizerFlags().Top().Right().Border(wxTOP, drop));
      grid->Add(cell, wxSizerFlags().Expand());
    };
    const auto alone = [](wxWindow *field) {
      auto *box = new wxBoxSizer(wxHORIZONTAL);
      box->Add(field, wxSizerFlags(1));
      return box;
    };
    addRow(nameLabel, alone(nameField_), nameError_, true);
    addRow(hostLabel, alone(host_), hostError_, true);
    auto *portRow = new wxBoxSizer(wxHORIZONTAL);
    portRow->Add(port_, wxSizerFlags().CenterVertical());
    portRow->Add(transportLabel,
                 wxSizerFlags().CenterVertical().Border(wxLEFT, FromDIP(18)));
    portRow->Add(transport_,
                 wxSizerFlags().CenterVertical().Border(wxLEFT, 12));
    addRow(portLabel, portRow, portError_, false);
    // WebSocket only: a row with both cells hidden takes no room or gap.
    addRow(pathLabel_, alone(path_), pathError_, true);
    pathLabel_->Hide();
    path_->Hide();
    grid->Add(encodingLabel, wxSizerFlags().CenterVertical().Right());
    grid->Add(encoding_, wxSizerFlags().Expand());
    grid->Add(themeLabel, wxSizerFlags().CenterVertical().Right());
    grid->Add(themeChoice_, wxSizerFlags().Expand());
    if (mode_ == Mode::Edit) {
      // A short list, with Characters… under it as in the characters sheet.
      characterList_->SetMinSize(wxSize(
          -1, kCharacterRows * (GetCharHeight() + FromDIP(5)) + FromDIP(4)));
      const int listDrop = std::max(
          0, (GetCharHeight() + FromDIP(5) - charactersLabel->GetBestSize().y) /
                 2);
      grid->Add(charactersLabel,
                wxSizerFlags().Top().Right().Border(wxTOP, listDrop));
      auto *charactersCell = new wxBoxSizer(wxVERTICAL);
      charactersCell->Add(characterList_, wxSizerFlags().Expand());
      charactersCell->Add(characters_, wxSizerFlags().Border(wxTOP, 8));
      grid->Add(charactersCell, wxSizerFlags().Expand());
    }

    wxSizer *buttons = nullptr;
    if (mode_ == Mode::New) {
      ok_ = new wxButton(this, wxID_OK, tr("Save and Connect"));
      setAccessibleLabel(ok_, tr("Save and Connect"));
      connect_ = new wxButton(this, wxID_APPLY, tr("Connect"));
      setAccessibleLabel(connect_, tr("Connect"));
    } else {
      ok_ = new wxButton(this, wxID_OK, tr("Save"));
      setAccessibleLabel(ok_, tr("Save"));
    }
    ok_->SetDefault();
    auto *cancel = new wxButton(this, wxID_CANCEL, tr("Cancel"));
#ifndef __WXOSX__
    // The standard sizer puts Apply in an odd place outside macOS: Cancel,
    // Connect, Save and Connect, on the right, by hand.
    if (connect_) {
      auto *row = new wxBoxSizer(wxHORIZONTAL);
      row->AddStretchSpacer();
      row->Add(cancel);
      row->Add(connect_, wxSizerFlags().Border(wxLEFT, 8));
      row->Add(ok_, wxSizerFlags().Border(wxLEFT, 8));
      buttons = row;
    }
#endif
    if (!buttons) {
      auto *standard = new wxStdDialogButtonSizer;
      if (connect_)
        standard->AddButton(connect_);
      standard->SetAffirmativeButton(ok_);
      standard->SetCancelButton(cancel);
      standard->Realize();
      buttons = standard;
    }

    auto *outer = new wxBoxSizer(wxVERTICAL);
    outer->Add(grid, wxSizerFlags(1).Expand().Border(wxALL, 20));
    outer->Add(error_, wxSizerFlags().Border(wxLEFT | wxRIGHT | wxBOTTOM, 20));
    outer->Add(buttons,
               wxSizerFlags().Expand().Border(wxLEFT | wxRIGHT | wxBOTTOM, 20));
    SetSizer(outer);

    if (const config::Mud *mud = editedMud()) {
      fill(*mud);
    } else {
      fillThemes({});
      updateButtons();
    }
    Fit();
    applyAppearance(this, dark_);

    for (wxTextCtrl *text : {nameField_, host_, port_, path_})
      text->Bind(wxEVT_TEXT, [this](wxCommandEvent &) { updateButtons(); });
    encoding_->Bind(wxEVT_CHOICE,
                    [this](wxCommandEvent &) { updateButtons(); });
    themeChoice_->Bind(wxEVT_CHOICE,
                       [this](wxCommandEvent &) { updateButtons(); });
    transport_->Bind(wxEVT_CHOICE,
                     [this](wxCommandEvent &) { transportChosen(); });
    host_->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent &event) {
      spreadTypedUrl();
      event.Skip();
    });
    if (characters_)
      characters_->Bind(wxEVT_BUTTON,
                        [this](wxCommandEvent &) { editCharacters(); });
    if (connect_)
      connect_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { connectOnly(); });
    ok_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
      if (mode_ == Mode::New)
        saveAndConnect();
      else
        saveEdits();
    });

    nameField_->SetFocus();
  }

  const config::Mud *MudSheet::editedMud() const {
    return mode_ == Mode::Edit ? muds_.find(mudId_) : nullptr;
  }

  void MudSheet::fill(const config::Mud &mud) {
    const FormFields f = fieldsFrom(mud);
    nameField_->ChangeValue(fromUtf8(f.name));
    host_->ChangeValue(fromUtf8(f.host));
    port_->ChangeValue(fromUtf8(f.port));
    setTransport(f.transport);
    path_->ChangeValue(fromUtf8(f.path));
    encoding_->SetSelection(encodingIndex(f.encoding));
    fillThemes(f.preset);
    fillCharacters();
    clearErrors();
    updateButtons();
  }

  // The edited MUD's characters as saved now.
  void MudSheet::fillCharacters() {
    if (!characterList_)
      return;
    characterList_->Clear();
    characterNames_.clear();
    if (const config::Mud *mud = editedMud())
      for (const auto &c : mud->characters) {
        characterNames_.push_back(c.name);
        characterList_->Append(fromUtf8(c.name));
      }
  }

  void MudSheet::editCharacters() {
    const int   at = characterList_->GetSelection();
    std::string select;
    if (at >= 0 && at < static_cast<int>(characterNames_.size()))
      select = characterNames_[static_cast<std::size_t>(at)];
    app::editCharacters(this, muds_, secrets_, mudId_, select, dark_,
                        [this](const std::string &chosen) {
                          fillCharacters();
                          const auto it =
                              std::ranges::find(characterNames_, chosen);
                          if (it != characterNames_.end())
                            characterList_->SetSelection(
                                static_cast<int>(it - characterNames_.begin()));
                          characters_->SetFocus();
                        });
  }

  void MudSheet::fillThemes(std::string_view select) {
    themeChoice_->Clear();
    themeIds_ = {std::string()};
    // TRANSLATORS: a saved MUD's theme: the one chosen in Settings.
    themeChoice_->Append(tr("Default"));
    for (const auto &entry : presetEntries(themes_)) {
      themeIds_.push_back(entry.id);
      themeChoice_->Append(entry.label);
    }
    const auto it = std::ranges::find(themeIds_, select);
    themeChoice_->SetSelection(
        it == themeIds_.end() ? 0 : static_cast<int>(it - themeIds_.begin()));
  }

  TransportKind MudSheet::transport() const {
    const int at = transport_->GetSelection();
    return at == wxNOT_FOUND ? shownTransport_
                             : choices_[static_cast<std::size_t>(at)];
  }

  // Shows `kind` without touching the port, as when a MUD is filled in.
  // Without TLS in the build a TLS or wss MUD is shown with no type chosen:
  // connecting reports that it cannot be done.
  void MudSheet::setTransport(TransportKind kind) {
    shownTransport_ = kind;
    const auto it   = std::ranges::find(choices_, kind);
    transport_->SetSelection(it == choices_.end()
                                 ? wxNOT_FOUND
                                 : static_cast<int>(it - choices_.begin()));
    port_->SetHint(std::to_string(defaultPort(kind)));
    showPath(isWebSocket(kind));
  }

  void MudSheet::showPath(bool shown) {
    if (pathLabel_->IsShown() == shown)
      return;
    pathLabel_->Show(shown);
    path_->Show(shown);
    if (!shown)
      pathError_->Hide();
    relayout();
  }

  // The sheet grows and shrinks with the rows shown.
  void MudSheet::relayout() {
    Layout();
    Fit();
  }

  // The user picked another connection type: the port follows when it held
  // the usual one for the type before.
  void MudSheet::transportChosen() {
    const TransportKind before = shownTransport_;
    const TransportKind now    = transport();
    const std::string   port   = port_->GetValue().utf8_string();
    const std::string   next   = portAfterSwitch(port, before, now);
    if (next != port)
      port_->ChangeValue(fromUtf8(next));
    setTransport(now);
    updateButtons();
  }

  // A wss:// or ws:// URL in the host field goes to the fields it is made
  // of, so the user sees what will be used.
  void MudSheet::spreadTypedUrl() {
    const auto spread = spreadUrl(fields());
    if (!spread)
      return;
    host_->ChangeValue(fromUtf8(spread->host));
    port_->ChangeValue(fromUtf8(spread->port));
    path_->ChangeValue(fromUtf8(spread->path));
    setTransport(spread->transport);
    updateButtons();
  }

  FormFields MudSheet::fields() const {
    FormFields f;
    f.name         = nameField_->GetValue().utf8_string();
    f.host         = host_->GetValue().utf8_string();
    f.port         = port_->GetValue().utf8_string();
    f.transport    = transport();
    f.path         = path_->GetValue().utf8_string();
    const int item = encoding_->GetSelection();
    if (item != wxNOT_FOUND)
      f.encoding =
          std::string(encoding::encodings()[static_cast<std::size_t>(item)].id);
    const int theme = themeChoice_->GetSelection();
    if (theme > 0 && theme < static_cast<int>(themeIds_.size()))
      f.preset = themeIds_[static_cast<std::size_t>(theme)];
    // A theme that is gone shows as Default, and is kept until another is
    // chosen.
    else if (const config::Mud *mud = editedMud();
             mud && !themes_.exists(mud->preset))
      f.preset = mud->preset;
    return f;
  }

  void MudSheet::updateButtons() {
    // A URL still in the host field counts as the fields it will become.
    const FormFields typed = fields();
    const FormFields f     = spreadUrl(typed).value_or(typed);
    const bool       valid = connectOptionsFrom(f).has_value();
    if (connect_)
      connect_->Enable(valid);
    const config::Mud *mud = editedMud();
    ok_->Enable(valid && (mode_ == Mode::New || (mud && differs(f, *mud))));
  }

  void MudSheet::connectOnly() {
    spreadTypedUrl();
    const FormFields f       = fields();
    const auto       options = connectOptionsFrom(f);
    if (!options) {
      showFormError(options.error());
      return;
    }
    const std::string_view name = trimAscii(f.name);
    options_                    = *options;
    name_    = name.empty() ? options->host : std::string(name);
    preset_  = f.preset;
    outcome_ = Outcome::Connect;
    EndModal(wxID_OK);
  }

  void MudSheet::saveAndConnect() {
    spreadTypedUrl();
    const FormFields f   = fields();
    auto             mud = mudFrom(f);
    if (!mud) {
      showFormError(mud.error());
      return;
    }
    const auto options = connectOptionsFrom(f);
    if (!options) {
      showFormError(options.error());
      return;
    }
    const wxString name = fromUtf8(mud->name);
    const auto     id   = muds_.add(*mud);
    if (!id) {
      showMudError(id.error(), name);
      return;
    }
    options_ = *options;
    if (const config::Mud *saved = muds_.find(*id)) {
      options_.subprotocol = saved->subprotocol;
      name_                = saved->name;
      preset_              = saved->preset;
    } else {
      name_   = mud->name;
      preset_ = mud->preset;
    }
    savedId_ = *id;
    outcome_ = Outcome::Connect;
    EndModal(wxID_OK);
  }

  void MudSheet::saveEdits() {
    const config::Mud *current = editedMud();
    if (!current) {
      // Deleted while the sheet was open (by an agent, say).
      showError(
          wxString::Format(tr("Could not save %s."), nameField_->GetValue()),
          nameField_, error_);
      return;
    }
    spreadTypedUrl();
    auto mud = mudFrom(fields());
    if (!mud) {
      showFormError(mud.error());
      return;
    }
    mud->id             = current->id;
    mud->notes          = current->notes;
    mud->subprotocol    = current->subprotocol;
    mud->characters     = current->characters;
    mud->lastConnected  = current->lastConnected;
    mud->lastCharacter  = current->lastCharacter;
    const wxString name = fromUtf8(mud->name);
    if (const auto done = muds_.update(*mud); !done) {
      showMudError(done.error(), name);
      return;
    }
    savedId_ = mud->id;
    name_    = mud->name;
    preset_  = mud->preset;
    outcome_ = Outcome::Saved;
    EndModal(wxID_OK);
  }

  void MudSheet::showError(const wxString &message, wxWindow *field,
                           wxStaticText *where) {
    clearErrors();
    where->SetLabel(message);
    where->Show();
    relayout();
    field->SetFocus();
    announce(this, message);
  }

  void MudSheet::showFormError(FormError error) {
    switch (error) {
    case FormError::MissingHost:
      showError(tr("Enter the host name or address of the MUD."), host_,
                hostError_);
      return;
    case FormError::BadHost:
      showError(
          tr("Enter a host name or address, without a user name or path."),
          host_, hostError_);
      return;
    case FormError::BadPort:
      showError(tr("Enter a port between 1 and 65535."), port_, portError_);
      return;
    case FormError::BadPath:
      showError(tr("Enter a path such as /ws, without spaces."), path_,
                pathError_);
      return;
    case FormError::MissingName:
      showError(tr("Enter a name to save this MUD."), nameField_, nameError_);
      return;
    }
  }

  void MudSheet::showMudError(config::MudError error, const wxString &name) {
    switch (error) {
    case config::MudError::DuplicateName:
      showError(wxString::Format(tr("A MUD named %s already exists"), name),
                nameField_, nameError_);
      return;
    case config::MudError::EmptyName:
      showFormError(FormError::MissingName);
      return;
    case config::MudError::MissingHost:
      showFormError(FormError::MissingHost);
      return;
    case config::MudError::BadHost:
      showFormError(FormError::BadHost);
      return;
    case config::MudError::BadPort:
      showFormError(FormError::BadPort);
      return;
    case config::MudError::BadPath:
      showFormError(FormError::BadPath);
      return;
    case config::MudError::EmptyCharacterName:
    case config::MudError::BadCharacterName:
    case config::MudError::DuplicateCharacterName:
    case config::MudError::NotFound:
    case config::MudError::WriteFailed:
      showError(wxString::Format(tr("Could not save %s."), name), nameField_,
                error_);
      return;
    }
  }

  void MudSheet::clearErrors() {
    for (wxStaticText *text :
         {nameError_, hostError_, portError_, pathError_, error_})
      text->Hide();
    relayout();
  }

  void openMudSheet(wxWindow *parent, MudSheet::Mode mode,
                    config::MudLibrary         &muds,
                    const config::ThemeLibrary &themes,
                    secrets::SecretStore &secrets, std::string mudId,
                    std::string encoding, std::optional<bool> dark,
                    std::function<void(const MudSheet &)> done) {
    if (mode == MudSheet::Mode::Edit && !muds.find(mudId))
      return;
    const wxWindowPtr<MudSheet> sheet(new MudSheet(parent, mode, muds, themes,
                                                   secrets, std::move(mudId),
                                                   std::move(encoding), dark));
    sheet->ShowWindowModalThenDo([sheet, done = std::move(done)](int) {
      if (done && !beingDestroyed(sheet.get()))
        done(*sheet);
    });
  }

}  // namespace telnetica::app
