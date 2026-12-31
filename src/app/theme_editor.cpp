#include "app/theme_editor.hpp"

#include <utility>

#include <wx/artprov.h>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/clrpicker.h>
#include <wx/radiobut.h>
#include <wx/sizer.h>
#include <wx/statbmp.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/windowptr.h>

#include "app/output_view.hpp"
#include "app/platform.hpp"
#include "app/sheets.hpp"
#include "app/text.hpp"
#include "app/theme.hpp"
#include "core/text/ansi.hpp"
#include "core/text/fold.hpp"
#include "core/text/line_builder.hpp"

namespace telnetica::app {

  namespace {

    wxColour wx(config::Rgb c) {
      return wxColour(c.r, c.g, c.b);
    }

    config::Rgb rgbOf(const wxColour &c) {
      return {c.Red(), c.Green(), c.Blue()};
    }

    // The column headings of the ANSI rows.
    wxString ansiColumn(std::size_t i) {
      switch (i % 8) {
      case 0:
        return tr("Black");
      case 1:
        return tr("Red");
      case 2:
        return tr("Green");
      case 3:
        return tr("Yellow");
      case 4:
        return tr("Blue");
      case 5:
        return tr("Magenta");
      case 6:
        return tr("Cyan");
      default:
        return tr("White");
      }
    }

    // The full name of an ANSI colour, for screen readers.
    wxString ansiName(std::size_t i) {
      if (i < 8)
        return ansiColumn(i);
      switch (i) {
      case 8:
        return tr("Bright black");
      case 9:
        return tr("Bright red");
      case 10:
        return tr("Bright green");
      case 11:
        return tr("Bright yellow");
      case 12:
        return tr("Bright blue");
      case 13:
        return tr("Bright magenta");
      case 14:
        return tr("Bright cyan");
      default:
        return tr("Bright white");
      }
    }

    wxString ratioText(double ratio) {
      return wxString::Format("%.1f:1", ratio);
    }

    wxStaticText *small(wxWindow *parent, const wxString &text) {
      auto *label = new wxStaticText(parent, wxID_ANY, text);
      label->SetFont(label->GetFont().Smaller());
      return label;
    }

  }  // namespace

  std::vector<StyledLine> themeSampleLines() {
    LineBuilder lines;
    AnsiParser  ansi;
    ansi.feed(
        "\x1b[1;37mThe Old Lighthouse\x1b[0m\r\n"
        "Waves break on the \x1b[36mrocks\x1b[0m below. A \x1b[33mbrass "
        "lamp\x1b[0m"
        " hangs from a hook.\r\n"
        "\x1b[31mA gull\x1b[0m screeches. \x1b[35mMagic\x1b[0m hums in the"
        " \x1b[34mwater\x1b[0m. Exits: \x1b[32mnorth\x1b[0m, "
        "\x1b[32mdown\x1b[0m.\r\n"
        "\x1b[90mgrey \x1b[91mred \x1b[92mgreen \x1b[93myellow \x1b[94mblue"
        " \x1b[95mmagenta \x1b[96mcyan \x1b[97mwhite\x1b[0m\r\n"
        "HP 100/100 > ",
        lines);
    lines.endPrompt();
    lines.echo("look");
    return lines.takeLines();
  }

