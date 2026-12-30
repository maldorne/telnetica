#pragma once

#include <array>
#include <functional>
#include <string>
#include <vector>

#include <wx/dialog.h>
#include <wx/font.h>

#include "core/config/user_themes.hpp"
#include "core/text/style.hpp"

class wxCheckBox;
class wxColourPickerCtrl;
class wxRadioButton;
class wxStaticBitmap;
class wxStaticText;
class wxTextCtrl;

namespace telnetica::app {

  class OutputView;

  // A few lines that show every role a preset colours: a room, the 16 ANSI
  // colours, a prompt and an echoed command.
  std::vector<StyledLine> themeSampleLines();

  // The theme editor, as a sheet: name, dark or light base, a colour well
  // for each role and each of the 16 ANSI colours with its contrast against
  // the background (flagged under 4.5:1 with an icon, and named in words in
  // the line under the wells), bold-as-bright, and a live preview drawn by
  // the output view itself. Nothing is written until Save; Cancel and
  // Escape discard.
  class ThemeEditor : public wxDialog {
  public:
    // `theme` with an empty id is a new theme (a duplicate). `font` is the
    // game font, for the preview; `increasedContrast`: the app draws themes
    // with increased contrast now, which the sheet mentions.
    ThemeEditor(wxWindow *parent, config::ThemeLibrary &themes,
                config::UserTheme theme, const wxFont &font,
                bool increasedContrast);

    // After Save: the theme's id.
    const std::string &savedId() const {
      return savedId_;
    }

  private:
    struct Well {
      wxColourPickerCtrl *picker = nullptr;
      wxStaticText       *ratio  = nullptr;  // none for accent and selection
      wxStaticBitmap     *flag   = nullptr;
      wxString            name;
    };

    wxSizer *ratioCell(Well &well);
    void     read();     // the controls into theme_
    void     refresh();  // contrast, summary and preview from theme_
    void     showCheck(Well &well, const config::ContrastCheck &check);
    void     save();
    void     fail(const wxString &message);

    config::ThemeLibrary &themes_;
    config::UserTheme     theme_;
    std::string           savedId_;
    bool                  ready_ = false;  // built: changes are spoken
    wxTextCtrl           *name_;
    wxRadioButton        *dark_;
    wxRadioButton        *light_;
    Well                  background_, foreground_, accent_, selection_;
    std::array<Well, 16>  ansi_;
    wxCheckBox           *bold_;
    wxStaticBitmap       *summaryFlag_;
    wxStaticText         *summary_;
    wxStaticText         *error_;
    OutputView           *preview_;
    wxFont                font_;
  };

  // Opens the editor on `parent`'s window and calls `saved` with the
  // theme's id after Save; nothing on Cancel.
  void editTheme(wxWindow *parent, config::ThemeLibrary &themes,
                 config::UserTheme theme, const wxFont &font,
                 bool                                       increasedContrast,
                 std::function<void(const std::string &id)> saved);

}  // namespace telnetica::app
