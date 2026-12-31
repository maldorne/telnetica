#include "app/platform.hpp"

#include <wx/bmpbndl.h>
#include <wx/colour.h>
#include <wx/filename.h>
#include <wx/font.h>
#include <wx/textentry.h>
#include <wx/toplevel.h>
#include <wx/utils.h>
#include <wx/window.h>

// Windows (UI Automation) and Linux (ATK) bridges come when they can be
// tested by hand; until then these do nothing.
namespace telnetica::app {

  void setSystemLanguage(const std::string &) {}
  void makeAccessibleText(wxWindow *, const wxString &) {}
  void hideFromAccessibility(wxWindow *) {}
  int mouseClickCount() {
    return 0;
  }
  void moveToSideDisplay(wxTopLevelWindow *) {}
  wxFont systemMonospacedFont(int) {
    return wxFont();
  }
  bool captureWindow(wxTopLevelWindow *, const wxString &) {
    return false;
  }
  void styleBareTextField(wxWindow *field, const wxColour &background,
                          const wxColour &text, const wxColour &, bool) {
    field->SetBackgroundColour(background);
    field->SetForegroundColour(text);
  }
  void setAccessibleText(wxWindow *, const wxString &) {}
  void announce(wxWindow *, const wxString &) {}
  bool screenReaderActive() {
    return false;
  }
  void setAccessibleLabel(wxWindow *, const wxString &) {}
  void useUnifiedTitleBar(wxTopLevelWindow *) {}
  int  titleBarHeight(wxTopLevelWindow *) {
    return 0;
  }
  void setDarkAppearance(wxTopLevelWindow *, bool) {}
  void followSystemAppearance(wxTopLevelWindow *) {}
  void makeFloatingPanel(wxTopLevelWindow *) {}
  void showFadingIn(wxTopLevelWindow *window, int) {
    window->Show();
    window->Raise();
  }
  bool prefersReducedMotion() {
    return false;
  }
  bool systemIncreasesContrast() {
    return false;
  }
  int watchDisplayOptions(std::function<void()>) {
    return 0;
  }
  void unwatchDisplayOptions(int) {}
  void dragWindow(wxWindow *) {}
  void titleBarDoubleClicked(wxTopLevelWindow *) {}

  void revealInFileManager(const wxString &path) {
    wxLaunchDefaultApplication(wxFileName(path).GetPath());
  }

  wxBitmapBundle systemSymbol(const char *) {
    return wxBitmapBundle();
  }

  namespace {
    wxTextEntry *focusedEntry() {
      return dynamic_cast<wxTextEntry *>(wxWindow::FindFocus());
    }
  }  // namespace

  bool focusedTextCanUndo() {
    const auto *text = focusedEntry();
    return text && text->CanUndo();
  }

  void focusedTextUndo() {
    if (auto *text = focusedEntry(); text && text->CanUndo())
      text->Undo();
  }

}  // namespace telnetica::app
