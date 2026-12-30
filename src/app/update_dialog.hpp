#pragma once

#include <functional>
#include <string>

#include <wx/dialog.h>

#include "core/update/releases.hpp"

namespace telnetica::app {

  // A newer release is out, as Sparkle-style apps say it: what it is and
  // the version running, its release notes, and Skip This Version, Remind
  // Me Later (also Escape and closing the window) and Download (the
  // default: opens the release's page in the browser). Modeless: it
  // destroys itself when it closes.
  class UpdateDialog : public wxDialog {
  public:
    // `onSkip` is called when the user skips this release.
    UpdateDialog(wxWindow *parent, const update::Release &release,
                 const std::string &currentVersion, bool dark,
                 std::function<void()> onSkip);

    const std::string &tag() const {
      return tag_;
    }

  private:
    std::string tag_;
  };

}  // namespace telnetica::app
