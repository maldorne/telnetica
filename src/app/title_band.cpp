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
    Bind(wxEVT_MOTION, &TitleBand::onMotion, this);
  }

  namespace {
    wxString agentTip() {
      return tr("An AI agent is using Telnetica: it can connect, send "
                "commands and read the output. Turn it off in Settings, "
                "Agents.");
    }
  }  // namespace

  void TitleBand::setTheme(const Theme &theme) {
    theme_ = theme;
    Refresh();
  }

  void TitleBand::setStatus(std::optional<TitleStatus> status) {
    status_ = std::move(status);
    updateAccessibleText();
    Refresh();
  }

  void TitleBand::setAgent(bool present) {
    if (present == agent_)
      return;
    agent_ = present;
    if (!agent_ && tipShown_) {
      UnsetToolTip();
      tipShown_ = false;
    }
    updateAccessibleText();
    announce(this, present ? tr("An AI agent is using Telnetica")
                           : tr("The AI agent has stopped"));
    Refresh();
  }

  // Before the first connection the band is empty, and screen readers skip
  // it, unless an agent is there.
  void TitleBand::updateAccessibleText() {
    const wxString agent = tr("an AI agent is using Telnetica");
    if (!status_ && agent_) {
      makeAccessibleText(this, tr("Connection status"));
      setAccessibleText(this, wxString::FromUTF8("Telnetica, ") + agent);
    } else if (status_) {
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
                                                : ", " + status_->transport) +
                    (agent_ ? ", " + agent : wxString()));
    } else {
      setAccessibleText(this, wxString());
      hideFromAccessibility(this);
    }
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
    hit_       = wxRect();
    agentRect_ = wxRect();
    if (agent_) {
      // TRANSLATORS: a small mark in the title bar while an AI agent uses
      // Telnetica. One short word.
      const wxString mark = tr("Agent");
      dc.SetFont(GetFont().Smaller());
      const wxSize size   = dc.GetTextExtent(mark);
      const wxSize client = GetClientSize();
      const int    x      = client.x - size.x - FromDIP(12);
      dc.SetTextForeground(theme_.accent);
      dc.DrawText(mark, x, (client.y - size.y) / 2);
      agentRect_ = wxRect(x - 4, 0, size.x + 8, client.y);
    }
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

  // The mark's tooltip, only over the mark: elsewhere the band drags the
  // window.
  void TitleBand::onMotion(wxMouseEvent &event) {
    const bool over = agent_ && agentRect_.Contains(event.GetPosition());
    if (over != tipShown_) {
      if (over)
        SetToolTip(agentTip());
      else
        UnsetToolTip();
      tipShown_ = over;
    }
    event.Skip();
  }

  void TitleBand::onDoubleClick(wxMouseEvent &event) {
    if (!hit_.Contains(event.GetPosition()))
      titleBarDoubleClicked(frame_);
  }

}  // namespace telnetica::app
