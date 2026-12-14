#pragma once

#include <string_view>

#include <wx/colour.h>
#include <wx/settings.h>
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

  // Secondary text on a list or panel: 60% of the way from the background to
  // the text colour, which keeps WCAG AA on both system appearances
  // (wx's "grey text" is the disabled colour, too faint to read).
  inline wxColour secondaryText() {
    const wxColour fg = wxSystemSettings::GetColour(wxSYS_COLOUR_LISTBOXTEXT);
    const wxColour bg = wxSystemSettings::GetColour(wxSYS_COLOUR_LISTBOX);
    const auto     m  = [](unsigned char a, unsigned char b) {
      return static_cast<unsigned char>((a * 6 + b * 4) / 10);
    };
    return wxColour(m(fg.Red(), bg.Red()), m(fg.Green(), bg.Green()),
                    m(fg.Blue(), bg.Blue()));
  }

  // Text shown as a menu item: '&' marks a mnemonic and a tab starts the
  // accelerator, so a name that contains them is shown as typed only once
  // they are escaped.
  inline wxString menuLabel(const wxString &text) {
    wxString label = text;
    label.Replace("&", "&&");
    label.Replace("\t", " ");
    return label;
  }

  // Markup for a list cell in `colour` (the column's renderer must have
  // markup enabled).
  inline wxString dimMarkup(const wxString &text, const wxColour &colour) {
    wxString escaped = text;
    escaped.Replace("&", "&amp;");
    escaped.Replace("<", "&lt;");
    escaped.Replace(">", "&gt;");
    return "<span foreground=\"" +
           colour.GetAsString(wxC2S_HTML_SYNTAX) + "\">" + escaped +
           "</span>";
  }

}  // namespace telnetica::app