  ThemeEditor::ThemeEditor(wxWindow *parent, config::ThemeLibrary &themes,
                           config::UserTheme theme, const wxFont &font,
                           bool increasedContrast)
      : wxDialog(parent, wxID_ANY,
                 theme.id.empty() ? tr("New Theme") : tr("Edit Theme")),
        themes_(themes), theme_(std::move(theme)), font_(font) {
    auto *heading = new wxStaticText(this, wxID_ANY, GetTitle());
    heading->SetFont(heading->GetFont().Bold());

    // Name and base.
    auto *nameLabel = new wxStaticText(this, wxID_ANY, tr("Name"));
    name_ = new wxTextCtrl(this, wxID_ANY, fromUtf8(theme_.name),
                           wxDefaultPosition, wxSize(FromDIP(240), -1));
    setAccessibleLabel(name_, tr("Name"));
    // TRANSLATORS: whether a theme is dark or light; it sets the window's
    // own appearance with it.
    auto *baseLabel = new wxStaticText(this, wxID_ANY, tr("Base"));
    dark_  = new wxRadioButton(this, wxID_ANY, tr("Dark"), wxDefaultPosition,
                               wxDefaultSize, wxRB_GROUP);
    light_ = new wxRadioButton(this, wxID_ANY, tr("Light"));
    setAccessibleLabel(dark_, tr("Dark base"));
    setAccessibleLabel(light_, tr("Light base"));
    (theme_.dark ? dark_ : light_)->SetValue(true);

    const auto makeWell = [this](Well &well, config::Rgb colour,
                                 const wxString &name) {
      well.name   = name;
      well.picker = new wxColourPickerCtrl(this, wxID_ANY, wx(colour));
      setAccessibleLabel(well.picker->GetPickerCtrl(), name);
      well.picker->GetPickerCtrl()->SetToolTip(name);
    };
    makeWell(background_, theme_.background, tr("Background"));
    makeWell(foreground_, theme_.foreground, tr("Foreground"));
    makeWell(accent_, theme_.accent, tr("Accent"));
    makeWell(selection_, theme_.selection, tr("Selection"));
    for (std::size_t i = 0; i < ansi_.size(); ++i)
      makeWell(ansi_[i], theme_.ansi[i], ansiName(i));

    // The four roles: label, well, and the foreground's contrast.
    auto      *roles     = new wxFlexGridSizer(4, wxSize(10, 8));
    const auto roleLabel = [this](const wxString &text) {
      return new wxStaticText(this, wxID_ANY, text);
    };
    roles->Add(roleLabel(tr("Background")),
               wxSizerFlags().CenterVertical().Right());
    roles->Add(background_.picker, wxSizerFlags().CenterVertical());
    roles->Add(roleLabel(tr("Foreground")),
               wxSizerFlags().CenterVertical().Right().Border(wxLEFT, 18));
    auto *fgCell = new wxBoxSizer(wxHORIZONTAL);
    fgCell->Add(foreground_.picker, wxSizerFlags().CenterVertical());
    fgCell->Add(ratioCell(foreground_),
                wxSizerFlags().CenterVertical().Border(wxLEFT, 8));
    roles->Add(fgCell, wxSizerFlags().CenterVertical());
    roles->Add(roleLabel(tr("Accent")),
               wxSizerFlags().CenterVertical().Right());
    roles->Add(accent_.picker, wxSizerFlags().CenterVertical());
    roles->Add(roleLabel(tr("Selection")),
               wxSizerFlags().CenterVertical().Right().Border(wxLEFT, 18));
    roles->Add(selection_.picker, wxSizerFlags().CenterVertical());

    // The ANSI colours: a heading row, then Normal and Bright, each well
    // with its contrast under it.
    auto *ansiGrid = new wxFlexGridSizer(9, wxSize(6, 4));
    ansiGrid->AddSpacer(0);
    for (std::size_t i = 0; i < 8; ++i)
      ansiGrid->Add(small(this, ansiColumn(i)),
                    wxSizerFlags().CenterHorizontal());
    for (std::size_t row = 0; row < 2; ++row) {
      // TRANSLATORS: the row of the eight normal ANSI colours, then the
      // row of their bright variants.
      ansiGrid->Add(new wxStaticText(this, wxID_ANY,
                                     row == 0 ? tr("Normal") : tr("Bright")),
                    wxSizerFlags().CenterVertical().Right().Border(wxRIGHT, 4));
      for (std::size_t i = 0; i < 8; ++i) {
        Well &well = ansi_[row * 8 + i];
        auto *cell = new wxBoxSizer(wxVERTICAL);
        cell->Add(well.picker, wxSizerFlags().CenterHorizontal());
        cell->Add(ratioCell(well),
                  wxSizerFlags().CenterHorizontal().Border(wxTOP, 2));
        ansiGrid->Add(cell, wxSizerFlags().Expand().Border(wxBOTTOM, 4));
      }
    }
    auto *ansiHeading = new wxStaticText(this, wxID_ANY, tr("ANSI colours"));

    bold_ =
        new wxCheckBox(this, wxID_ANY, tr("Draw bold text in bright colours"));
    bold_->SetValue(theme_.boldAsBright);
    setAccessibleLabel(bold_, tr("Draw bold text in bright colours"));

    summaryFlag_ = new wxStaticBitmap(
        this, wxID_ANY,
        wxArtProvider::GetBitmapBundle(wxART_WARNING, wxART_MENU));
    summary_ = new wxStaticText(this, wxID_ANY, "");

    auto *grid = new wxFlexGridSizer(2, wxSize(12, 10));
    grid->Add(nameLabel, wxSizerFlags().CenterVertical().Right());
    grid->Add(name_, wxSizerFlags());
    grid->Add(baseLabel, wxSizerFlags().CenterVertical().Right());
    auto *baseRow = new wxBoxSizer(wxHORIZONTAL);
    baseRow->Add(dark_, wxSizerFlags().CenterVertical());
    baseRow->Add(light_, wxSizerFlags().CenterVertical().Border(wxLEFT, 14));
    grid->Add(baseRow);
    grid->Add(new wxStaticText(this, wxID_ANY, tr("Colours")),
              wxSizerFlags().Top().Right().Border(wxTOP, 4));
    grid->Add(roles);
    grid->Add(ansiHeading, wxSizerFlags().Top().Right().Border(wxTOP, 18));
    grid->Add(ansiGrid, wxSizerFlags());
    grid->AddSpacer(0);
    grid->Add(bold_);

    auto *summaryRow = new wxBoxSizer(wxHORIZONTAL);
    summaryRow->Add(summaryFlag_,
                    wxSizerFlags().CenterVertical().Border(wxRIGHT, 6));
    summaryRow->Add(summary_, wxSizerFlags(1).CenterVertical());

    Theme start = themeFrom(config::presetOf(theme_));
    preview_    = new OutputView(this, start, font_, tr("Preview"));
    preview_->SetMinSize(FromDIP(wxSize(560, 150)));
    preview_->setAnnounce(false);  // sample text, never read aloud as news
    preview_->appendLines(themeSampleLines());
    preview_->appendSystem(tr("Connected."));

    error_ = new wxStaticText(this, wxID_ANY, "");
    error_->Hide();

    auto *buttons    = new wxStdDialogButtonSizer;
    auto *saveButton = new wxButton(this, wxID_OK, tr("Save"));
    saveButton->SetDefault();
    buttons->SetAffirmativeButton(saveButton);
    buttons->SetCancelButton(new wxButton(this, wxID_CANCEL, tr("Cancel")));
    buttons->Realize();

    auto *outer = new wxBoxSizer(wxVERTICAL);
    outer->Add(heading, wxSizerFlags().Border(wxLEFT | wxRIGHT | wxTOP, 20));
    outer->Add(grid, wxSizerFlags().Border(wxLEFT | wxRIGHT | wxTOP, 20));
    outer->Add(summaryRow,
               wxSizerFlags().Expand().Border(wxLEFT | wxRIGHT | wxTOP, 20));
    if (increasedContrast)
      outer->Add(
          small(this,
                tr("Increase contrast is on: where a colour is too faint, "
                   "Telnetica draws it stronger than shown here")),
          wxSizerFlags().Border(wxLEFT | wxRIGHT | wxTOP, 20));
    outer->Add(preview_,
               wxSizerFlags(1).Expand().Border(wxLEFT | wxRIGHT | wxTOP, 20));
    outer->Add(error_, wxSizerFlags().Border(wxLEFT | wxRIGHT | wxTOP, 20));
    outer->Add(buttons, wxSizerFlags().Expand().Border(wxALL, 20));
    SetSizerAndFit(outer);

    const auto changed = [this](wxEvent &) {
      read();
      refresh();
    };
    for (Well *well : {&background_, &foreground_, &accent_, &selection_}) {
      well->picker->Bind(wxEVT_COLOURPICKER_CHANGED, changed);
      well->picker->Bind(wxEVT_COLOURPICKER_CURRENT_CHANGED, changed);
    }
    for (auto &well : ansi_) {
      well.picker->Bind(wxEVT_COLOURPICKER_CHANGED, changed);
      well.picker->Bind(wxEVT_COLOURPICKER_CURRENT_CHANGED, changed);
    }
    dark_->Bind(wxEVT_RADIOBUTTON, changed);
    light_->Bind(wxEVT_RADIOBUTTON, changed);
    bold_->Bind(wxEVT_CHECKBOX, changed);
    saveButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { save(); });

