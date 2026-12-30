#include "app/title_band.hpp"

#include <algorithm>

#include <wx/dcbuffer.h>
#include <wx/settings.h>
#include <wx/toplevel.h>

#include "app/platform.hpp"
#include "app/text.hpp"

namespace telnetica::app {

  wxString statusSymbol(SessionState state) {
    switch (state) {
    case SessionState::Connected:
      return wxString::FromUTF8("●");
    case SessionState::Connecting:
      return wxString::FromUTF8("◌");
    case SessionState::Disconnected:
      return wxString::FromUTF8("○");
    }
    return {};
  }

  TitleBand::TitleBand(wxTopLevelWindow *frame, const Theme &theme)
      : wxWindow(frame, wxID_ANY, wxDefaultPosition, wxSize(-1, 0), wxBORDER_NONE),
        frame_(frame), theme_(theme) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetFont(wxSystemSettings::GetFont(wxSYS_DEFAULT_GUI_FONT));
    Bind(wxEVT_PAINT, &TitleBand::onPaint, this);
    Bind(wxEVT_LEFT_DOWN, &TitleBand::onLeftDown, this);
    Bind(wxEVT_LEFT_DCLICK, &TitleBand::onDoubleClick, this);
  }

  void TitleBand::setTheme(const Theme &theme) {
    theme_ = theme;
    Refresh();
  }

  void TitleBand::setStatus(std::optional<TitleStatus> status) {
    status_ = std::move(status);
    // Before the first connection the band is empty, and screen readers skip
    // it.
    if (status_) {
      makeAccessibleText(this, tr("Connection status"));
      setAccessibleText(
          this, status_->name + ", " +
                    [&] {
                      switch (status_->state) {
                      case SessionState::Connected:
                        return tr("connected");
                      case SessionState::Connecting:
                        return tr("connecting");
                      case SessionState::Disconnected:
                        return tr("disconnected");
                      }
                      return wxString();
                    }() +
                    (status_->encoding.empty() ? wxString()
                                               : ", " + status_->encoding) +
                    (status_->transport.empty() ? wxString()
                                                : ", " + status_->transport));
    } else {
      setAccessibleText(this, wxString());
      hideFromAccessibility(this);
    }
    Refresh();
  }

  bool TitleBand::fitTitleBar() {
    const int height = titleBarHeight(frame_);
    if (height == height_)
      return false;
    height_ = height;
    SetMinSize(wxSize(-1, height));
    Show(height > 0);
    return true;
  }

  void TitleBand::onPaint(wxPaintEvent &) {
    wxAutoBufferedPaintDC dc(this);
    dc.SetBackground(wxBrush(theme_.background));
    dc.Clear();
    hit_ = wxRect();
    if (!status_)
      return;
    const wxString symbol = statusSymbol(status_->state);
    wxString       rest   = " " + status_->name;
    if (!status_->encoding.empty())
      rest += wxString::FromUTF8(" · ") + status_->encoding;
    if (!status_->transport.empty())
      rest += wxString::FromUTF8(" · ") + status_->transport;
    dc.SetFont(GetFont());
    const wxSize a      = dc.GetTextExtent(symbol);
    const wxSize b      = dc.GetTextExtent(rest);
    const wxSize client = GetClientSize();
    const int    x      = (client.x - a.x - b.x) / 2;
    const int    y      = (client.y - std::max(a.y, b.y)) / 2;
    dc.SetTextForeground(status_->state == SessionState::Connected ? theme_.accent
                                                                   : theme_.muted);
    dc.DrawText(symbol, x, y);
    dc.SetTextForeground(theme_.muted);
    dc.DrawText(rest, x + a.x, y);
    hit_ = wxRect(x - 6, 0, a.x + b.x + 12, client.y);
  }

  void TitleBand::onLeftDown(wxMouseEvent &event) {
    if (hit_.Contains(event.GetPosition()) && onStatusClicked) {
      onStatusClicked(wxPoint(hit_.GetLeft(), hit_.GetBottom()));
      return;
    }
    dragWindow(this);
  }

  void TitleBand::onDoubleClick(wxMouseEvent &event) {
    if (!hit_.Contains(event.GetPosition()))
      titleBarDoubleClicked(frame_);
  }

}  // namespace telnetica::app
