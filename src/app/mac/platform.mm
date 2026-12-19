#include "app/platform.hpp"

#include <cmath>
#include <map>
#include <utility>

#include <wx/bitmap.h>
#include <wx/bmpbndl.h>
#include <wx/font.h>
#include <wx/string.h>
#include <wx/toplevel.h>
#include <wx/window.h>

#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>

namespace telnetica::app {

  namespace {
    NSString *ns(const wxString &text) {
      return [NSString stringWithUTF8String:text.utf8_str()];
    }

    // Observers of the display accessibility options, by token.
    std::map<int, id> &displayObservers() {
      static std::map<int, id> observers;
      return observers;
    }
    int nextDisplayObserver = 1;

    // The text view being typed into in the key window (a field editor for
    // single-line fields), or nil.
    NSText *focusedTextView() {
      NSResponder *responder = NSApp.keyWindow.firstResponder;
      return [responder isKindOfClass:[NSText class]] ? (NSText *)responder : nil;
    }
  }  // namespace

  void setSystemLanguage(const std::string &language) {
    // AppKit picks the bundle's localization from AppleLanguages once, when
    // NSApplication starts and the main bundle is first asked; wxWidgets has
    // finished launching NSApplication by the time OnInit runs, so this has
    // to happen before wxEntry. The value lives in the app's own defaults
    // domain, so it is written (or removed, to follow the system again) on
    // every launch to match the setting.
    @autoreleasepool {
      NSUserDefaults *defaults = NSUserDefaults.standardUserDefaults;
      if (language.empty())
        [defaults removeObjectForKey:@"AppleLanguages"];
      else
        [defaults setObject:@[ [NSString stringWithUTF8String:language.c_str()] ]
                     forKey:@"AppleLanguages"];
    }
  }

  void makeAccessibleText(wxWindow *window, const wxString &label) {
    NSView *view = window->GetHandle();
    view.accessibilityElement = YES;
    view.accessibilityRole = NSAccessibilityStaticTextRole;
    view.accessibilityLabel = ns(label);
  }

  void hideFromAccessibility(wxWindow *window) {
    NSView *view = window->GetHandle();
    view.accessibilityElement = NO;
  }

  int mouseClickCount() {
    NSEvent *event = NSApp.currentEvent;
    switch (event.type) {
    case NSEventTypeLeftMouseDown:
    case NSEventTypeLeftMouseUp:
    case NSEventTypeRightMouseDown:
    case NSEventTypeOtherMouseDown:
      return static_cast<int>(event.clickCount);
    default:
      return 0;
    }
  }

  void moveToSideDisplay(wxTopLevelWindow *window) {
    NSArray<NSScreen *> *screens = NSScreen.screens;
    if (screens.count < 2)
      return;
    // The first screen is the one with the menu bar.
    NSScreen *target = nil;
    for (NSScreen *screen in screens) {
      if (screen == screens.firstObject)
        continue;
      const auto display = static_cast<CGDirectDisplayID>(
          [screen.deviceDescription[@"NSScreenNumber"] unsignedIntValue]);
      if (CGDisplayIsBuiltin(display)) {
        target = screen;
        break;
      }
      if (!target)
        target = screen;
    }
    NSWindow    *w     = window->GetWXWindow();
    const NSRect area  = target.visibleFrame;
    NSRect       frame = w.frame;
    frame.origin.x     = NSMidX(area) - frame.size.width / 2;
    frame.origin.y     = NSMidY(area) - frame.size.height / 2;
    [w setFrame:frame display:NO];
  }

  wxFont systemMonospacedFont(int points) {
    return wxFont([NSFont monospacedSystemFontOfSize:points weight:NSFontWeightRegular]);
  }

  bool captureWindow(wxTopLevelWindow *window, const wxString &pngFile) {
    NSWindow *w = window->GetWXWindow();
    // The frame view draws the title bar as well as the content.
    NSView *frame = w.contentView.superview;
    if (!frame)
      return false;
    [frame displayIfNeeded];
    NSBitmapImageRep *rep = [frame bitmapImageRepForCachingDisplayInRect:frame.bounds];
    if (!rep)
      return false;
    [frame cacheDisplayInRect:frame.bounds toBitmapImageRep:rep];
    // Windows floating on this one (the command palette) are drawn on top,
    // where they are on screen. Both frames are in screen points.
    NSGraphicsContext *context = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    for (wxWindow *wxChild : window->GetChildren()) {
      auto *top = wxDynamicCast(wxChild, wxTopLevelWindow);
      if (!top || !top->IsShown())
        continue;
      NSWindow *child      = top->GetWXWindow();
      NSView   *childFrame = child.contentView.superview;
      if (!childFrame)
        continue;
      NSBitmapImageRep *childRep =
          [childFrame bitmapImageRepForCachingDisplayInRect:childFrame.bounds];
      if (!childRep)
        continue;
      [childFrame cacheDisplayInRect:childFrame.bounds toBitmapImageRep:childRep];
      const NSRect at = NSMakeRect(child.frame.origin.x - w.frame.origin.x,
                                   child.frame.origin.y - w.frame.origin.y,
                                   child.frame.size.width, child.frame.size.height);
      [NSGraphicsContext saveGraphicsState];
      NSGraphicsContext.currentContext = context;
      [childRep drawInRect:at];
      [NSGraphicsContext restoreGraphicsState];
    }
    NSData *png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    return png && [png writeToFile:ns(pngFile) atomically:YES];
  }

