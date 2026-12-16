#include "app/command_palette.hpp"

#include <algorithm>

#include <wx/dataview.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include "app/platform.hpp"
#include "app/text.hpp"
#include "app/theme.hpp"
#include "core/model/palette.hpp"

namespace telnetica::app {

  namespace {
    constexpr int kWidth       = 560;  // DIP
    constexpr int kRowHeight   = 28;   // DIP
    constexpr int kVisibleRows = 8;
    constexpr int kFadeMs      = 120;

    // Plain text for a markup cell: drawn in the row's own text colour.
    wxString plainMarkup(const wxString &text) {
      wxString escaped = text;
      escaped.Replace("&", "&amp;");
      escaped.Replace("<", "&lt;");
      escaped.Replace(">", "&gt;");
      return escaped;
    }
  }  // namespace

  CommandPalette::CommandPalette(wxWindow *parent, std::vector<PaletteCommand> commands)
      : wxFrame(parent, wxID_ANY, tr("Command Palette"), wxDefaultPosition,
                wxDefaultSize, wxCAPTION | wxFRAME_FLOAT_ON_PARENT | wxFRAME_NO_TASKBAR),
        commands_(std::move(commands)) {
    makeFloatingPanel(this);
    for (const auto &c : commands_)
      titles_.push_back(c.title.utf8_string());

    panel_ = new wxPanel(this);
    field_ = new wxTextCtrl(panel_, wxID_ANY, "", wxDefaultPosition,
                            wxDefaultSize, wxTE_PROCESS_ENTER);
    field_->SetFont(field_->GetFont().Scaled(1.25f));
    field_->SetHint(tr("Type a command"));
    setAccessibleLabel(field_, tr("Command palette"));
    // Bare text on the panel, like the command line: no bezel, no blue ring.
    field_->Bind(wxEVT_SET_FOCUS, [this](wxFocusEvent &event) {
      CallAfter([this] { styleField(field_->HasFocus()); });
      event.Skip();
    });
    field_->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent &event) {
      styleField(false);
      event.Skip();
    });

    list_ = new wxDataViewListCtrl(panel_, wxID_ANY, wxDefaultPosition,
                                   wxDefaultSize, wxDV_NO_HEADER | wxDV_SINGLE);
    list_->AppendTextColumn(wxString(), wxDATAVIEW_CELL_INERT, FromDIP(kWidth - 170));
    auto *keys = new wxDataViewTextRenderer("string", wxDATAVIEW_CELL_INERT, wxALIGN_RIGHT);
    keys->EnableMarkup();
    list_->AppendColumn(new wxDataViewColumn(wxString(), keys, 1, FromDIP(120), wxALIGN_RIGHT),
                        "string");
    list_->SetRowHeight(FromDIP(kRowHeight));
    setAccessibleLabel(list_, tr("Commands"));

    empty_ = new wxStaticText(panel_, wxID_ANY, tr("No matches"));
    dim_   = secondaryText();  // until a preset is applied
    empty_->SetForegroundColour(dim_);
    empty_->Hide();

    auto *sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(field_, wxSizerFlags().Expand().Border(wxALL, 12));
    sizer->Add(list_, wxSizerFlags().Expand().Border(wxLEFT | wxRIGHT | wxBOTTOM, 8));
    sizer->Add(empty_, wxSizerFlags().Border(wxLEFT | wxRIGHT | wxBOTTOM, 14));
    panel_->SetSizer(sizer);
    auto *outer = new wxBoxSizer(wxVERTICAL);
    outer->Add(panel_, wxSizerFlags(1).Expand());
    SetSizer(outer);

    field_->Bind(wxEVT_TEXT, [this](wxCommandEvent &) { filter(); });
    field_->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent &) { run(); });
    field_->Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent &e) {
      switch (e.GetKeyCode()) {
      case WXK_UP:
        move(-1);
        return;
      case WXK_DOWN:
        move(1);
        return;
      default:
        e.Skip();
      }
    });
    list_->Bind(wxEVT_DATAVIEW_ITEM_ACTIVATED, [this](wxDataViewEvent &) { run(); });
    list_->Bind(wxEVT_DATAVIEW_SELECTION_CHANGED, [this](wxDataViewEvent &) { showShortcuts(); });
    Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent &e) {
      if (e.GetKeyCode() == WXK_ESCAPE) {
        dismiss(true);
        return;
      }
      e.Skip();
    });
    Bind(wxEVT_ACTIVATE, [this](wxActivateEvent &e) {
      if (!e.GetActive())
        CallAfter([this] { dismiss(false); });
      e.Skip();
    });
    Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent &) { dismiss(true); });

    filter();
  }

  void CommandPalette::popup() {
    const wxRect parent = GetParent()->GetScreenRect();
    const int    width  = FromDIP(kWidth);
    SetSize(wxSize(width, GetBestSize().GetHeight()));
    SetPosition(wxPoint(parent.GetLeft() + (parent.GetWidth() - width) / 2,
                        parent.GetTop() + parent.GetHeight() / 5));
    showFadingIn(this, kFadeMs);
    field_->SetFocus();
    filter();  // now on screen, so the count is spoken
  }

  // The panel sits on the preset's background like the main window; its
  // native field and list follow the window's appearance, which follows the
  // preset's darkness, and the dimmed text keeps the preset's contrast.
  void CommandPalette::applyTheme(const Theme &theme) {
    setDarkAppearance(this, theme.dark);
    SetBackgroundColour(theme.background);
    panel_->SetBackgroundColour(theme.background);
    list_->SetBackgroundColour(theme.background);
    fieldBackground_ = theme.background;
    fieldText_       = theme.foreground;
    fieldCaret_      = theme.cursor;
    styleField(field_->HasFocus());
    dim_ = theme.readableOn(theme.muted, theme.background);
    empty_->SetForegroundColour(dim_);
    showShortcuts();
    list_->Refresh();
    Refresh();
  }

  void CommandPalette::styleField(bool editing) {
    styleBareTextField(field_, fieldBackground_, fieldText_, fieldCaret_, editing);
  }

  void CommandPalette::filter() {
    // Clearing the list reloads the table, and AppKit reports the lost
    // selection while the rows no longer match shown_: ignore it until the
    // rows are rebuilt.
    rebuilding_ = true;
    shown_ = filterPalette(titles_, field_->GetValue().utf8_string());
    list_->DeleteAllItems();
    for (const std::size_t i : shown_) {
      wxVector<wxVariant> row;
      row.push_back(wxVariant(commands_[i].title));
      row.push_back(wxVariant(dimMarkup(commands_[i].shortcut, dim_)));
      list_->AppendItem(row);
    }
    rebuilding_ = false;
    const bool none = shown_.empty();
    list_->Show(!none);
    empty_->Show(none);
    if (!none)
      select(0);
    const int rows = std::min<int>(static_cast<int>(shown_.size()), kVisibleRows);
    list_->SetMinSize(wxSize(-1, rows * FromDIP(kRowHeight) + FromDIP(4)));
    Layout();
    if (IsShown()) {
      SetSize(wxSize(GetSize().GetWidth(), GetBestSize().GetHeight()));
      announce(field_, none ? tr("No matches")
                            : wxString::Format(trn("%u command", "%u commands",
                                                   static_cast<unsigned>(shown_.size())),
                                               static_cast<unsigned>(shown_.size())) +
                                  ". " + spokenRow(0));
    }
  }

  void CommandPalette::move(int delta) {
    if (shown_.empty())
      return;
    const int last = static_cast<int>(shown_.size()) - 1;
    const int row  = std::clamp(list_->GetSelectedRow() + delta, 0, last);
    select(row);
    announce(field_, spokenRow(row));
  }

  // "Disconnect, Command Shift D": what the row says, read aloud.
  wxString CommandPalette::spokenRow(int row) const {
    const PaletteCommand &c = commands_[shown_[static_cast<std::size_t>(row)]];
    return c.spokenShortcut.empty() ? c.title : c.title + ", " + c.spokenShortcut;
  }

  void CommandPalette::select(int row) {
    // Selecting from code sends no event, so the shortcuts are redrawn here.
    list_->SelectRow(static_cast<unsigned>(row));
    list_->EnsureVisible(list_->RowToItem(row));
    showShortcuts();
  }

  // Dimmed on the panel's background; on the selected row in the row's own
  // text colour, since the dimmed colour is not readable on the highlight.
  void CommandPalette::showShortcuts() {
    if (rebuilding_)
      return;
    const int         selected = list_->GetSelectedRow();
    const std::size_t rows     = std::min<std::size_t>(shown_.size(), list_->GetItemCount());
    for (std::size_t row = 0; row < rows; ++row) {
      const wxString &shortcut = commands_[shown_[row]].shortcut;
      const wxString  text     = static_cast<int>(row) == selected ? plainMarkup(shortcut)
                                                                    : dimMarkup(shortcut, dim_);
      list_->SetValue(wxVariant(text), static_cast<unsigned>(row), 1);
    }
  }

  void CommandPalette::run() {
    const int row = list_->GetSelectedRow();
    if (row == wxNOT_FOUND || row >= static_cast<int>(shown_.size()))
      return;
    auto command = commands_[shown_[static_cast<std::size_t>(row)]].run;
    dismiss(true);
    if (command)
      command();
  }

  void CommandPalette::dismiss(bool restoreFocus) {
    if (closing_)
      return;
    closing_ = true;
    Hide();
    if (onClosed)
      onClosed(restoreFocus);
    Destroy();
  }

}  // namespace telnetica::app
