// VoiceOver spike: can VoiceOver read and announce a custom-drawn wx view
// through NSAccessibility setters alone? Run it, turn VoiceOver on (Cmd+F5)
// and listen.
#include <string>
#include <vector>

#include <wx/dcbuffer.h>
#include <wx/timer.h>
#include <wx/wx.h>

#include "app/platform.hpp"

namespace {

  class SpikeView : public wxWindow {
  public:
    explicit SpikeView(wxWindow *parent) : wxWindow(parent, wxID_ANY) {
      SetBackgroundStyle(wxBG_STYLE_PAINT);
      telnetica::app::makeAccessibleText(this, "Game output");
      Bind(wxEVT_PAINT, &SpikeView::onPaint, this);
      timer_.SetOwner(this);
      Bind(wxEVT_TIMER, &SpikeView::onTimer, this);
      timer_.Start(3000);
    }

  private:
    void onPaint(wxPaintEvent &) {
      wxAutoBufferedPaintDC dc(this);
      dc.SetBackground(wxBrush(wxColour(26, 24, 21)));
      dc.Clear();
      dc.SetTextForeground(wxColour(216, 210, 198));
      int y = 10;
      for (const auto &line : lines_) {
        dc.DrawText(line, 14, y);
        y += 18;
      }
    }

    void onTimer(wxTimerEvent &) {
      const wxString line = wxString::Format(
          "Line %zu: the orc swings at you and misses.", lines_.size() + 1);
      lines_.push_back(line);
      wxString all;
      for (const auto &l : lines_)
        all += l + "\n";
      telnetica::app::setAccessibleText(this, all);
      telnetica::app::announce(this, line);
      Refresh();
    }

    std::vector<wxString> lines_;
    wxTimer               timer_;
  };

  class SpikeApp : public wxApp {
  public:
    bool OnInit() override {
      auto *frame = new wxFrame(nullptr, wxID_ANY, "VoiceOver spike",
                                wxDefaultPosition, wxSize(640, 400));
      new SpikeView(frame);
      frame->Show();
      return true;
    }
  };

}  // namespace

wxIMPLEMENT_APP(SpikeApp);
