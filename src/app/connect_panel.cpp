#include "app/connect_panel.hpp"

#include <algorithm>
#include <optional>

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/dataview.h>
#include <wx/menu.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include "app/characters_dialog.hpp"
#include "app/platform.hpp"
#include "app/text.hpp"
#include "app/theme.hpp"
#include "core/encoding/encoding.hpp"
#include "core/model/welcome.hpp"
#include "core/text/fold.hpp"

namespace telnetica::app {

  namespace {

    enum : int {
      IdEdit = wxID_HIGHEST + 900,
      IdDelete,
    };

    constexpr int kVisibleRows = 6;

    int encodingIndex(std::string_view id) {
      const auto  all  = encoding::encodings();
      const auto *info = encoding::findEncoding(id);
      return info ? static_cast<int>(info - all.data()) : 0;
    }

    wxString deletedText(const wxString &name) {
#ifdef __WXOSX__
      return wxString::Format(tr("Deleted %s. ⌘Z to undo"), name);
#else
      return wxString::Format(tr("Deleted %s. Ctrl+Z to undo"), name);
#endif
    }

  }  // namespace

  ConnectPanel::ConnectPanel(wxWindow *parent, config::MudLibrary &muds,
                             const config::ThemeLibrary  &themes,
                             secrets::SecretStore        &secrets,
                             const config::SettingsStore &settings)
      : wxPanel(parent), muds_(muds), themes_(themes), secrets_(secrets),
        settings_(settings) {
    heading_ = new wxStaticText(this, wxID_ANY, tr("Connect to a MUD"));
    heading_->SetFont(heading_->GetFont().Scaled(1.4f).Bold());

    listLabel_ = new wxStaticText(this, wxID_ANY, tr("Saved MUDs"));
    list_ = new wxDataViewListCtrl(this, wxID_ANY, wxDefaultPosition,
                                   wxDefaultSize, wxDV_NO_HEADER | wxDV_SINGLE);
    list_->AppendTextColumn(wxString(), wxDATAVIEW_CELL_INERT, FromDIP(200));
    auto *where = new wxDataViewTextRenderer("string", wxDATAVIEW_CELL_INERT);
    where->EnableMarkup();
    list_->AppendColumn(new wxDataViewColumn(wxString(), where, 1,
                                             FromDIP(220), wxALIGN_LEFT),
                        "string");
    list_->SetRowHeight(FromDIP(24));
    dim_ = secondaryText();  // until a preset is applied
    setAccessibleLabel(list_, tr("Saved MUDs"));

    // Each label precedes its control, so tab and screen-reader order match.
    auto *nameLabel = new wxStaticText(this, wxID_ANY, tr("Name"));
    name_ = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                           wxTE_PROCESS_ENTER);
    setAccessibleLabel(name_, tr("Name"));
    name_->SetHint(tr("Needed only to save"));
    nameError_ = new wxStaticText(this, wxID_ANY, "");
    nameError_->Hide();
    auto *hostLabel = new wxStaticText(this, wxID_ANY, tr("Host"));
    host_ = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                           wxTE_PROCESS_ENTER);
    setAccessibleLabel(host_, tr("Host"));
    host_->SetHint("mud.example.org");
    auto *portLabel = new wxStaticText(this, wxID_ANY, tr("Port"));
    port_ = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition,
                           wxSize(FromDIP(90), -1), wxTE_PROCESS_ENTER);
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
    path_ = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                           wxTE_PROCESS_ENTER);
    setAccessibleLabel(path_, tr("Path"));
    path_->SetHint("/");
    auto *encodingLabel = new wxStaticText(this, wxID_ANY, tr("Encoding"));
    encoding_ = new wxChoice(this, wxID_ANY);
    setAccessibleLabel(encoding_, tr("Encoding"));
    for (const auto &info : encoding::encodings())
      encoding_->Append(fromUtf8(info.displayName));
    encoding_->SetSelection(0);
    // A saved MUD's characters: the one picked logs in on Connect.
    characterLabel_ = new wxStaticText(this, wxID_ANY, tr("Character"));
    character_      = new wxChoice(this, wxID_ANY);
    setAccessibleLabel(character_, tr("Character"));
    characters_ = new wxButton(this, wxID_ANY, tr("Characters…"));
    setAccessibleLabel(characters_, tr("Characters…"));
    // A saved MUD's theme while connected to it; "Default" is the one
    // chosen in Settings.
    themeLabel_  = new wxStaticText(this, wxID_ANY, tr("Theme"));
    themeChoice_ = new wxChoice(this, wxID_ANY);
    setAccessibleLabel(themeChoice_, tr("Theme"));
    labels_ = {listLabel_,     nameLabel,       hostLabel,
               portLabel,      pathLabel_,      encodingLabel,
               transportLabel, characterLabel_, themeLabel_};

    error_ = new wxStaticText(this, wxID_ANY, "");
    error_->Hide();
    // Made first: it comes first in the button row.
    // TRANSLATORS: opens the shared directory of MUDs, to pick one.
    browse_ = new wxButton(this, wxID_ANY, tr("Browse Directory…"));
    setAccessibleLabel(browse_, tr("Browse Directory…"));
    saveAsNew_ = new wxButton(this, wxID_ANY, tr("Save as New"));
    save_      = new wxButton(this, wxID_ANY, tr("Save"));
    connect_   = new wxButton(this, wxID_OK, tr("Connect"));
    connect_->SetDefault();
    setAccessibleLabel(saveAsNew_, tr("Save as New"));
    setAccessibleLabel(save_, tr("Save"));
    setAccessibleLabel(connect_, tr("Connect"));
    notice_ = new wxStaticText(this, wxID_ANY, "");
    notice_->Hide();

    auto *grid = new wxFlexGridSizer(2, wxSize(12, 8));
    grid->AddGrowableCol(1);
    // The name's error shares the field's cell: a row of its own would keep
    // the grid's gap while hidden and space Name and Host twice as far apart.
    auto *nameCell = new wxBoxSizer(wxVERTICAL);
    nameCell->Add(name_, wxSizerFlags().Expand());
    nameCell->Add(nameError_, wxSizerFlags().Border(wxTOP, 4));
    // Centred on the field alone, so a shown error does not move it down.
    const int nameDrop =
        std::max(0, (name_->GetBestSize().y - nameLabel->GetBestSize().y) / 2);
    grid->Add(nameLabel, wxSizerFlags().Top().Right().Border(wxTOP, nameDrop));
    grid->Add(nameCell, wxSizerFlags().Expand());
    grid->Add(hostLabel, wxSizerFlags().CenterVertical().Right());
    grid->Add(host_, wxSizerFlags().Expand());
    grid->Add(portLabel, wxSizerFlags().CenterVertical().Right());
    auto *portRow = new wxBoxSizer(wxHORIZONTAL);
    portRow->Add(port_, wxSizerFlags().CenterVertical());
    portRow->Add(transportLabel,
                 wxSizerFlags().CenterVertical().Border(wxLEFT, FromDIP(18)));
    portRow->Add(transport_,
                 wxSizerFlags().CenterVertical().Border(wxLEFT, 12));
    grid->Add(portRow);
    // WebSocket only: a row with both cells hidden takes no room or gap.
    grid->Add(pathLabel_, wxSizerFlags().CenterVertical().Right());
    grid->Add(path_, wxSizerFlags().Expand());
    showPath(false);
    grid->Add(encodingLabel, wxSizerFlags().CenterVertical().Right());
    grid->Add(encoding_, wxSizerFlags().Expand());
    // Saved MUDs only: hidden, like the path, when there is none.
    grid->Add(characterLabel_, wxSizerFlags().CenterVertical().Right());
    auto *characterRow = new wxBoxSizer(wxHORIZONTAL);
    characterRow->Add(character_, wxSizerFlags(1).CenterVertical());
    characterRow->Add(characters_,
                      wxSizerFlags().CenterVertical().Border(wxLEFT, 8));
    grid->Add(characterRow, wxSizerFlags().Expand());
    grid->Add(themeLabel_, wxSizerFlags().CenterVertical().Right());
    grid->Add(themeChoice_, wxSizerFlags().Expand());

    // Browse Directory… finds a MUD rather than acting on the fields: apart,
    // on the left.
    auto *buttons = new wxBoxSizer(wxHORIZONTAL);
    buttons->Add(browse_);
    buttons->AddStretchSpacer();
    buttons->Add(saveAsNew_, wxSizerFlags().Border(wxRIGHT, 8));
    buttons->Add(save_, wxSizerFlags().Border(wxRIGHT, 8));
    buttons->Add(connect_);

    // One left-aligned column about 60 characters wide, in the upper third.
    auto *column = new wxBoxSizer(wxVERTICAL);
    column->Add(heading_, wxSizerFlags().Border(wxBOTTOM, 18));
    column->Add(listLabel_, wxSizerFlags().Border(wxBOTTOM, 6));
    column->Add(list_, wxSizerFlags().Expand().Border(wxBOTTOM, 18));
    column->Add(grid, wxSizerFlags().Expand());
    column->Add(error_, wxSizerFlags().Border(wxTOP, 10));
    column->Add(buttons, wxSizerFlags().Expand().Border(wxTOP, 18));
    column->Add(notice_, wxSizerFlags().Border(wxTOP, 14));
    column->SetMinSize(wxSize(GetCharWidth() * 60, -1));

    auto *outer = new wxBoxSizer(wxVERTICAL);
    outer->AddStretchSpacer(1);
    outer->Add(column, wxSizerFlags().Left().Border(wxLEFT | wxRIGHT, FromDIP(48)));
    outer->AddStretchSpacer(2);
    SetSizer(outer);

    list_->Bind(wxEVT_DATAVIEW_SELECTION_CHANGED, [this](wxDataViewEvent &) {
      if (const auto *mud = selected())
        fill(*mud);
    });
    list_->Bind(wxEVT_DATAVIEW_ITEM_ACTIVATED, [this](wxDataViewEvent &) { submit(); });
    list_->Bind(wxEVT_DATAVIEW_ITEM_CONTEXT_MENU, &ConnectPanel::onContextMenu, this);
    Bind(wxEVT_CHAR_HOOK, &ConnectPanel::onKey, this);
    for (wxTextCtrl *text : {name_, host_, port_, path_}) {
      text->Bind(wxEVT_TEXT, [this](wxCommandEvent &) { updateButtons(); });
      text->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent &) { submit(); });
    }
    encoding_->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) { updateButtons(); });
    themeChoice_->Bind(wxEVT_CHOICE,
                       [this](wxCommandEvent &) { updateButtons(); });
    characters_->Bind(wxEVT_BUTTON,
                      [this](wxCommandEvent &) { editCharacters(); });
    transport_->Bind(wxEVT_CHOICE,
                     [this](wxCommandEvent &) { transportChosen(); });
    host_->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent &event) {
      spreadTypedUrl();
      event.Skip();
    });
    connect_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { submit(); });
    save_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { save(); });
    saveAsNew_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { saveAsNew(); });
    browse_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
      if (onBrowseDirectory)
        onBrowseDirectory();
    });
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { editSelected(); }, IdEdit);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { remove(); }, IdDelete);

    reload();
  }

  ConnectPanel::~ConnectPanel() {
    if (const config::Mud *gone = muds_.lastRemoved())
      secrets::removeAll(secrets_, *gone);
  }

  std::string ConnectPanel::selectedMudId() const {
    const config::Mud *mud = selected();
    return mud ? mud->id : std::string();
  }

  std::string ConnectPanel::selectedCharacter() const {
    const int at = character_->GetSelection();
    if (at <= 0 || at > static_cast<int>(characterNames_.size()))
      return {};
    return characterNames_[static_cast<std::size_t>(at - 1)];
  }

  // The selected MUD's characters, `select` chosen (none when empty or
  // gone); the row is hidden when no saved MUD is selected.
  void ConnectPanel::fillCharacters(const config::Mud *mud,
                                    std::string_view   select) {
    character_->Clear();
    characterNames_.clear();
    // TRANSLATORS: no character chosen: connecting logs in by hand.
    character_->Append(tr("None"));
    int chosen = 0;
    if (mud) {
      for (const auto &c : mud->characters) {
        characterNames_.push_back(c.name);
        character_->Append(fromUtf8(c.name));
      }
      if (const auto *c = config::findCharacter(*mud, select);
          c && !select.empty())
        chosen = static_cast<int>(c - mud->characters.data()) + 1;
    }
    character_->SetSelection(chosen);
    character_->Enable(!characterNames_.empty());
    const bool shown = mud != nullptr;
    if (characterLabel_->IsShown() != shown) {
      characterLabel_->Show(shown);
      character_->Show(shown);
      characters_->Show(shown);
    }
    Layout();
  }

  void ConnectPanel::fillThemes(const config::Mud *mud,
                                std::string_view   select) {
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
    const bool shown = mud != nullptr;
    if (themeLabel_->IsShown() != shown) {
      themeLabel_->Show(shown);
      themeChoice_->Show(shown);
    }
    Layout();
  }

  void ConnectPanel::refreshThemes() {
    const FormFields f = fields();
    fillThemes(selected(), f.preset);
    updateButtons();
  }

  void ConnectPanel::editCharacters() {
    const config::Mud *mud = selected();
    if (!mud)
      return;
    app::editCharacters(this, muds_, secrets_, mud->id, selectedCharacter(),
                        dark_, [this, id = mud->id](const std::string &chosen) {
                          if (const config::Mud *now = muds_.find(id);
                              now && selected() == now)
                            fillCharacters(now, chosen);
                          character_->SetFocus();
                        });
  }

  void ConnectPanel::focus() {
    if (list_->IsShown())
      list_->SetFocus();
    else
      host_->SetFocus();
  }

  void ConnectPanel::reload(std::string_view selectId) {
    const config::Mud *current = selected();
    const std::string  keep =
        !selectId.empty() ? std::string(selectId) : current ? current->id : std::string();
    list_->DeleteAllItems();
    rowIds_.clear();
    for (const auto &mud : muds_.muds()) {
      wxVector<wxVariant> row;
      row.push_back(wxVariant(fromUtf8(mud.name)));
      row.push_back(wxVariant(whereText(mud)));
      list_->AppendItem(row);
      rowIds_.push_back(mud.id);
    }
    const bool any = !rowIds_.empty();
    listLabel_->Show(any);
    list_->Show(any);
    if (!any) {
      fillCharacters(nullptr, {});
      fillThemes(nullptr, {});
    }
    const int rows = std::min<int>(static_cast<int>(rowIds_.size()), kVisibleRows);
    list_->SetMinSize(wxSize(-1, rows * FromDIP(24) + FromDIP(6)));
    if (any) {
      const auto it = std::ranges::find(rowIds_, keep);
      select(it == rowIds_.end() ? 0 : static_cast<int>(it - rowIds_.begin()));
    }
    Layout();
  }

  void ConnectPanel::prefill(const config::Settings &settings) {
    const auto &last = settings.last;
    if (last && !last->mudId.empty() && muds_.find(last->mudId)) {
      reload(last->mudId);
      return;
    }
    if (!rowIds_.empty())
      return;  // the first saved MUD is already selected and filled in
    if (last) {
      host_->ChangeValue(fromUtf8(last->host));
      port_->ChangeValue(wxString::Format("%u", static_cast<unsigned>(last->port)));
      setTransport(last->transport);
      path_->ChangeValue(isWebSocket(last->transport) ? fromUtf8(last->path)
                                                      : wxString());
      encoding_->SetSelection(encodingIndex(last->encoding));
    } else {
      encoding_->SetSelection(encodingIndex(settings.defaultEncoding));
    }
    updateButtons();
  }

  wxString ConnectPanel::whereText(const config::Mud &mud) const {
    wxString where = wxString::Format("%s:%u", fromUtf8(mud.host),
                                      static_cast<unsigned>(mud.port));
    if (isWebSocket(mud.transport) && mud.path != "/")
      where += fromUtf8(mud.path);
    switch (mud.transport) {
    case TransportKind::Telnet:
      break;
    case TransportKind::Tls:
      where += wxString::FromUTF8(" · TLS");
      break;
    case TransportKind::Wss:
    case TransportKind::Ws:
      where += wxString::FromUTF8(" · ") + fromUtf8(transportId(mud.transport));
      break;
    }
    return dimMarkup(where, dim_);
  }

  const config::Mud *ConnectPanel::selected() const {
    const int row = list_->GetSelectedRow();
    if (row == wxNOT_FOUND || row >= static_cast<int>(rowIds_.size()))
      return nullptr;
    return muds_.find(rowIds_[static_cast<std::size_t>(row)]);
  }

  void ConnectPanel::select(int row) {
    // Selecting from code sends no event, so the fields are filled here.
    list_->SelectRow(static_cast<unsigned>(row));
    list_->EnsureVisible(list_->RowToItem(row));
    if (const auto *mud = selected())
      fill(*mud);
  }

  void ConnectPanel::fill(const config::Mud &mud) {
    const FormFields f = fieldsFrom(mud);
    name_->ChangeValue(fromUtf8(f.name));
    host_->ChangeValue(fromUtf8(f.host));
    port_->ChangeValue(fromUtf8(f.port));
    setTransport(f.transport);
    path_->ChangeValue(fromUtf8(f.path));
    encoding_->SetSelection(encodingIndex(f.encoding));
    fillCharacters(&mud, defaultCharacter(mud));
    fillThemes(&mud, f.preset);
    clearErrors();
    updateButtons();
  }

  TransportKind ConnectPanel::transport() const {
    const int at = transport_->GetSelection();
    return at == wxNOT_FOUND ? shownTransport_
                             : choices_[static_cast<std::size_t>(at)];
  }

  // Shows `kind` without touching the port, as when a MUD is filled in.
  // Without TLS in the build a TLS or wss MUD is shown with no type chosen:
  // connecting reports that it cannot be done.
  void ConnectPanel::setTransport(TransportKind kind) {
    shownTransport_ = kind;
    const auto it   = std::ranges::find(choices_, kind);
    transport_->SetSelection(it == choices_.end()
                                 ? wxNOT_FOUND
                                 : static_cast<int>(it - choices_.begin()));
    port_->SetHint(std::to_string(defaultPort(kind)));
    showPath(isWebSocket(kind));
  }

  void ConnectPanel::showPath(bool shown) {
    if (pathLabel_->IsShown() == shown)
      return;
    pathLabel_->Show(shown);
    path_->Show(shown);
    Layout();
  }

  // The user picked another connection type: the port follows when it held
  // the usual one for the type before.
  void ConnectPanel::transportChosen() {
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
  void ConnectPanel::spreadTypedUrl() {
    const auto spread = spreadUrl(fields());
    if (!spread)
      return;
    host_->ChangeValue(fromUtf8(spread->host));
    port_->ChangeValue(fromUtf8(spread->port));
    path_->ChangeValue(fromUtf8(spread->path));
    setTransport(spread->transport);
    updateButtons();
  }

  FormFields ConnectPanel::fields() const {
    FormFields f;
    f.name         = name_->GetValue().utf8_string();
    f.host         = host_->GetValue().utf8_string();
    f.port         = port_->GetValue().utf8_string();
    f.transport    = transport();
    f.path         = path_->GetValue().utf8_string();
    const int item = encoding_->GetSelection();
    if (item != wxNOT_FOUND)
      f.encoding = std::string(encoding::encodings()[static_cast<std::size_t>(item)].id);
    const int theme = themeChoice_->GetSelection();
    if (theme > 0 && theme < static_cast<int>(themeIds_.size()))
      f.preset = themeIds_[static_cast<std::size_t>(theme)];
    // A theme that is gone shows as Default, and is kept until another is
    // chosen.
    else if (const config::Mud *mud = selected();
             mud && !themes_.exists(mud->preset))
      f.preset = mud->preset;
    return f;
  }

  void ConnectPanel::updateButtons() {
    const config::Mud *mud = selected();
    const FormFields   f   = fields();
    save_->Enable(mud && differs(f, *mud));
    saveAsNew_->Enable(!trimAscii(f.name).empty());
  }

  void ConnectPanel::submit() {
    spreadTypedUrl();
    const FormFields f       = fields();
    const auto       options = connectOptionsFrom(f);
    if (!options) {
      showFormError(options.error());
      return;
    }
    ConnectRequest request;
    request.options        = *options;
    const config::Mud *mud = selected();
    if (mud && mud->host == options->host && mud->port == options->port &&
        mud->encoding == options->encoding &&
        mud->transport == options->transport && mud->path == options->path) {
      request.mudId               = mud->id;
      request.name                = mud->name;
      request.options.subprotocol = mud->subprotocol;
      request.character           = selectedCharacter();
      request.preset              = f.preset;  // as chosen, saved or not
    } else {
      const std::string_view name = trimAscii(f.name);
      request.name = name.empty() ? options->host : std::string(name);
    }
    clearErrors();
    if (onConnect)
      onConnect(request);
  }

  void ConnectPanel::save() {
    const config::Mud *current = selected();
    if (!current)
      return;
    spreadTypedUrl();
    auto mud = mudFrom(fields());
    if (!mud) {
      showFormError(mud.error());
      return;
    }
    mud->id     = current->id;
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
    clearErrors();
    reload(mud->id);
    showNotice(tr("Saved"));
    if (onMudsChanged)
      onMudsChanged();
  }

  void ConnectPanel::saveAsNew() {
    spreadTypedUrl();
    auto mud = mudFrom(fields());
    if (!mud) {
      showFormError(mud.error());
      return;
    }
    const wxString name = fromUtf8(mud->name);
    const auto     id   = muds_.add(*mud);
    if (!id) {
      showMudError(id.error(), name);
      return;
    }
    clearErrors();
    reload(*id);
    showNotice(tr("Saved"));
    if (onMudsChanged)
      onMudsChanged();
  }

  void ConnectPanel::remove() {
    const config::Mud *mud = selected();
    if (!mud)
      return;
    const wxString name = fromUtf8(mud->name);
    const int      row  = list_->GetSelectedRow();
    // The MUD deleted before can no longer come back: its passwords go.
    std::optional<config::Mud> before;
    if (const config::Mud *gone = muds_.lastRemoved())
      before = *gone;
    if (!muds_.remove(mud->id)) {
      showNotice(wxString::Format(tr("Could not delete %s."), name));
      return;
    }
    if (before)
      secrets::removeAll(secrets_, *before);
    reload();
    if (!rowIds_.empty())
      select(std::min(row, static_cast<int>(rowIds_.size()) - 1));
    focus();
    showNotice(deletedText(name));
    if (onMudsChanged)
      onMudsChanged();
  }

  bool ConnectPanel::undoDelete() {
    const config::Mud *gone = muds_.lastRemoved();
    if (!gone)
      return false;
    const wxString    name     = fromUtf8(gone->name);
    const config::Mud restored = *gone;
    const auto        id       = muds_.undoRemove();
    if (!id) {
      showNotice(wxString::Format(tr("Could not restore %s."), name));
      secrets::removeAll(secrets_, restored);  // no undo left
      return false;
    }
    // Back under another id: its passwords follow.
    if (*id != restored.id)
      for (const auto &c : restored.characters)
        secrets::move(secrets_, restored.id, c.name, *id, c.name);
    reload(*id);
    focus();
    if (const auto *mud = muds_.find(*id))
      showNotice(wxString::Format(tr("Restored %s."), fromUtf8(mud->name)));
    if (onMudsChanged)
      onMudsChanged();
    return true;
  }

  void ConnectPanel::editSelected() {
    name_->SetFocus();
    name_->SelectAll();
  }

  // The form sits on the preset's background like the output; its native
  // fields follow the window's appearance, which follows the preset. Only
  // colours change: the selection, whatever was typed, the errors shown and
  // the focus stay as they are.
  void ConnectPanel::applyTheme(const Theme &theme) {
    dark_ = theme.dark;
    SetBackgroundColour(theme.background);
    heading_->SetForegroundColour(theme.foreground);
    for (wxStaticText *label : labels_)
      label->SetForegroundColour(theme.foreground);
    for (wxStaticText *text : {nameError_, error_})
      text->SetForegroundColour(theme.foreground);
    notice_->SetForegroundColour(theme.muted);
    // The list is drawn on the preset's background, and its dimmed column
    // keeps the preset's contrast there.
    list_->SetBackgroundColour(theme.background);
    dim_ = theme.readableOn(theme.muted, theme.background);
    for (std::size_t row = 0; row < rowIds_.size(); ++row)
      if (const auto *mud = muds_.find(rowIds_[row]))
        list_->SetValue(wxVariant(whereText(*mud)), static_cast<unsigned>(row), 1);
    list_->Refresh();
    Refresh();
  }

  void ConnectPanel::showNotice(const wxString &text) {
    notice_->SetLabel(text);
    notice_->Show();
    Layout();
    announce(this, text);
  }

  void ConnectPanel::showError(const wxString &message, wxWindow *field,
                               wxStaticText *where) {
    clearErrors();
    where->SetLabel(message);
    where->Show();
    Layout();
    field->SetFocus();
    announce(this, message);
  }

  void ConnectPanel::showFormError(FormError error) {
    switch (error) {
    case FormError::MissingHost:
      showError(tr("Enter the host name or address of the MUD."), host_, error_);
      return;
    case FormError::BadHost:
      showError(tr("Enter a host name or address, without a user name or path."),
                host_, error_);
      return;
    case FormError::BadPort:
      showError(tr("Enter a port between 1 and 65535."), port_, error_);
      return;
    case FormError::BadPath:
      showError(tr("Enter a path such as /ws, without spaces."), path_, error_);
      return;
    case FormError::MissingName:
      showError(tr("Enter a name to save this MUD."), name_, nameError_);
      return;
    }
  }

  void ConnectPanel::showMudError(config::MudError error, const wxString &name) {
    switch (error) {
    case config::MudError::DuplicateName:
      showError(wxString::Format(tr("A MUD named %s already exists"), name), name_,
                nameError_);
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
      showError(wxString::Format(tr("Could not save %s."), name), name_, error_);
      return;
    }
  }

  void ConnectPanel::clearErrors() {
    nameError_->Hide();
    error_->Hide();
    Layout();
  }

  void ConnectPanel::onKey(wxKeyEvent &event) {
    if (event.GetKeyCode() == WXK_ESCAPE && event.GetModifiers() == wxMOD_NONE &&
        onCancel && onCancel())
      return;
    wxWindow  *focused = wxWindow::FindFocus();
    const bool inList  = list_->IsShown() && focused &&
                        (focused == list_ || list_->IsDescendant(focused));
    if (inList && event.GetModifiers() == wxMOD_NONE) {
      switch (event.GetKeyCode()) {
      case WXK_RETURN:
      case WXK_NUMPAD_ENTER:
        submit();
        return;
      case WXK_BACK:    // the Delete key on a Mac keyboard
      case WXK_DELETE:
        remove();
        return;
      default:
        break;
      }
    }
    event.Skip();
  }

  void ConnectPanel::onContextMenu(wxDataViewEvent &event) {
    if (event.GetItem().IsOk())
      select(list_->ItemToRow(event.GetItem()));
    if (!selected())
      return;
    wxMenu menu;
    menu.Append(IdEdit, tr("Edit"));
    menu.Append(IdDelete, tr("Delete"));
    PopupMenu(&menu);
  }

}  // namespace telnetica::app
