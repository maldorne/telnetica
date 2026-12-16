#include "app/command_palette.hpp"

#include <algorithm>

#include <wx/dataview.h>
#include <wx/dc.h>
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

    // The shortcut column: right-aligned and centred in the row like the
    // titles beside it (AppKit draws markup cells at the top of the row),
    // dimmed except on the selected row, where it takes the text colour.
    class ShortcutRenderer : public wxDataViewCustomRenderer {
    public:
      ShortcutRenderer(const wxColour &dim, const wxColour &text)
          : wxDataViewCustomRenderer("string", wxDATAVIEW_CELL_INERT,
                                     wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL),
            dim_(dim), textColour_(text) {}

      bool SetValue(const wxVariant &value) override {
        text_ = value.GetString();
        return true;
      }
      bool GetValue(wxVariant &value) const override {
        value = text_;
        return true;
      }
      wxSize GetSize() const override {
        return GetTextExtent(text_);
      }
      bool Render(wxRect rect, wxDC *dc, int state) override {
        wxDCTextColourChanger colour(*dc);
        const wxColour &c = (state & wxDATAVIEW_CELL_SELECTED) ? textColour_ : dim_;
        if (c.IsOk())
          colour.Set(c);
        RenderText(text_, 0, rect, dc, state);
        return true;
      }

    private:
      const wxColour &dim_;
      const wxColour &textColour_;
      wxString        text_;
    };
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
    list_->AppendColumn(new wxDataViewColumn(wxString(), new ShortcutRenderer(dim_, fieldText_), 1,
                                             FromDIP(120), wxALIGN_RIGHT),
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
    list_->Refresh();
    Refresh();
  }

  void CommandPalette::styleField(bool editing) {
    styleBareTextField(field_, fieldBackground_, fieldText_, fieldCaret_, editing);
  }

  void CommandPalette::type(const wxString &text) {
    field_->SetValue(text);  // sends wxEVT_TEXT, which filters
    field_->SetInsertionPointEnd();
  }

  void CommandPalette::filter() {
    shown_ = filterPalette(titles_, field_->GetValue().utf8_string());
    list_->DeleteAllItems();
    for (const std::size_t i : shown_) {
      wxVector<wxVariant> row;
      row.push_back(wxVariant(commands_[i].title));
      row.push_back(wxVariant(commands_[i].shortcut));
      list_->AppendItem(row);
    }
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
    list_->SelectRow(static_cast<unsigned>(row));
    list_->EnsureVisible(list_->RowToItem(row));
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
