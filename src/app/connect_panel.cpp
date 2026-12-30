#include "app/connect_panel.hpp"

#include <algorithm>

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/dataview.h>
#include <wx/menu.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include "app/platform.hpp"
#include "app/text.hpp"
#include "app/theme.hpp"
#include "core/encoding/encoding.hpp"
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

  ConnectPanel::ConnectPanel(wxWindow *parent, config::MudLibrary &muds)
      : wxPanel(parent), muds_(muds) {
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
    // Builds without TLS have nothing to choose.
    wxStaticText *transportLabel = nullptr;
    transport_                   = nullptr;
    if (tlsAvailable()) {
      transportLabel = new wxStaticText(this, wxID_ANY, tr("Connection"));
      transport_     = new wxChoice(this, wxID_ANY);
      transport_->Append(tr("Telnet"));
      // TRANSLATORS: a connection type: telnet inside an encrypted TLS
      // connection.
      transport_->Append(tr("Telnet over TLS"));
      transport_->SetSelection(0);
      setAccessibleLabel(transport_, tr("Connection"));
    }
    auto *encodingLabel = new wxStaticText(this, wxID_ANY, tr("Encoding"));
    encoding_ = new wxChoice(this, wxID_ANY);
    setAccessibleLabel(encoding_, tr("Encoding"));
    for (const auto &info : encoding::encodings())
      encoding_->Append(fromUtf8(info.displayName));
    encoding_->SetSelection(0);
    labels_ = {listLabel_, nameLabel, hostLabel, portLabel, encodingLabel};
    if (transportLabel)
      labels_.push_back(transportLabel);

    error_ = new wxStaticText(this, wxID_ANY, "");
    error_->Hide();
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
    if (transport_) {
      portRow->Add(transportLabel,
                   wxSizerFlags().CenterVertical().Border(wxLEFT, FromDIP(18)));
      portRow->Add(transport_,
                   wxSizerFlags().CenterVertical().Border(wxLEFT, 12));
    }
    grid->Add(portRow);
    grid->Add(encodingLabel, wxSizerFlags().CenterVertical().Right());
    grid->Add(encoding_, wxSizerFlags().Expand());

    auto *buttons = new wxBoxSizer(wxHORIZONTAL);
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
    for (wxTextCtrl *text : {name_, host_, port_}) {
      text->Bind(wxEVT_TEXT, [this](wxCommandEvent &) { updateButtons(); });
      text->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent &) { submit(); });
    }
    encoding_->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) { updateButtons(); });
    if (transport_)
      transport_->Bind(wxEVT_CHOICE,
                       [this](wxCommandEvent &) { transportChosen(); });
    connect_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { submit(); });
    save_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { save(); });
    saveAsNew_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { saveAsNew(); });
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { editSelected(); }, IdEdit);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { remove(); }, IdDelete);

    reload();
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
      encoding_->SetSelection(encodingIndex(last->encoding));
    } else {
      encoding_->SetSelection(encodingIndex(settings.defaultEncoding));
    }
    updateButtons();
  }

  wxString ConnectPanel::whereText(const config::Mud &mud) const {
    wxString where = wxString::Format("%s:%u", fromUtf8(mud.host),
                                      static_cast<unsigned>(mud.port));
    if (mud.transport == TransportKind::Tls)
      where += wxString::FromUTF8(" · TLS");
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
    encoding_->SetSelection(encodingIndex(f.encoding));
    clearErrors();
    updateButtons();
  }

  TransportKind ConnectPanel::transport() const {
    return transport_ && transport_->GetSelection() == 1
               ? TransportKind::Tls
               : TransportKind::Telnet;
  }

  // Shows `kind` without touching the port, as when a MUD is filled in.
  // Without TLS in the build a TLS MUD still says so: connecting reports
  // that it cannot be done.
  void ConnectPanel::setTransport(TransportKind kind) {
    shownTransport_ = kind;
    if (transport_)
      transport_->SetSelection(kind == TransportKind::Tls ? 1 : 0);
    port_->SetHint(std::to_string(defaultPort(kind)));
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

  FormFields ConnectPanel::fields() const {
    FormFields f;
    f.name         = name_->GetValue().utf8_string();
    f.host         = host_->GetValue().utf8_string();
    f.port         = port_->GetValue().utf8_string();
    f.transport    = transport_ ? transport() : shownTransport_;
    const int item = encoding_->GetSelection();
    if (item != wxNOT_FOUND)
      f.encoding = std::string(encoding::encodings()[static_cast<std::size_t>(item)].id);
    return f;
  }

  void ConnectPanel::updateButtons() {
    const config::Mud *mud = selected();
    const FormFields   f   = fields();
    save_->Enable(mud && differs(f, *mud));
    saveAsNew_->Enable(!trimAscii(f.name).empty());
  }

  void ConnectPanel::submit() {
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
        mud->transport == options->transport) {
      request.mudId = mud->id;
      request.name  = mud->name;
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
    auto mud = mudFrom(fields());
    if (!mud) {
      showFormError(mud.error());
      return;
    }
    mud->id     = current->id;
    mud->preset = current->preset;
    mud->notes  = current->notes;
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
    if (!muds_.remove(mud->id)) {
      showNotice(wxString::Format(tr("Could not delete %s."), name));
      return;
    }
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
    const wxString name = fromUtf8(gone->name);
    const auto     id   = muds_.undoRemove();
    if (!id) {
      showNotice(wxString::Format(tr("Could not restore %s."), name));
      return false;
    }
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
