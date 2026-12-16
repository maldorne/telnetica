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
    wxString              spokenShortcut;  // the shortcut in words, for speech
    std::function<void()> run;
  };

  // The command palette: a floating panel over its parent with a search
  // field and the matching commands. Enter runs the selected one; Esc or a
  // click elsewhere closes it. It destroys itself when it closes. Focus stays
  // in the field, so the selected command and its shortcut are announced as
  // the selection moves.
  class CommandPalette : public wxFrame {
  public:
    CommandPalette(wxWindow *parent, std::vector<PaletteCommand> commands);

    // Places the panel centred, a fifth of the way down the parent, and
    // shows it with the field focused.
    void popup();

    // The preset's colours, kept readable on its background.
    void applyTheme(const Theme &theme);

    // Called once on closing. `restoreFocus` is false when the panel closed
    // because another window became active: the focus is already where the
    // user put it.
    std::function<void(bool restoreFocus)> onClosed;

  private:
    void filter();
    void styleField(bool editing);
    void move(int delta);
    void select(int row);
    void showShortcuts();
    void run();
    void dismiss(bool restoreFocus);
    wxString spokenRow(int row) const;

    std::vector<PaletteCommand> commands_;
    std::vector<std::string>    titles_;
    std::vector<std::size_t>    shown_;
    wxPanel                    *panel_;
    wxTextCtrl                 *field_;
    wxDataViewListCtrl         *list_;
    wxStaticText               *empty_;
    wxColour                    dim_;
    bool                        closing_ = false;
    bool                        rebuilding_ = false;  // rows and shown_ disagree
    wxColour                    fieldBackground_, fieldText_, fieldCaret_;
  };

}  // namespace telnetica::app
