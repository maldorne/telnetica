#include "app/platform.hpp"

#include <wx/string.h>
#include <wx/toplevel.h>
#include <wx/window.h>

#import <Cocoa/Cocoa.h>

namespace telnetica::app {

  namespace {
    NSString *ns(const wxString &text) {
      return [NSString stringWithUTF8String:text.utf8_str()];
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
  }

  void setWindowSubtitle(wxTopLevelWindow *window, const wxString &subtitle) {
    NSWindow *nsWindow = window->GetWXWindow();
    nsWindow.subtitle = ns(subtitle);
  }

}  // namespace telnetica::app
