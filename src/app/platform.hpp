#pragma once

#include <functional>
#include <optional>
#include <string>

class wxBitmapBundle;
class wxColour;
class wxFont;
class wxString;
class wxTopLevelWindow;
class wxWindow;

// What the app needs from the operating system beyond wxWidgets. One
// implementation per platform; platforms without one get no-ops.
namespace telnetica::app {

  // Exposes a custom-drawn window to screen readers as read-only text.
  void makeAccessibleText(wxWindow *window, const wxString &label);

  // Takes a window made accessible text out of the accessibility tree again
  // (until makeAccessibleText is called once more).
  void hideFromAccessibility(wxWindow *window);

  // The click count of the mouse event being handled (2 for the second
  // click of a double click), or 0 where the system does not say.
  int mouseClickCount();

  // Moves the window, centred, to a display other than the main one (the
  // built-in display first), when there is one: demo scenes and
  // measurements stay out of the way of whoever is working on the main one.
  void moveToSideDisplay(wxTopLevelWindow *window);

  // The system's own monospaced font at `points` (SF Mono on macOS, which
  // is not installed under a family name apps can ask for), or an invalid
  // font where the system has none.
  wxFont systemMonospacedFont(int points);

  // Saves a PNG of the window as it is on screen, title bar included, with
  // the windows floating on it (the command palette).
  // False where the platform cannot (everywhere but macOS for now).
  bool captureWindow(wxTopLevelWindow *window, const wxString &pngFile);

  // Draws a single-line text field as bare text on the theme: no bezel, no
  // focus ring, the theme's background, text colour and caret. Call again
  // when the field gains focus (the caret lives in the shared field editor)
  // and with `editing` false when it loses focus, to give the caret back.
  void styleBareTextField(wxWindow *field, const wxColour &background,
                          const wxColour &text, const wxColour &caret,
                          bool editing);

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

  // macOS: content runs under a transparent title bar, title text hidden
  // (still set, for VoiceOver, the Window menu and Mission Control).
  // No-op elsewhere.
  void useUnifiedTitleBar(wxTopLevelWindow *window);

  // Height of the title bar drawn over the content: 0 where the system
  // draws its own title bar, and in full screen.
  int titleBarHeight(wxTopLevelWindow *window);

  // Light or dark window chrome (traffic lights, menus, sheets, panels).
  void setDarkAppearance(wxTopLevelWindow *window, bool dark);

  // Drops the appearance set by setDarkAppearance: the window follows the
  // system's light or dark mode again.
  void followSystemAppearance(wxTopLevelWindow *window);

  // A sheet's appearance: light or dark as `dark` says, or the system's,
  // following its changes, when `dark` is empty (what is opened from the
  // start screen).
  inline void applyAppearance(wxTopLevelWindow   *window,
                              std::optional<bool> dark) {
    if (dark)
      setDarkAppearance(window, *dark);
    else
      followSystemAppearance(window);
  }

  // macOS: a titled window drawn without its title bar or buttons, with
  // rounded corners and the system shadow, that can take keyboard focus.
  // No-op elsewhere.
  void makeFloatingPanel(wxTopLevelWindow *window);

  // Shows the window fading in over `ms` milliseconds, easing out; at once
  // when the system asks for reduced motion.
  void showFadingIn(wxTopLevelWindow *window, int ms);

  // True when the user asked the system to reduce motion.
  bool prefersReducedMotion();

  // True when the user asked the system for increased contrast (macOS:
  // Accessibility > Display > Increase contrast); false elsewhere.
  bool systemIncreasesContrast();

  // Calls `changed` on the UI thread each time the system's display
  // accessibility options (increased contrast among them) change. The
  // token is for unwatchDisplayOptions; 0, and never a call, where the
  // system does not tell.
  int  watchDisplayOptions(std::function<void()> changed);
  void unwatchDisplayOptions(int token);

  // Call from a left-button press on a title area: the window follows the
  // mouse.
  void dragWindow(wxWindow *window);

  // Zooms or minimises the window, as the system setting for double-clicking
  // a title bar says.
  void titleBarDoubleClicked(wxTopLevelWindow *window);

  // Shows the file selected in Finder (macOS) or opens its folder elsewhere;
  // when the file does not exist, opens the folder it would be in.
  void revealInFileManager(const wxString &path);

  // Makes the system's own text for this process (the application menu,
  // open and save panels, ...) use `language` ("en", "es"), or the user's
  // preferred languages when it is empty. Call before wxWidgets starts.
  // No-op where the system has no per-process language.
  void setSystemLanguage(const std::string &language);

  // A system symbol (SF Symbols on macOS) as an icon; empty elsewhere.
  wxBitmapBundle systemSymbol(const char *name);

}  // namespace telnetica::app
