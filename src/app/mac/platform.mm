#include "app/platform.hpp"

#include <wx/bitmap.h>
#include <wx/bmpbndl.h>
#include <wx/string.h>
#include <wx/toplevel.h>
#include <wx/window.h>

#import <Cocoa/Cocoa.h>

namespace telnetica::app {

  namespace {
    NSString *ns(const wxString &text) {
      return [NSString stringWithUTF8String:text.utf8_str()];
    }

    // The text view being typed into in the key window (a field editor for
    // single-line fields), or nil.
    NSText *focusedTextView() {
      NSResponder *responder = NSApp.keyWindow.firstResponder;
      return [responder isKindOfClass:[NSText class]] ? (NSText *)responder : nil;
    }
  }  // namespace

  void makeAccessibleText(wxWindow *window, const wxString &label) {
    NSView *view = window->GetHandle();
    view.accessibilityElement = YES;
    view.accessibilityRole = NSAccessibilityStaticTextRole;
    view.accessibilityLabel = ns(label);
  }

  void setAccessibleText(wxWindow *window, const wxString &text) {
    NSView *view = window->GetHandle();
    view.accessibilityValue = ns(text);
  }

  void announce(wxWindow *window, const wxString &text) {
    NSDictionary *info = @{
      NSAccessibilityAnnouncementKey : ns(text),
      NSAccessibilityPriorityKey : @(NSAccessibilityPriorityHigh),
    };
    id element = NSApp.mainWindow ?: (id)window->GetHandle();
    NSAccessibilityPostNotificationWithUserInfo(
        element, NSAccessibilityAnnouncementRequestedNotification, info);
  }

  bool screenReaderActive() {
    return NSWorkspace.sharedWorkspace.isVoiceOverEnabled;
  }

  void setAccessibleLabel(wxWindow *window, const wxString &label) {
    NSView *view = window->GetHandle();
    view.accessibilityLabel = ns(label);
    if ([view isKindOfClass:[NSScrollView class]]) {
      NSView *inner = ((NSScrollView *)view).documentView;
      inner.accessibilityLabel = ns(label);
    }
  }

  bool focusedTextCanUndo() {
    NSText *text = focusedTextView();
    return text && text.undoManager.canUndo;
  }

  void focusedTextUndo() {
    NSText *text = focusedTextView();
    if (!text || !text.undoManager.canUndo)
      return;
    if ([text isKindOfClass:[NSTextView class]])
      [(NSTextView *)text breakUndoCoalescing];
    [text.undoManager undo];
  }

  void setWindowSubtitle(wxTopLevelWindow *window, const wxString &subtitle) {
    NSWindow *nsWindow = window->GetWXWindow();
    nsWindow.subtitle = ns(subtitle);
  }

  void revealInFileManager(const wxString &path) {
    NSURL *url = [NSURL fileURLWithPath:ns(path)];
    if (![url checkResourceIsReachableAndReturnError:nil]) {
      // Nothing to select yet: open the folder it would be in.
      [NSWorkspace.sharedWorkspace openURL:url.URLByDeletingLastPathComponent];
      return;
    }
    [NSWorkspace.sharedWorkspace activateFileViewerSelectingURLs:@[ url ]];
  }

  wxBitmapBundle systemSymbol(const char *name) {
    NSImage *image = [NSImage imageWithSystemSymbolName:[NSString stringWithUTF8String:name]
                               accessibilityDescription:nil];
    if (!image)
      return wxBitmapBundle();
    return wxBitmapBundle(wxBitmap(image));
  }

}  // namespace telnetica::app