  namespace {
    NSColor *nsColour(const wxColour &c) {
      return [NSColor colorWithSRGBRed:c.Red() / 255.0
                                 green:c.Green() / 255.0
                                  blue:c.Blue() / 255.0
                                 alpha:c.Alpha() / 255.0];
    }
  }  // namespace

  void styleBareTextField(wxWindow *field, const wxColour &background,
                          const wxColour &text, const wxColour &caret,
                          bool editing) {
    NSView *view = field->GetHandle();
    if (![view isKindOfClass:[NSTextField class]])
      return;
    NSTextField *f    = (NSTextField *)view;
    f.bezeled         = NO;
    f.bordered        = NO;
    f.focusRingType   = NSFocusRingTypeNone;
    f.drawsBackground = YES;
    f.backgroundColor = nsColour(background);
    f.textColor       = nsColour(text);
    // While editing, AppKit draws the text through the window's shared field
    // editor, which keeps its own background and caret.
    NSText *editor = f.currentEditor;
    if (![editor isKindOfClass:[NSTextView class]])
      return;
    NSTextView *tv = (NSTextView *)editor;
    if (editing) {
      tv.drawsBackground    = YES;
      tv.backgroundColor    = nsColour(background);
      tv.textColor          = nsColour(text);
      tv.insertionPointColor = nsColour(caret);
    } else {
      tv.insertionPointColor = NSColor.textInsertionPointColor;
    }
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

  void useUnifiedTitleBar(wxTopLevelWindow *window) {
    NSWindow *w = window->GetWXWindow();
    w.styleMask |= NSWindowStyleMaskFullSizeContentView;
    w.titlebarAppearsTransparent = YES;
    w.titleVisibility = NSWindowTitleHidden;
    window->SendSizeEvent();  // the client area now starts at the top edge
  }

  int titleBarHeight(wxTopLevelWindow *window) {
    NSWindow *w = window->GetWXWindow();
    if (!(w.styleMask & NSWindowStyleMaskFullSizeContentView) ||
        (w.styleMask & NSWindowStyleMaskFullScreen))
      return 0;
    return static_cast<int>(std::lround(NSHeight(w.frame) - NSHeight(w.contentLayoutRect)));
  }

  void setDarkAppearance(wxTopLevelWindow *window, bool dark) {
    NSWindow *w = window->GetWXWindow();
    w.appearance = [NSAppearance appearanceNamed:dark ? NSAppearanceNameDarkAqua
                                                      : NSAppearanceNameAqua];
  }

  void makeFloatingPanel(wxTopLevelWindow *window) {
    NSWindow *w = window->GetWXWindow();
    w.styleMask |= NSWindowStyleMaskFullSizeContentView;
    w.titlebarAppearsTransparent = YES;
    w.titleVisibility = NSWindowTitleHidden;
    for (NSWindowButton b : {NSWindowCloseButton, NSWindowMiniaturizeButton, NSWindowZoomButton})
      [w standardWindowButton:b].hidden = YES;
    w.movable = NO;
    w.hasShadow = YES;
  }

  bool prefersReducedMotion() {
    return NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion;
  }

  bool systemIncreasesContrast() {
    return NSWorkspace.sharedWorkspace.accessibilityDisplayShouldIncreaseContrast;
  }

  int watchDisplayOptions(std::function<void()> changed) {
    const int token = nextDisplayObserver++;
    displayObservers()[token] = [NSWorkspace.sharedWorkspace.notificationCenter
        addObserverForName:NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification
                    object:nil
                     queue:NSOperationQueue.mainQueue
                usingBlock:^(NSNotification *) {
                  changed();
                }];
    return token;
  }

  void unwatchDisplayOptions(int token) {
    const auto it = displayObservers().find(token);
    if (it == displayObservers().end())
      return;
    [NSWorkspace.sharedWorkspace.notificationCenter removeObserver:it->second];
    displayObservers().erase(it);
  }

  void showFadingIn(wxTopLevelWindow *window, int ms) {
    NSWindow *w = window->GetWXWindow();
    if (prefersReducedMotion() || ms <= 0) {
      window->Show();
      window->Raise();
      return;
    }
    w.alphaValue = 0;
    window->Show();
    window->Raise();
    [NSAnimationContext runAnimationGroup:^(NSAnimationContext *context) {
      context.duration = ms / 1000.0;
      context.timingFunction = [CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionEaseOut];
      w.animator.alphaValue = 1;
    }];
  }

  void dragWindow(wxWindow *window) {
    NSEvent *event = NSApp.currentEvent;
    NSView  *view  = window->GetHandle();
    if (event.type == NSEventTypeLeftMouseDown && view.window)
      [view.window performWindowDragWithEvent:event];
  }

  void titleBarDoubleClicked(wxTopLevelWindow *window) {
    NSWindow *w      = window->GetWXWindow();
    NSString *action = [NSUserDefaults.standardUserDefaults stringForKey:@"AppleActionOnDoubleClick"];
    // "Fill" (and no setting at all) zooms: AppKit offers no public call for
    // the fill action.
    if ([action isEqualToString:@"Minimize"])
      [w performMiniaturize:nil];
    else if (![action isEqualToString:@"None"])
      [w performZoom:nil];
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
