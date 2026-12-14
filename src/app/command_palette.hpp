#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include <wx/colour.h>
#include <wx/frame.h>

class wxDataViewListCtrl;
class wxPanel;
class wxStaticText;
class wxTextCtrl;

namespace telnetica::app {

  struct Theme;

  struct PaletteCommand {
    wxString              title;
    wxString              shortcut;  // shown dimmed; may be empty
    std::function<void()> run;
  };

  // The command palette: a floating panel over its parent with a search
  // field and the matching commands. Enter runs the selected one; Esc or a
  // click elsewhere closes it. It destroys itself when it closes.
  class CommandPalette : public wxFrame {
  public:
    CommandPalette(wxWindow *parent, std::vector<PaletteCommand> commands);

    // Places the panel centred, a fifth of the way down the parent, and
    // shows it with the field focused.
    void popup();

    // The preset's colours, kept readable on its background.
    void applyTheme(const Theme &theme);

    std::function<void()> onClosed;

  private:
    void filter();
    void move(int delta);
    void select(int row);
    void showShortcuts();
    void run();
    void dismiss();

    std::vector<PaletteCommand> commands_;
    std::vector<std::string>    titles_;
    std::vector<std::size_t>    shown_;
    wxPanel                    *panel_;
    wxTextCtrl                 *field_;
    wxDataViewListCtrl         *list_;
    wxStaticText               *empty_;
    wxColour                    dim_;
    bool                        closing_ = false;
  };

}  // namespace telnetica::app
