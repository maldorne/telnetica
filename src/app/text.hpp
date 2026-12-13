#pragma once

#include <string_view>

#include <wx/string.h>
#include <wx/translation.h>

namespace telnetica::app {

  // UI text: UTF-8 literals, translated once catalogs exist (Phase 1B
  // extracts the keywords tr and trn).
  inline wxString tr(const char *utf8) {
    return wxGetTranslation(wxString::FromUTF8(utf8));
  }

  inline wxString trn(const char *singular, const char *plural, unsigned n) {
    return wxGetTranslation(wxString::FromUTF8(singular),
                            wxString::FromUTF8(plural), n);
  }

  // Text from the core, which is always UTF-8.
  inline wxString fromUtf8(std::string_view text) {
    return wxString::FromUTF8(text.data(), text.size());
  }

}  // namespace telnetica::app
