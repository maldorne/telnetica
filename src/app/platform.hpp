#pragma once

class wxBitmapBundle;
class wxString;
class wxTopLevelWindow;
class wxWindow;

// What the app needs from the operating system beyond wxWidgets. One
// implementation per platform; platforms without one get no-ops.
namespace telnetica::app {

  // Exposes a custom-drawn window to screen readers as read-only text.
  void makeAccessibleText(wxWindow *window, const wxString &label);

  // Replaces the text a screen reader reads for the window.
  void setAccessibleText(wxWindow *window, const wxString &text);

  // Asks the screen reader to speak text now, without moving focus.
  void announce(wxWindow *window, const wxString &text);

  // True while a screen reader is running; accessibility work is skipped
  // otherwise, so it costs nothing to everyone else.
  bool screenReaderActive();

  // Names a control for screen readers (wx names do not reach the native
  // accessibility label on macOS); no-op elsewhere. A scrolled control (a
  // list or table) gets the name on the view inside too, which is the one
  // that takes focus.
  void setAccessibleLabel(wxWindow *window, const wxString &label);

  // The focused text field's own undo history. wx single-line fields on
  // macOS report nothing to undo, so the native one is asked there.
  bool focusedTextCanUndo();
  void focusedTextUndo();

  // Secondary line under the window title (macOS); no-op elsewhere.
  void setWindowSubtitle(wxTopLevelWindow *window, const wxString &subtitle);

  // Shows the file selected in Finder (macOS) or opens its folder elsewhere;
  // when the file does not exist, opens the folder it would be in.
  void revealInFileManager(const wxString &path);

  // A system symbol (SF Symbols on macOS) as an icon; empty elsewhere.
  wxBitmapBundle systemSymbol(const char *name);

}  // namespace telnetica::app
