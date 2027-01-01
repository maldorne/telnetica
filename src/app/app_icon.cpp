#include "app/app_icon.hpp"

#include <cstddef>

#include <wx/gdicmn.h>
#include <wx/iconbndl.h>
#include <wx/toplevel.h>

#if defined(__WXGTK__)
#include <wx/bitmap.h>
#include <wx/icon.h>
#include <wx/image.h>
#endif

namespace telnetica::app {

  namespace {
    // resources/icon/*.svg, made by tools/make-icons.py.
#if defined(__WXOSX__)
    const unsigned char kLightSvg[] = {
#include "telnetica-macos-light.svg.h"
    };
    const unsigned char kDarkSvg[] = {
#include "telnetica-macos-dark.svg.h"
    };
#else
    const unsigned char kLightSvg[] = {
#include "telnetica-light.svg.h"
    };
    const unsigned char kDarkSvg[] = {
#include "telnetica-dark.svg.h"
    };
#endif
  }  // namespace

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
    // Decoding the PNGs goes through wxImage, which knows no format until
    // its handler is added: without it wx shows "No image handler for
    // type 15 defined." at every start.
    if (!wxImage::FindHandler(wxBITMAP_TYPE_PNG))
      wxImage::AddHandler(new wxPNGHandler);
    wxIconBundle bundle;
    add(bundle, kIcon32, sizeof kIcon32);
    add(bundle, kIcon64, sizeof kIcon64);
    add(bundle, kIcon256, sizeof kIcon256);
    window->SetIcons(bundle);
#else
    (void)window;
#endif
  }

  wxBitmapBundle appIconBundle(bool dark, int dips) {
    const unsigned char *data = dark ? kDarkSvg : kLightSvg;
    const std::size_t    size = dark ? sizeof kDarkSvg : sizeof kLightSvg;
    return wxBitmapBundle::FromSVG(data, size, wxSize(dips, dips));
  }

}  // namespace telnetica::app
