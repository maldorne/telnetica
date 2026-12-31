#pragma once

#include <wx/window.h>

namespace telnetica::app {

  // Whether `window`, or a window holding it, is being destroyed. A sheet
  // closed that way (quitting with it open) must not call back into windows
  // that are going away.
  inline bool beingDestroyed(const wxWindow *window) {
    for (; window != nullptr; window = window->GetParent())
      if (window->IsBeingDeleted())
        return true;
    return false;
  }

}  // namespace telnetica::app
