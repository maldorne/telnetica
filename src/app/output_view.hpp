#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <wx/font.h>
#include <wx/timer.h>
#include <wx/window.h>

#include "app/theme.hpp"
#include "core/text/scrollback.hpp"

namespace telnetica::app {

  // The game text. Draws only the visible rows of the scrollback, wrapped
  // to the width; keeps its place while scrolled up and offers a notice to
  // jump back to the end. Never takes keyboard focus: typing always goes to
  // the input line.
  class OutputView : public wxWindow {
  public:
    OutputView(wxWindow *parent, const Theme &theme, const wxFont &font, const wxString &label);
    ~OutputView() override;

    void appendLines(std::vector<StyledLine> lines);
    void setPartial(StyledLine line);
    // A client message. Ends the partial line first.
    void appendSystem(const wxString &text);
    // Called by appendSystem with the line it adds, after ending the
    // partial line.
    std::function<void(const StyledLine &line)> onSystemLine;
    // The lines on display.
    const Scrollback &scrollback() const {
      return scrollback_;
    }
    void scrollByPages(int pages);
    void scrollToEnd();
    bool hasSelection() const;
    void copySelection() const;
    void selectAll();

    // Redraws everything with another theme or font; keeps the place.
    void setAppearance(const Theme &theme, const wxFont &font);
    void setCapacity(std::size_t lines);
    // Whether new lines are spoken by the screen reader.
    void setAnnounce(bool on);

    const wxFont &font() const {
      return font_;
    }

    // Columns and rows of text that fit, in character cells.
    std::pair<int, int> gridSize() const;
    // Called when gridSize() changes (resize, font).
    std::function<void(int columns, int rows)> onGridChanged;

    bool AcceptsFocus() const override {
      return false;
    }

    bool AcceptsFocusFromKeyboard() const override {
      return false;
    }

  private:
    struct Position {
      std::uint64_t seq    = 0;
      std::uint32_t offset = 0;
      auto          operator<=>(const Position &) const = default;
    };
    using Range = std::pair<Position, Position>;
    // What a click and drag select by: characters, words (double click) or
    // whole lines (triple click).
    enum class Unit { Character, Word, Line };

    void onPaint(wxPaintEvent &event);
    void onSize(wxSizeEvent &event);
    void onWheel(wxMouseEvent &event);
    void onLeftDown(wxMouseEvent &event);
    void onMotion(wxMouseEvent &event);
    void onLeftUp(wxMouseEvent &event);
    void onCaptureLost(wxMouseCaptureLostEvent &event);
    void onScroll(wxScrollWinEvent &event);
    void onAccessibilityTimer(wxTimerEvent &event);
    void onDragTimer(wxTimerEvent &event);
    void onFocusGained(wxFocusEvent &event);
    void onActivate(wxActivateEvent &event);

    void                    contentChanged(std::size_t newLines);
    void                    relayout();
    void                    measure();
    void                    followIfAtEnd();
    void                    dragTo(wxPoint point);
    void                    stopDrag();
    void                    onBlinkTimer(wxTimerEvent &event);
    void                    dropPartialSelection();
    void                    scheduleAccessibility();
    void                    scrollRows(std::int64_t delta);
    void                    updateScrollbar();
    std::uint64_t           maxTop() const;
    int                     visibleRows() const;
    std::optional<Range>    selection() const;
    std::optional<Position> positionAt(wxPoint point) const;
    Range                   unitAround(Position at) const;
    int                     clickCount(const wxMouseEvent &event);
    wxString                noticeText() const;
    wxRect                  noticeRect() const;
    void                    updatePointer(const wxPoint &at);
    std::pair<wxColour, wxColour> colours(const StyleRun &run) const;
    const wxFont           &fontFor(std::uint16_t attrs);
    void drawRow(wxDC &dc, const Scrollback::Row &row, int y);
    void queueSpeech(const std::vector<StyledLine> &lines);

    Theme                   theme_;
    wxFont                  font_;
    std::array<wxFont, 16>  fonts_;
    double                  cellWidth_ = 8.0;
    int                     rowHeight_ = 16;
    Scrollback              scrollback_;
    std::uint64_t           top_            = 0;  // absolute row at the top
    bool                    follow_         = true;
    std::size_t             unseen_         = 0;
    int                     wheelRemainder_ = 0;
    std::optional<Position> anchor_;
    std::optional<Position> caret_;
    bool                    selecting_ = false;
    Unit                    unit_      = Unit::Character;
    Range                   unitRange_;  // the word or line first clicked
    int                     clicks_    = 0;
    wxLongLong              lastClick_ = 0;
    wxPoint                 lastClickAt_;
    bool                    pointerOverNotice_ = false;
    wxTimer                 accessibilityTimer_;
    wxTimer                 dragTimer_;
    wxTimer                 blinkTimer_;
    bool                    blinkHidden_ = false;  // blinking text off now
    bool                    blinkShown_  = false;  // the last paint drew some
    wxWindow               *topLevel_ = nullptr;
    std::deque<std::string> pendingSpeech_;
    bool                    announce_ = true;
    std::pair<int, int>     reportedGrid_{0, 0};

    static constexpr int marginX = 14;
    static constexpr int marginY = 10;
  };

}  // namespace telnetica::app
