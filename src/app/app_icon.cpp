#include "app/app_icon.hpp"

#include <cstddef>

#include <wx/iconbndl.h>
#include <wx/toplevel.h>

#if defined(__WXGTK__)
#include <wx/bitmap.h>
#include <wx/icon.h>
#endif

namespace telnetica::app {

#if defined(__WXGTK__)
  namespace {
    // resources/icon/window-*.png, made by tools/make-icons.py.
    const unsigned char kIcon32[] = {
#include "window-32.png.h"
    };
    const unsigned char kIcon64[] = {
#include "window-64.png.h"
    };
    const unsigned char kIcon256[] = {
#include "window-256.png.h"
    };

    void add(wxIconBundle &bundle, const unsigned char *data,
             std::size_t size) {
      wxIcon icon;
      icon.CopyFromBitmap(wxBitmap::NewFromPNGData(data, size));
      if (icon.IsOk())
        bundle.AddIcon(icon);
    }
  }  // namespace
#endif

  void setAppIcon(wxTopLevelWindow *window) {
#if defined(__WXMSW__)
    // "aaaa" in telnetica.rc: the first icon, the one Explorer shows.
    window->SetIcons(wxIconBundle("aaaa", nullptr));
#elif defined(__WXGTK__)
    wxIconBundle bundle;
    add(bundle, kIcon32, sizeof kIcon32);
    add(bundle, kIcon64, sizeof kIcon64);
    add(bundle, kIcon256, sizeof kIcon256);
    window->SetIcons(bundle);
#else
    (void)window;
#endif
  }

}  // namespace telnetica::app
