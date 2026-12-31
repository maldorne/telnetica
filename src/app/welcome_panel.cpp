#include "app/welcome_panel.hpp"

#include <algorithm>
#include <chrono>
#include <optional>

#include <wx/button.h>
#include <wx/control.h>
#include <wx/dataview.h>
#include <wx/menu.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/statbmp.h>
#include <wx/stattext.h>

#include "app/app_icon.hpp"
#include "app/platform.hpp"
#include "app/text.hpp"

namespace telnetica::app {

  namespace {

    enum : int {
      IdEdit = wxID_HIGHEST + 900,
      IdDelete,
      IdNoCharacter,
      IdCharacter,  // the first character; the others follow
    };

    constexpr int kIconSize  = 96;   // DIP
    constexpr int kRowHeight = 40;   // DIP: two lines
    constexpr int kMaxWidth  = 560;  // DIP

    wxString deletedText(const wxString &name) {
#ifdef __WXOSX__
      return wxString::Format(tr("Deleted %s. ⌘Z to undo"), name);
#else
      return wxString::Format(tr("Deleted %s. Ctrl+Z to undo"), name);
#endif
    }

    wxString escapeMarkup(const wxString &text) {
      wxString escaped = text;
      escaped.Replace("&", "&amp;");
      escaped.Replace("<", "&lt;");
      escaped.Replace(">", "&gt;");
      return escaped;
    }

    bool darkSystem() {
      return wxSystemSettings::GetAppearance().IsDark();
    }

  }  // namespace