    refresh();
    ready_ = true;
    name_->SetFocus();
    name_->SelectAll();
  }

  wxSizer *ThemeEditor::ratioCell(Well &well) {
    well.flag = new wxStaticBitmap(
        this, wxID_ANY,
        wxArtProvider::GetBitmapBundle(wxART_WARNING, wxART_MENU));
    well.ratio = small(this, ratioText(21.0));
    auto *row  = new wxBoxSizer(wxHORIZONTAL);
    row->Add(well.flag, wxSizerFlags()
                            .CenterVertical()
                            .Border(wxRIGHT, 2)
                            .ReserveSpaceEvenIfHidden());
    row->Add(well.ratio, wxSizerFlags().CenterVertical());
    return row;
  }

  void ThemeEditor::read() {
    theme_.dark       = dark_->GetValue();
    theme_.background = rgbOf(background_.picker->GetColour());
    theme_.foreground = rgbOf(foreground_.picker->GetColour());
    theme_.accent     = rgbOf(accent_.picker->GetColour());
    theme_.selection  = rgbOf(selection_.picker->GetColour());
    for (std::size_t i = 0; i < ansi_.size(); ++i)
      theme_.ansi[i] = rgbOf(ansi_[i].picker->GetColour());
    theme_.boldAsBright = bold_->GetValue();
  }

  void ThemeEditor::showCheck(Well &well, const config::ContrastCheck &check) {
    const wxString ratio = ratioText(check.ratio);
    well.ratio->SetLabel(ratio);
    well.flag->Show(check.low);
    const wxString spoken = wxString::Format("%.1f", check.ratio);
    wxString       label;
    if (check.low)
      // TRANSLATORS: a colour well's name for screen readers, e.g. "Red,
      // contrast 3.2 to 1, low contrast".
      label = wxString::Format(tr("%s, contrast %s to 1, low contrast"),
                               well.name, spoken);
    else if (check.exempt)
      // TRANSLATORS: ANSI black on a dark theme, which games use as a
      // background, so its low contrast is not flagged.
      label = wxString::Format(tr("%s, contrast %s to 1, used as a background"),
                               well.name, spoken);
    else
      label = wxString::Format(tr("%s, contrast %s to 1"), well.name, spoken);
    setAccessibleLabel(well.picker->GetPickerCtrl(), label);
    well.picker->GetPickerCtrl()->SetToolTip(label);
  }

  void ThemeEditor::refresh() {
    wxString   low;
    const auto note = [&low](const Well                  &well,
                             const config::ContrastCheck &check) {
      if (check.low)
        low += (low.empty() ? "" : ", ") + well.name;
    };
    const auto fg = config::checkForeground(theme_);
    showCheck(foreground_, fg);
    note(foreground_, fg);
    for (std::size_t i = 0; i < ansi_.size(); ++i) {
      const auto check = config::checkAnsi(theme_, i);
      showCheck(ansi_[i], check);
      note(ansi_[i], check);
    }
    summaryFlag_->Show(!low.empty());
    const wxString text =
        low.empty()
            ? tr("Every text colour reaches 4.5:1 against the background")
            // TRANSLATORS: %s lists colour names, e.g. "Red, Bright black".
            : wxString::Format(tr("Under 4.5:1 against the background, hard to "
                                  "read: %s"),
                               low);
    if (text != summary_->GetLabel()) {
      summary_->SetLabel(text);
      summary_->Wrap(FromDIP(560));
      if (ready_)
        announce(this, text);
    }
    preview_->setAppearance(themeFrom(config::presetOf(theme_)), font_);
    Layout();
  }

  void ThemeEditor::fail(const wxString &message) {
    error_->SetLabel(message);
    error_->Show();
    Layout();
    Fit();
    name_->SetFocus();
    name_->SelectAll();
    announce(this, message);
  }

  void ThemeEditor::save() {
    read();
    theme_.name = std::string(trimAscii(name_->GetValue().utf8_string()));
    if (theme_.name.empty()) {
      fail(tr("Enter a name for the theme."));
      return;
    }
    // The built-ins' names in the interface language are taken too.
    const std::string key   = foldForSearch(theme_.name);
    bool              taken = themes_.nameTaken(theme_.name, theme_.id);
    for (const auto &p : config::themePresets())
      if (foldForSearch(presetDisplayName(p.id).utf8_string()) == key)
        taken = true;
    if (taken) {
      fail(wxString::Format(tr("There is already a theme called %s."),
                            fromUtf8(theme_.name)));
      return;
    }
    if (theme_.id.empty()) {
      const auto id = themes_.add(theme_);
      if (!id) {
        fail(tr("Could not save the theme."));
        return;
      }
      savedId_ = *id;
    } else {
      if (!themes_.update(theme_)) {
        fail(tr("Could not save the theme."));
        return;
      }
      savedId_ = theme_.id;
    }
    EndModal(wxID_OK);
  }

  void editTheme(wxWindow *parent, config::ThemeLibrary &themes,
                 config::UserTheme theme, const wxFont &font,
                 bool                                       increasedContrast,
                 std::function<void(const std::string &id)> saved) {
    const wxWindowPtr<ThemeEditor> dialog(new ThemeEditor(
        parent, themes, std::move(theme), font, increasedContrast));
    dialog->ShowWindowModalThenDo([dialog, saved = std::move(saved)](int code) {
      if (code == wxID_OK && saved && !beingDestroyed(dialog.get()))
        saved(dialog->savedId());
    });
  }

}  // namespace telnetica::app
