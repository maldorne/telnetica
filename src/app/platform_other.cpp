#include "app/platform.hpp"

// Windows (UI Automation) and Linux (ATK) bridges come when they can be
// tested by hand; until then these do nothing.
namespace telnetica::app {

  void makeAccessibleText(wxWindow *, const wxString &) {}
  void setAccessibleText(wxWindow *, const wxString &) {}
  void announce(wxWindow *, const wxString &) {}
  bool screenReaderActive() {
    return false;
  }
  void setAccessibleLabel(wxWindow *, const wxString &) {}
  void setWindowSubtitle(wxTopLevelWindow *, const wxString &) {}

}  // namespace telnetica::app