  WelcomePanel::WelcomePanel(wxWindow *parent, config::MudLibrary &muds,
                             secrets::SecretStore &secrets)
      : wxPanel(parent), muds_(muds), secrets_(secrets) {
    icon_       = new wxStaticBitmap(this, wxID_ANY,
                                     appIconBundle(darkSystem(), kIconSize));
    auto *title = new wxStaticText(this, wxID_ANY, "Telnetica");
    title->SetFont(title->GetFont().Scaled(1.6f).Bold());
    // TRANSLATORS: under the app's name on the start screen; %s is the
    // version number, e.g. 0.2.0.
    const wxString versionText =
        wxString::Format(tr("Version %s"), TELNETICA_VERSION);
    auto *version = new wxStaticText(this, wxID_ANY, versionText);

    listLabel_ = new wxStaticText(this, wxID_ANY, tr("Saved MUDs"));
    list_ = new wxDataViewListCtrl(this, wxID_ANY, wxDefaultPosition,
                                   wxDefaultSize, wxDV_NO_HEADER | wxDV_SINGLE);
    // One column, two lines a row: the name in bold, then the subtitle.
    auto *rows = new wxDataViewTextRenderer("string", wxDATAVIEW_CELL_INERT);
    rows->EnableMarkup();
    list_->AppendColumn(
        new wxDataViewColumn(wxString(), rows, 0, FromDIP(400), wxALIGN_LEFT),
        "string");
    list_->SetRowHeight(FromDIP(kRowHeight));
    list_->SetMinSize(wxSize(-1, FromDIP(kRowHeight) * 3 + FromDIP(6)));
    setAccessibleLabel(list_, tr("Saved MUDs"));

    // TRANSLATORS: in place of the list of saved MUDs when there is none.
    empty_ = new wxStaticText(this, wxID_ANY, tr("No saved MUDs yet"),
                              wxDefaultPosition, wxDefaultSize,
                              wxALIGN_CENTRE_HORIZONTAL);

    add_ = new wxButton(this, wxID_ANY, "+", wxDefaultPosition, wxDefaultSize,
                        wxBU_EXACTFIT);
    remove_ = new wxButton(this, wxID_ANY, wxString::FromUTF8("−"),
                           wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    for (wxButton *b : {add_, remove_})
      b->SetMinSize(wxSize(std::max(b->GetBestSize().x, FromDIP(32)), -1));
    edit_ = new wxButton(this, wxID_ANY, tr("Edit…"));
    setAccessibleLabel(add_, tr("New Connection…"));
    setAccessibleLabel(remove_, tr("Delete"));
    setAccessibleLabel(edit_, tr("Edit…"));

    // TRANSLATORS: opens the shared directory of MUDs, to pick one.
    browse_ = new wxButton(this, wxID_ANY, tr("Browse Directory…"));
    setAccessibleLabel(browse_, tr("Browse Directory…"));
    newConnection_ = new wxButton(this, wxID_ANY, tr("New Connection…"));
    setAccessibleLabel(newConnection_, tr("New Connection…"));
    // The two halves of a split button: Connect connects as the character
    // chosen, the arrow after it lists the characters.
    connect_ = new wxButton(this, wxID_OK, tr("Connect"));
    connect_->SetDefault();
    setAccessibleLabel(connect_, tr("Connect"));
    chooseCharacter_ =
        new wxButton(this, wxID_ANY, wxString::FromUTF8("▼"), wxDefaultPosition,
                     wxDefaultSize, wxBU_EXACTFIT);
    chooseCharacter_->SetMinSize(
        wxSize(std::max(chooseCharacter_->GetBestSize().x, FromDIP(28)),
               connect_->GetBestSize().y));
    // TRANSLATORS: the accessible name of the arrow beside Connect, which
    // lists the MUD's characters.
    setAccessibleLabel(chooseCharacter_, tr("Choose Character"));
    notice_ = new wxStaticText(this, wxID_ANY, "");
    notice_->Hide();

    auto *listButtons = new wxBoxSizer(wxHORIZONTAL);
    listButtons->Add(add_);
    listButtons->Add(remove_, wxSizerFlags().Border(wxLEFT, 4));
    listButtons->Add(edit_, wxSizerFlags().Border(wxLEFT, 12));
    listButtons_ = listButtons;

    auto *emptyBox = new wxBoxSizer(wxVERTICAL);
    emptyBox->AddStretchSpacer();
    emptyBox->Add(empty_, wxSizerFlags().CenterHorizontal());
    emptyBox->AddStretchSpacer();
    emptyBox_ = emptyBox;

    // Browse Directory… finds a MUD rather than acting on the list: apart,
    // on the left.
    auto *footer = new wxBoxSizer(wxHORIZONTAL);
    footer->Add(browse_, wxSizerFlags().CenterVertical());
    footer->AddStretchSpacer();
    footer->Add(newConnection_,
                wxSizerFlags().CenterVertical().Border(wxRIGHT, 8));
    footer->Add(connect_, wxSizerFlags().CenterVertical());
    footer->Add(chooseCharacter_, wxSizerFlags().CenterVertical());

    column_ = new wxBoxSizer(wxVERTICAL);
    column_->Add(icon_, wxSizerFlags().CenterHorizontal());
    column_->Add(title, wxSizerFlags().CenterHorizontal().Border(wxTOP, 8));
    column_->Add(version, wxSizerFlags().CenterHorizontal().Border(wxTOP, 2));
    column_->Add(listLabel_, wxSizerFlags().Border(wxTOP, 24));
    column_->Add(list_, wxSizerFlags(1).Expand().Border(wxTOP, 6));
    column_->Add(emptyBox_, wxSizerFlags(1).Expand().Border(wxTOP, 24));
    column_->Add(listButtons_, wxSizerFlags().Expand().Border(wxTOP, 6));
    column_->Add(footer, wxSizerFlags().Expand().Border(wxTOP, 18));
    column_->Add(notice_, wxSizerFlags().Border(wxTOP, 12));

    // The column is centred, as wide as the window allows up to kMaxWidth,
    // and as tall as the window: the list takes the height left over.
    auto *outer = new wxBoxSizer(wxVERTICAL);
    outer->Add(column_, wxSizerFlags(1).CenterHorizontal().Border(
                            wxTOP | wxBOTTOM, FromDIP(24)));
    SetSizer(outer);
    fitColumn();

    Bind(wxEVT_SIZE, [this](wxSizeEvent &event) {
      fitColumn();
      event.Skip();
    });
    // The single column spans the list.
    list_->Bind(wxEVT_SIZE, [this](wxSizeEvent &event) {
      if (wxDataViewColumn *c = list_->GetColumn(0))
        c->SetWidth(
            std::max(list_->GetClientSize().x - FromDIP(4), FromDIP(100)));
      event.Skip();
    });
    Bind(wxEVT_SYS_COLOUR_CHANGED, [this](wxSysColourChangedEvent &event) {
      applySystemColours();
      event.Skip();
    });
    list_->Bind(wxEVT_DATAVIEW_SELECTION_CHANGED, [this](wxDataViewEvent &) {
      if (reloading_)
        return;
      const config::Mud *mud = selected();
      character_             = mud ? defaultCharacter(*mud) : std::string();
      restyleRows();
      updateConnect();
    });
    list_->Bind(wxEVT_DATAVIEW_ITEM_ACTIVATED,
                [this](wxDataViewEvent &) { submit(); });
    list_->Bind(wxEVT_DATAVIEW_ITEM_CONTEXT_MENU, &WelcomePanel::onContextMenu,
                this);
    Bind(wxEVT_CHAR_HOOK, &WelcomePanel::onKey, this);
    add_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
      if (onNewConnection)
        onNewConnection();
    });
    newConnection_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
      if (onNewConnection)
        onNewConnection();
    });
    remove_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { remove(); });
    edit_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
      if (onEdit && selected())
        onEdit(selectedMudId());
    });
    browse_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
      if (onBrowseDirectory)
        onBrowseDirectory();
    });
    chooseCharacter_->Bind(wxEVT_BUTTON,
                           [this](wxCommandEvent &) { chooseCharacter(); });
    connect_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { submit(); });
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &) {
          if (onEdit && selected())
            onEdit(selectedMudId());
        },
        IdEdit);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { remove(); }, IdDelete);

    applySystemColours();
  }

  WelcomePanel::~WelcomePanel() {
    if (const config::Mud *gone = muds_.lastRemoved())
      secrets::removeAll(secrets_, *gone);
  }

  std::string WelcomePanel::selectedMudId() const {
    const config::Mud *mud = selected();
    return mud ? mud->id : std::string();
  }

  std::string WelcomePanel::selectedCharacter() const {
    const config::Mud *mud = selected();
    if (!mud || character_.empty() || !config::findCharacter(*mud, character_))
      return {};
    return character_;
  }

  void WelcomePanel::setCharacter(std::string_view name) {
    const config::Mud *mud = selected();
    if (!mud)
      return;
    const auto *c = name.empty() ? nullptr : config::findCharacter(*mud, name);
    character_    = c ? c->name : std::string();
    updateConnect();
  }

  // As wide as the window allows, between about 50 characters and
  // kMaxWidth.
  void WelcomePanel::fitColumn() {
    const int least = GetCharWidth() * 50;
    const int room  = GetClientSize().x - 2 * FromDIP(24);
    column_->SetMinSize(
        wxSize(std::max(least, std::min(room, FromDIP(kMaxWidth))), -1));
  }

  // The icon's variant and the secondary text follow the system's light or
  // dark appearance.
  void WelcomePanel::applySystemColours() {
    icon_->SetBitmap(appIconBundle(darkSystem(), kIconSize));
    empty_->SetForegroundColour(secondaryText());
    notice_->SetForegroundColour(secondaryText());
    reload();
    Refresh();
  }

  void WelcomePanel::focus() {
    if (list_->IsShown())
      list_->SetFocus();
    else
      newConnection_->SetFocus();
  }

  void WelcomePanel::reload(std::string_view selectId) {
    const config::Mud *current   = selected();
    const std::string  currentId = current ? current->id : std::string();
    const std::string  keep =
        !selectId.empty() ? std::string(selectId) : currentId;
    const std::string chosen = character_;
    // The native list may report selection changes while it is emptied and
    // filled: they are ignored until the rows are in place.
    reloading_ = true;
    rowIds_.clear();
    list_->DeleteAllItems();
    const auto order  = byRecentUse(muds_.muds());
    const auto keepAt = std::ranges::find_if(
        order, [&keep](const config::Mud *m) { return m->id == keep; });
    const int selectAt =
        keepAt == order.end() ? 0 : static_cast<int>(keepAt - order.begin());
    for (const config::Mud *mud : order) {
      wxVector<wxVariant> row;
      row.push_back(wxVariant(rowText(*mud, false)));
      list_->AppendItem(row);
      rowIds_.push_back(mud->id);
    }
    const bool any = !rowIds_.empty();
    listLabel_->Show(any);
    list_->Show(any);
    column_->Show(listButtons_, any);
    column_->Show(emptyBox_, !any);
    connect_->Show(any);
    if (any) {
      list_->SelectRow(static_cast<unsigned>(selectAt));
      list_->EnsureVisible(list_->RowToItem(selectAt));
      const config::Mud *now = selected();
      // The same MUD stays selected: so does the character chosen for it.
      if (now && now->id == currentId && keep == currentId &&
          (chosen.empty() || config::findCharacter(*now, chosen)))
        character_ = chosen;
      else
        character_ = now ? defaultCharacter(*now) : std::string();
    } else {
      character_.clear();
    }
    reloading_ = false;
    restyleRows();
    updateConnect();
  }

  // Two lines: the name in bold, then the subtitle, dimmed except on the
  // selected row, whose text the selection turns white.
  wxString WelcomePanel::rowText(const config::Mud &mud, bool chosen) const {
    const wxString sub = subtitle(mud);
    return "<b>" + escapeMarkup(fromUtf8(mud.name)) + "</b>\n" +
           (chosen ? escapeMarkup(sub) : dimMarkup(sub, secondaryText()));
  }

  void WelcomePanel::restyleRows() {
    const int         chosen = list_->GetSelectedRow();
    const std::size_t rows   = std::min<std::size_t>(
        rowIds_.size(), static_cast<std::size_t>(list_->GetItemCount()));
    for (std::size_t row = 0; row < rows; ++row)
      if (const config::Mud *mud = muds_.find(rowIds_[row]))
        list_->SetValue(
            wxVariant(rowText(*mud, static_cast<int>(row) == chosen)),
            static_cast<unsigned>(row), 0);
  }

  wxString WelcomePanel::subtitle(const config::Mud &mud) const {
    const wxString dash = wxString::FromUTF8(" — ");
    wxString       text = fromUtf8(addressText(mud));
    // The character last played, while it still exists, as it is saved.
    if (const auto *c = mud.lastCharacter.empty()
                            ? nullptr
                            : config::findCharacter(mud, mud.lastCharacter))
      text += dash + fromUtf8(c->name);
    text += dash +
            agoText(ago(mud.lastConnected, std::chrono::system_clock::now()));
    return text;
  }

  wxString WelcomePanel::agoText(const Ago &ago) const {
    switch (ago.unit) {
    case AgoUnit::Never:
      // TRANSLATORS: a saved MUD that was never connected to.
      return tr("never played");
    case AgoUnit::Today:
      // TRANSLATORS: when a saved MUD was last played.
      return tr("today");
    case AgoUnit::Yesterday:
      // TRANSLATORS: when a saved MUD was last played.
      return tr("yesterday");
    case AgoUnit::Days:
      // TRANSLATORS: when a saved MUD was last played.
      return wxString::Format(trn("%u day ago", "%u days ago", ago.count),
                              ago.count);
    case AgoUnit::Weeks:
      // TRANSLATORS: when a saved MUD was last played.
      return wxString::Format(trn("%u week ago", "%u weeks ago", ago.count),
                              ago.count);
    case AgoUnit::Months:
      // TRANSLATORS: when a saved MUD was last played.
      return wxString::Format(trn("%u month ago", "%u months ago", ago.count),
                              ago.count);
    case AgoUnit::Years:
      // TRANSLATORS: when a saved MUD was last played.
      return wxString::Format(trn("%u year ago", "%u years ago", ago.count),
                              ago.count);
    }
    return {};
  }

  const config::Mud *WelcomePanel::selected() const {
    const int row = list_->GetSelectedRow();
    if (row == wxNOT_FOUND || row >= static_cast<int>(rowIds_.size()))
      return nullptr;
    return muds_.find(rowIds_[static_cast<std::size_t>(row)]);
  }

  void WelcomePanel::select(int row) {
    if (row < 0 || row >= static_cast<int>(rowIds_.size()))
      return;
    // Selecting from code sends no event: the rows and Connect follow here.
    list_->SelectRow(static_cast<unsigned>(row));
    list_->EnsureVisible(list_->RowToItem(row));
    const config::Mud *mud = selected();
    character_             = mud ? defaultCharacter(*mud) : std::string();
    restyleRows();
    updateConnect();
  }

  void WelcomePanel::updateConnect() {
    const config::Mud *mud   = selected();
    const bool         cast  = mud && !mud->characters.empty();
    const std::string  as    = selectedCharacter();
    wxString           label = tr("Connect");
    if (cast && !as.empty())
      // TRANSLATORS: the Connect button for a MUD with saved characters; %s
      // is the character it logs in as.
      label = wxString::Format(tr("Connect as %s"), fromUtf8(as));
    connect_->SetLabel(wxControl::EscapeMnemonics(label));
    setAccessibleLabel(connect_, label);
    connect_->Enable(mud != nullptr);
    chooseCharacter_->Show(cast);
    remove_->Enable(mud != nullptr);
    edit_->Enable(mud != nullptr);
    Layout();
  }

  // The selected MUD's characters, the one Connect uses checked, then "No
  // character". Choosing one changes Connect; it does not connect.
  void WelcomePanel::chooseCharacter() {
    const config::Mud *mud = selected();
    if (!mud || mud->characters.empty())
      return;
    const std::string current = selectedCharacter();
    wxMenu            menu;
    for (std::size_t i = 0; i < mud->characters.size(); ++i) {
      const auto &c    = mud->characters[i];
      wxMenuItem *item = menu.AppendCheckItem(IdCharacter + static_cast<int>(i),
                                              menuLabel(fromUtf8(c.name)));
      item->Check(c.name == current);
    }
    menu.AppendSeparator();
    // TRANSLATORS: in the menu beside Connect: connect without logging in as
    // any of the saved characters.
    menu.AppendCheckItem(IdNoCharacter, tr("No character"))
        ->Check(current.empty());
    const wxPoint below = chooseCharacter_->GetPosition() +
                          wxPoint(0, chooseCharacter_->GetSize().y);
    const int     id    = GetPopupMenuSelectionFromUser(menu, below);
    // The MUD may have gone while the menu was open.
    mud = selected();
    if (!mud)
      return;
    if (id == IdNoCharacter)
      character_.clear();
    else if (id >= IdCharacter &&
             id < IdCharacter + static_cast<int>(mud->characters.size()))
      character_ =
          mud->characters[static_cast<std::size_t>(id - IdCharacter)].name;
    else
      return;
    updateConnect();
  }

  void WelcomePanel::submit() {
    const config::Mud *mud = selected();
    if (!mud)
      return;
    ConnectRequest request;
    request.options.host        = mud->host;
    request.options.port        = mud->port;
    request.options.encoding    = mud->encoding;
    request.options.transport   = mud->transport;
    request.options.path        = mud->path;
    request.options.subprotocol = mud->subprotocol;
    request.mudId               = mud->id;
    request.name                = mud->name;
    request.character           = selectedCharacter();
    request.preset              = mud->preset;
    if (onConnect)
      onConnect(request);
  }

  void WelcomePanel::remove() {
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

  bool WelcomePanel::undoDelete() {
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

  void WelcomePanel::showNotice(const wxString &text) {
    notice_->SetLabel(text);
    notice_->Show();
    Layout();
    announce(this, text);
  }

  void WelcomePanel::onKey(wxKeyEvent &event) {
    if (event.GetKeyCode() == WXK_ESCAPE &&
        event.GetModifiers() == wxMOD_NONE && onCancel && onCancel())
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
      case WXK_BACK:  // the Delete key on a Mac keyboard
      case WXK_DELETE:
        remove();
        return;
      default:
        break;
      }
    }
    event.Skip();
  }

  void WelcomePanel::onContextMenu(wxDataViewEvent &event) {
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
