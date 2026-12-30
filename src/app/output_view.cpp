#include "app/output_view.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include <wx/clipbrd.h>
#include <wx/dcbuffer.h>
#include <wx/dcclient.h>
#include <wx/settings.h>
#include <wx/toplevel.h>
#include <wx/utils.h>

#include "app/platform.hpp"
#include "app/text.hpp"
#include "core/config/settings.hpp"
#include "core/encoding/encoding.hpp"
#include "core/encoding/utf8.hpp"
#include "core/text/words.hpp"

namespace telnetica::app {

  namespace {

    constexpr std::uint64_t accessibleLines  = 200;
    constexpr std::size_t   maxPendingSpeech = 20;
    constexpr std::uint32_t endOfLine = std::numeric_limits<std::uint32_t>::max();
    constexpr int           dragRepeatMs = 50;
    // Half a blink: as long on as off, about the pace of a VGA text screen.
    constexpr int           blinkHalfMs = 530;

    bool isAscii(std::string_view text) {
      return std::all_of(text.begin(), text.end(), [](char c) {
        return static_cast<unsigned char>(c) < 0x80;
      });
    }

    wxColour blend(const wxColour &a, const wxColour &b, double t) {
      const auto mix = [t](unsigned char x, unsigned char y) {
        return static_cast<unsigned char>(std::lround(x + (y - x) * t));
      };
      return wxColour(mix(a.Red(), b.Red()), mix(a.Green(), b.Green()),
                      mix(a.Blue(), b.Blue()));
    }

  }  // namespace

  OutputView::OutputView(wxWindow *parent, const Theme &theme,
                         const wxFont &font, const wxString &label)
      : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                 wxVSCROLL | wxBORDER_NONE),
        theme_(theme), font_(font), scrollback_(config::kDefaultScrollback, 80) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetBackgroundColour(theme_.background);
    SetFont(wxSystemSettings::GetFont(wxSYS_DEFAULT_GUI_FONT));
    SetCursor(wxCursor(wxCURSOR_IBEAM));

    measure();

    Bind(wxEVT_PAINT, &OutputView::onPaint, this);
    Bind(wxEVT_SIZE, &OutputView::onSize, this);
    Bind(wxEVT_MOUSEWHEEL, &OutputView::onWheel, this);
    Bind(wxEVT_LEFT_DOWN, &OutputView::onLeftDown, this);
    Bind(wxEVT_LEFT_DCLICK, &OutputView::onLeftDown, this);
    Bind(wxEVT_MOTION, &OutputView::onMotion, this);
    Bind(wxEVT_LEFT_UP, &OutputView::onLeftUp, this);
    Bind(wxEVT_MOUSE_CAPTURE_LOST, &OutputView::onCaptureLost, this);
    for (const auto &type :
         {wxEVT_SCROLLWIN_TOP, wxEVT_SCROLLWIN_BOTTOM, wxEVT_SCROLLWIN_LINEUP,
          wxEVT_SCROLLWIN_LINEDOWN, wxEVT_SCROLLWIN_PAGEUP,
          wxEVT_SCROLLWIN_PAGEDOWN, wxEVT_SCROLLWIN_THUMBTRACK,
          wxEVT_SCROLLWIN_THUMBRELEASE})
      Bind(type, &OutputView::onScroll, this);
    accessibilityTimer_.SetOwner(this);
    Bind(wxEVT_TIMER, &OutputView::onAccessibilityTimer, this,
         accessibilityTimer_.GetId());
    dragTimer_.SetOwner(this);
    Bind(wxEVT_TIMER, &OutputView::onDragTimer, this, dragTimer_.GetId());
    blinkTimer_.SetOwner(this);
    Bind(wxEVT_TIMER, &OutputView::onBlinkTimer, this, blinkTimer_.GetId());
    Bind(wxEVT_SET_FOCUS, &OutputView::onFocusGained, this);
    topLevel_ = wxGetTopLevelParent(this);
    if (topLevel_)
      topLevel_->Bind(wxEVT_ACTIVATE, &OutputView::onActivate, this);

    makeAccessibleText(this, label);
  }

  void OutputView::measure() {
    wxClientDC dc(this);
    dc.SetFont(font_);
    cellWidth_ = dc.GetTextExtent(wxString(100, 'M')).GetWidth() / 100.0;
    rowHeight_ = dc.GetCharHeight() + 3;
  }

  void OutputView::setAppearance(const Theme &theme, const wxFont &font) {
    theme_ = theme;
    font_  = font;
    fonts_ = {};  // bold weight depends on the font and the theme's bold mode
    SetBackgroundColour(theme_.background);
    measure();
    relayout();
    Refresh();
  }

  void OutputView::setCapacity(std::size_t lines) {
    scrollback_.setCapacity(lines);
    if ((anchor_ && !scrollback_.containsSeq(anchor_->seq)) ||
        (caret_ && !scrollback_.containsSeq(caret_->seq))) {
      stopDrag();
      anchor_.reset();
      caret_.reset();
    }
    contentChanged(0);
  }

  void OutputView::setAnnounce(bool on) {
    announce_ = on;
    if (!on)
      pendingSpeech_.clear();
  }

  OutputView::~OutputView() {
    dragTimer_.Stop();
    blinkTimer_.Stop();
    accessibilityTimer_.Stop();
    if (topLevel_)
      topLevel_->Unbind(wxEVT_ACTIVATE, &OutputView::onActivate, this);
  }

  void OutputView::appendLines(std::vector<StyledLine> lines) {
    // Appending drops the partial line; the next line takes its number.
    if (!lines.empty())
      dropPartialSelection();
    queueSpeech(lines);
    const std::size_t count = lines.size();
    for (auto &line : lines)
      scrollback_.append(std::move(line));
    contentChanged(count);
  }

  void OutputView::setPartial(StyledLine line) {
    const bool same = scrollback_.hasPartial() &&
                      scrollback_.line(scrollback_.endSeq() - 1).text == line.text;
    if (!same)
      dropPartialSelection();
    scrollback_.setPartial(std::move(line));
    contentChanged(0);
    if (!same)
      scheduleAccessibility();
  }

  void OutputView::dropPartialSelection() {
    if (!scrollback_.hasPartial())
      return;
    const auto partial = scrollback_.endSeq() - 1;
    if ((anchor_ && anchor_->seq >= partial) ||
        (caret_ && caret_->seq >= partial)) {
      stopDrag();
      anchor_.reset();
      caret_.reset();
    }
  }

  void OutputView::appendSystem(const wxString &text) {
    scrollback_.commitPartial();
    StyledLine line;
    line.text = text.utf8_string();
    line.runs.push_back({0, static_cast<std::uint32_t>(line.text.size()),
                         Style{}, RunSource::System});
    line.flags = StyledLine::System;
    if (onSystemLine)
      onSystemLine(line);
    std::vector<StyledLine> lines;
    lines.push_back(std::move(line));
    appendLines(std::move(lines));
  }

  void OutputView::contentChanged(std::size_t newLines) {
    if (follow_)
      top_ = maxTop();
    top_ = std::clamp(top_, scrollback_.firstRow(), maxTop());
    followIfAtEnd();
    if (!follow_ && newLines > 0) {
      // Count only the new lines that start below the visible rows.
      const auto bottom = top_ + static_cast<std::uint64_t>(visibleRows());
      const auto end    = scrollback_.firstSeq() + scrollback_.lineCount();
      const auto begin  = std::max<std::uint64_t>(
          scrollback_.firstSeq(), end > newLines ? end - newLines : 0);
      for (auto seq = begin; seq < end; ++seq)
        if (scrollback_.firstRowOf(seq) >= bottom)
          ++unseen_;
    }
    updateScrollbar();
    Refresh();
  }

  void OutputView::followIfAtEnd() {
    if (top_ >= maxTop()) {
      follow_ = true;
      unseen_ = 0;
    }
  }

  int OutputView::visibleRows() const {
    return std::max(1, (GetClientSize().GetHeight() - 2 * marginY) / rowHeight_);
  }

  std::uint64_t OutputView::maxTop() const {
    const auto first = scrollback_.firstRow();
    const auto end   = scrollback_.endRow();
    const auto rows  = static_cast<std::uint64_t>(visibleRows());
    return end > first + rows ? end - rows : first;
  }

  void OutputView::onSize(wxSizeEvent &event) {
    relayout();
    event.Skip();
  }

  std::pair<int, int> OutputView::gridSize() const {
    const int width = GetClientSize().GetWidth() - 2 * marginX;
    return {std::max(20, static_cast<int>(width / cellWidth_)), visibleRows()};
  }

  void OutputView::relayout() {
    const auto grid    = gridSize();
    const int  columns = grid.first;
    if (columns != scrollback_.columns()) {
      // Keep the first visible text in place across the rewrap.
      std::optional<std::pair<std::uint64_t, std::uint32_t>> anchor;
      if (!follow_ && top_ >= scrollback_.firstRow() &&
          top_ < scrollback_.endRow()) {
        const auto row = scrollback_.row(top_);
        anchor         = {row.seq, row.begin};
      }
      scrollback_.setColumns(columns);
      if (anchor)
        top_ = scrollback_.rowAt(anchor->first, anchor->second);
    }
    if (follow_)
      top_ = maxTop();
    top_ = std::clamp(top_, scrollback_.firstRow(), maxTop());
    followIfAtEnd();
    updateScrollbar();
    Refresh();
    if (grid != reportedGrid_) {
      reportedGrid_ = grid;
      if (onGridChanged)
        onGridChanged(grid.first, grid.second);
    }
  }

  void OutputView::scrollRows(std::int64_t delta) {
    const auto first  = static_cast<std::int64_t>(scrollback_.firstRow());
    const auto last   = static_cast<std::int64_t>(maxTop());
    const auto target = std::clamp(static_cast<std::int64_t>(top_) + delta,
                                   first, last);
    top_    = static_cast<std::uint64_t>(target);
    follow_ = target >= last;
    if (follow_)
      unseen_ = 0;
    updateScrollbar();
    Refresh();
  }

  void OutputView::scrollByPages(int pages) {
    scrollRows(static_cast<std::int64_t>(pages) *
               std::max(1, visibleRows() - 1));
  }

  void OutputView::scrollToEnd() {
    follow_ = true;
    unseen_ = 0;
    top_    = maxTop();
    updateScrollbar();
    Refresh();
  }

  void OutputView::updateScrollbar() {
    const auto first = scrollback_.firstRow();
    SetScrollbar(wxVERTICAL, static_cast<int>(top_ - first), visibleRows(),
                 static_cast<int>(scrollback_.endRow() - first));
  }

  void OutputView::onScroll(wxScrollWinEvent &event) {
    const auto type = event.GetEventType();
    const int  page = std::max(1, visibleRows() - 1);
    if (type == wxEVT_SCROLLWIN_LINEUP)
      scrollRows(-1);
    else if (type == wxEVT_SCROLLWIN_LINEDOWN)
      scrollRows(1);
    else if (type == wxEVT_SCROLLWIN_PAGEUP)
      scrollRows(-page);
    else if (type == wxEVT_SCROLLWIN_PAGEDOWN)
      scrollRows(page);
    else if (type == wxEVT_SCROLLWIN_TOP)
      scrollRows(-static_cast<std::int64_t>(top_));
    else if (type == wxEVT_SCROLLWIN_BOTTOM)
      scrollToEnd();
    else
      scrollRows(static_cast<std::int64_t>(scrollback_.firstRow()) +
                 event.GetPosition() - static_cast<std::int64_t>(top_));
  }

  void OutputView::onWheel(wxMouseEvent &event) {
    if (event.GetWheelAxis() != wxMOUSE_WHEEL_VERTICAL ||
        event.GetWheelDelta() <= 0)
      return;
    wheelRemainder_ += event.GetWheelRotation() * event.GetLinesPerAction();
    const int rows = wheelRemainder_ / event.GetWheelDelta();
    wheelRemainder_ -= rows * event.GetWheelDelta();
    if (rows != 0)
      scrollRows(-rows);
  }

  std::optional<OutputView::Position>
  OutputView::positionAt(wxPoint point) const {
    if (scrollback_.endRow() == scrollback_.firstRow())
      return std::nullopt;
    const int     index = std::max(0, (point.y - marginY) / rowHeight_);
    const auto    r     = std::min<std::uint64_t>(
        std::max(top_, scrollback_.firstRow()) +
            static_cast<std::uint64_t>(index),
        scrollback_.endRow() - 1);
    const auto    row    = scrollback_.row(r);
    const auto   &text   = scrollback_.line(row.seq).text;
    const double  target = std::max(0.0, (point.x - marginX) / cellWidth_);
    std::size_t   pos    = row.begin;
    int           column = 0;
    while (pos < row.end) {
      std::size_t    next = pos;
      const char32_t cp   = utf8::next(text, next);
      const int      w    = encoding::charWidth(cp);
      // Zero-width marks stay with the character before them.
      if (w > 0 && column + w / 2.0 > target)
        break;
      column += w;
      pos = next;
    }
    return Position{row.seq, static_cast<std::uint32_t>(pos)};
  }

  void OutputView::onLeftDown(wxMouseEvent &event) {
    if (!follow_ && unseen_ > 0 && noticeRect().Contains(event.GetPosition())) {
      scrollToEnd();
      return;
    }
    const int clicks = clickCount(event);
    unit_            = clicks >= 3 ? Unit::Line : clicks == 2 ? Unit::Word : Unit::Character;
    anchor_          = positionAt(event.GetPosition());
    caret_           = anchor_;
    if (anchor_ && unit_ != Unit::Character) {
      unitRange_ = unitAround(*anchor_);
      anchor_    = unitRange_.first;
      caret_     = unitRange_.second;
    }
    selecting_ = anchor_.has_value();
    if (selecting_ && !HasCapture())
      CaptureMouse();
    Refresh();
  }

  // How many clicks in a row this one makes: the system's count where it
  // gives one, otherwise counted here with the double-click interval.
  int OutputView::clickCount(const wxMouseEvent &event) {
    const wxLongLong now = wxGetUTCTimeMillis();
    if (const int system = mouseClickCount(); system > 0) {
      clicks_ = system;
    } else {
      int interval = wxSystemSettings::GetMetric(wxSYS_DCLICK_MSEC, this);
      if (interval <= 0)
        interval = 500;
      const wxPoint d    = event.GetPosition() - lastClickAt_;
      const bool    close = std::abs(d.x) <= 4 && std::abs(d.y) <= 4;
      clicks_            = close && (now - lastClick_) <= interval ? clicks_ + 1 : 1;
    }
    lastClick_   = now;
    lastClickAt_ = event.GetPosition();
    return std::min(clicks_, 3);
  }

  // The word or the whole line around a position, by the current unit.
  OutputView::Range OutputView::unitAround(Position at) const {
    if (!scrollback_.containsSeq(at.seq))
      return {at, at};
    if (unit_ == Unit::Line)
      return {Position{at.seq, 0}, Position{at.seq, endOfLine}};
    const auto &text      = scrollback_.line(at.seq).text;
    const auto [from, to] = wordAt(text, at.offset);
    return {Position{at.seq, static_cast<std::uint32_t>(from)},
            Position{at.seq, static_cast<std::uint32_t>(to)}};
  }

  // Text shows the I-beam, as in any selectable text on macOS; the
  // new-lines notice is a button and keeps the arrow.
  void OutputView::updatePointer(const wxPoint &at) {
    const bool overNotice = !follow_ && unseen_ > 0 && noticeRect().Contains(at);
    if (overNotice == pointerOverNotice_)
      return;
    pointerOverNotice_ = overNotice;
    SetCursor(wxCursor(overNotice ? wxCURSOR_ARROW : wxCURSOR_IBEAM));
  }

  void OutputView::onMotion(wxMouseEvent &event) {
    if (!selecting_)
      updatePointer(event.GetPosition());
    if (!selecting_ || !event.LeftIsDown())
      return;
    dragTo(event.GetPosition());
  }

  // Extends the selection to the point, scrolling one row when the point
  // is above or below the text. The repeat timer keeps scrolling while the
  // pointer stays out there without moving.
  void OutputView::dragTo(wxPoint point) {
    const int  y       = point.y;
    const bool outside = y < marginY || y > GetClientSize().GetHeight() - marginY;
    if (y < marginY)
      scrollRows(-1);
    else if (outside)
      scrollRows(1);
    if (outside && !dragTimer_.IsRunning())
      dragTimer_.Start(dragRepeatMs);
    else if (!outside)
      dragTimer_.Stop();
    if (const auto p = positionAt(point)) {
      if (unit_ == Unit::Character) {
        caret_ = p;
      } else {
        // Extends by whole words or lines, keeping the first one selected.
        const Range r = unitAround(*p);
        if (*p < unitRange_.first) {
          anchor_ = unitRange_.second;
          caret_  = r.first;
        } else {
          anchor_ = unitRange_.first;
          caret_  = std::max(r.second, unitRange_.second);
        }
      }
    }
    Refresh();
  }

  void OutputView::onDragTimer(wxTimerEvent &) {
    if (!selecting_ || !HasCapture() || !wxGetMouseState().LeftIsDown()) {
      dragTimer_.Stop();
      return;
    }
    dragTo(ScreenToClient(wxGetMousePosition()));
  }

  void OutputView::stopDrag() {
    dragTimer_.Stop();
    selecting_ = false;
    if (HasCapture())
      ReleaseMouse();
  }

  void OutputView::onLeftUp(wxMouseEvent &) {
    stopDrag();
    if (anchor_ && caret_ && *anchor_ == *caret_) {
      anchor_.reset();
      caret_.reset();
    }
    Refresh();
  }

  void OutputView::onCaptureLost(wxMouseCaptureLostEvent &) {
    dragTimer_.Stop();
    selecting_ = false;
  }

  std::optional<OutputView::Range> OutputView::selection() const {
    if (!anchor_ || !caret_ || *anchor_ == *caret_)
      return std::nullopt;
    Position a = std::min(*anchor_, *caret_);
    Position b = std::max(*anchor_, *caret_);
    if (scrollback_.endSeq() == scrollback_.firstSeq() ||
        b.seq < scrollback_.firstSeq() || a.seq >= scrollback_.endSeq())
      return std::nullopt;
    if (a.seq < scrollback_.firstSeq())
      a = {scrollback_.firstSeq(), 0};
    if (b.seq >= scrollback_.endSeq())
      b = {scrollback_.endSeq() - 1, endOfLine};
    return Range{a, b};
  }

  bool OutputView::hasSelection() const {
    return selection().has_value();
  }

  void OutputView::copySelection() const {
    const auto sel = selection();
    if (!sel)
      return;
    const auto [a, b] = *sel;
    std::string out;
    for (std::uint64_t seq = a.seq; seq <= b.seq; ++seq) {
      const std::string &text = scrollback_.line(seq).text;
      const std::size_t  from =
          seq == a.seq ? std::min<std::size_t>(a.offset, text.size()) : 0;
      const std::size_t to = seq == b.seq
                                 ? std::min<std::size_t>(b.offset, text.size())
                                 : text.size();
      if (to > from)
        out.append(text, from, to - from);
      if (seq != b.seq)
        out.push_back('\n');
    }
    if (wxTheClipboard->Open()) {
      wxTheClipboard->SetData(new wxTextDataObject(fromUtf8(out)));
      wxTheClipboard->Close();
    }
  }

  void OutputView::selectAll() {
    if (scrollback_.endSeq() == scrollback_.firstSeq())
      return;
    anchor_ = Position{scrollback_.firstSeq(), 0};
    caret_  = Position{scrollback_.endSeq() - 1, endOfLine};
    Refresh();
  }

  wxString OutputView::noticeText() const {
    return wxString::Format(
        trn("%u new line", "%u new lines", static_cast<unsigned>(unseen_)),
        static_cast<unsigned>(unseen_));
  }

  wxRect OutputView::noticeRect() const {
    const wxSize text   = GetTextExtent(noticeText());
    const wxSize client = GetClientSize();
    const int    w      = text.GetWidth() + 20;
    const int    h      = text.GetHeight() + 10;
    return wxRect(client.GetWidth() - w - 16, client.GetHeight() - h - 12, w,
                  h);
  }

  std::pair<wxColour, wxColour> OutputView::colours(const StyleRun &run) const {
    if (run.source == RunSource::Echo)
      return {theme_.echo, theme_.background};
    if (run.source == RunSource::System)
      return {theme_.system, theme_.background};
    const Style &s  = run.style;
    wxColour     fg = theme_.resolve(s.fg, true, (s.attrs & attr::Bold) != 0);
    wxColour     bg = theme_.resolve(s.bg, false, false);
    if (s.attrs & attr::Reverse)
      std::swap(fg, bg);
    if (s.attrs & attr::Dim)
      fg = blend(fg, bg, 0.4);
    if (s.attrs & attr::Conceal)
      fg = bg;
    return {fg, bg};
  }

  const wxFont &OutputView::fontFor(std::uint16_t attrs) {
    const int key = ((attrs & attr::Bold) ? 1 : 0) |
                    ((attrs & attr::Italic) ? 2 : 0) |
                    ((attrs & attr::Underline) ? 4 : 0) |
                    ((attrs & attr::Strike) ? 8 : 0);
    wxFont &f = fonts_[static_cast<std::size_t>(key)];
    if (!f.IsOk()) {
      f = font_;
      if ((key & 1) && theme_.boldIsHeavy())
        f.MakeBold();
      if (key & 2)
        f.MakeItalic();
      if (key & 4)
        f.MakeUnderlined();
      if (key & 8)
        f.MakeStrikethrough();
    }
    return f;
  }

  void OutputView::drawRow(wxDC &dc, const Scrollback::Row &row, int y) {
    const StyledLine &line = scrollback_.line(row.seq);
    const auto        size = static_cast<std::uint32_t>(line.text.size());
    std::uint32_t     selFrom = 0;
    std::uint32_t     selTo   = 0;
    if (const auto sel = selection();
        sel && row.seq >= sel->first.seq && row.seq <= sel->second.seq) {
      selFrom = row.seq == sel->first.seq ? std::min(sel->first.offset, size) : 0;
      selTo = row.seq == sel->second.seq ? std::min(sel->second.offset, size)
                                         : size;
    }

    int        column    = 0;
    const auto drawPiece = [&](std::uint32_t from, std::uint32_t to,
                               const StyleRun &run) {
      if (from >= to)
        return;
      const std::string_view piece(line.text.data() + from, to - from);
      const int              width = displayWidth(piece);
      auto [fg, bg]                = colours(run);
      const bool selected          = selFrom < selTo && from >= selFrom && to <= selTo;
      if ((run.style.attrs & attr::Blink) && run.source == RunSource::Server) {
        blinkShown_ = true;
        // Selected text stays put, so it can be read while copied.
        if (blinkHidden_ && !selected)
          fg = bg;
      }
      if (selected) {
        bg = theme_.selection;
        // Concealed text stays hidden; anything else keeps its colour only
        // while it is readable on the selection.
        fg = (run.style.attrs & attr::Conceal) && run.source == RunSource::Server
                 ? bg
                 : theme_.selectedText(fg);
      }
      const int x = marginX + static_cast<int>(std::lround(column * cellWidth_));
      const int right =
          marginX + static_cast<int>(std::lround((column + width) * cellWidth_));
      if (bg != theme_.background) {
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.SetBrush(wxBrush(bg));
        dc.DrawRectangle(x, y, right - x, rowHeight_);
      }
      dc.SetFont(fontFor(run.style.attrs));
      dc.SetTextForeground(fg);
      if (isAscii(piece)) {
        dc.DrawText(fromUtf8(piece), x, y + 1);
        column += width;
        return;
      }
      // Glyphs outside ASCII may not be exactly one or two cells wide in
      // the font: put each character, with the zero-width marks after it,
      // at its own grid column.
      std::size_t pos = 0;
      while (pos < piece.size()) {
        const std::size_t start = pos;
        const int w = encoding::charWidth(utf8::next(piece, pos));
        std::size_t       end   = pos;
        while (end < piece.size()) {
          std::size_t after = end;
          if (encoding::charWidth(utf8::next(piece, after)) != 0)
            break;
          end = after;
        }
        pos = end;
        dc.DrawText(fromUtf8(piece.substr(start, end - start)),
                    marginX + static_cast<int>(std::lround(column * cellWidth_)),
                    y + 1);
        column += w;
      }
    };

    for (const StyleRun &run : line.runs) {
      const std::uint32_t from = std::max(run.start, row.begin);
      const std::uint32_t to   = std::min(run.start + run.length, row.end);
      if (from >= to)
        continue;
      // Split at the selection edges so the selected part gets its own
      // background.
      const std::uint32_t a = selFrom < selTo ? std::clamp(selFrom, from, to) : to;
      const std::uint32_t b = selFrom < selTo ? std::clamp(selTo, from, to) : to;
      drawPiece(from, a, run);
      drawPiece(a, b, run);
      drawPiece(b, to, run);
    }
  }

  // Blinking text goes on and off while some is on screen, unless the
  // system asks for reduced motion: then it stays on.
  void OutputView::onBlinkTimer(wxTimerEvent &) {
    if (!blinkShown_ || !IsShownOnScreen() || prefersReducedMotion()) {
      blinkTimer_.Stop();
      blinkHidden_ = false;
    } else {
      blinkHidden_ = !blinkHidden_;
    }
    Refresh();
  }

  void OutputView::onPaint(wxPaintEvent &) {
    blinkShown_ = false;
    wxAutoBufferedPaintDC dc(this);
    dc.SetBackground(wxBrush(theme_.background));
    dc.Clear();
    const auto end  = scrollback_.endRow();
    const auto last = std::min<std::uint64_t>(
        end, top_ + static_cast<std::uint64_t>(visibleRows()));
    int y = marginY;
    for (std::uint64_t r = std::max(top_, scrollback_.firstRow()); r < last;
         ++r, y += rowHeight_)
      drawRow(dc, scrollback_.row(r), y);
    if (blinkShown_ && !blinkTimer_.IsRunning() && !prefersReducedMotion())
      blinkTimer_.Start(blinkHalfMs);

    if (!follow_ && unseen_ > 0) {
      const wxRect   rect = noticeRect();
      const wxString text = noticeText();
      dc.SetPen(*wxTRANSPARENT_PEN);
      dc.SetBrush(wxBrush(theme_.noticeBackground));
      dc.DrawRoundedRectangle(rect, rect.GetHeight() / 2.0);
      dc.SetFont(GetFont());
      dc.SetTextForeground(theme_.noticeForeground);
      const wxSize size = dc.GetTextExtent(text);
      dc.DrawText(text, rect.GetLeft() + (rect.GetWidth() - size.GetWidth()) / 2,
                  rect.GetTop() + (rect.GetHeight() - size.GetHeight()) / 2);
    }
  }

  void OutputView::queueSpeech(const std::vector<StyledLine> &lines) {
    if (!announce_ || !screenReaderActive())
      return;
    for (const auto &line : lines)
      if (!(line.flags & StyledLine::LocalEcho) && !line.text.empty())
        pendingSpeech_.push_back(line.text);
    while (pendingSpeech_.size() > maxPendingSpeech)
      pendingSpeech_.pop_front();
    scheduleAccessibility();
  }

  // Refreshes the text a screen reader reads, at most once per 300 ms.
  void OutputView::scheduleAccessibility() {
    if (screenReaderActive() && !accessibilityTimer_.IsRunning())
      accessibilityTimer_.StartOnce(300);
  }

  // A screen reader started mid-session finds the current text here.
  void OutputView::onFocusGained(wxFocusEvent &event) {
    scheduleAccessibility();
    event.Skip();
  }

  void OutputView::onActivate(wxActivateEvent &event) {
    if (event.GetActive())
      scheduleAccessibility();
    event.Skip();
  }

  void OutputView::onAccessibilityTimer(wxTimerEvent &) {
    const auto  end   = scrollback_.endSeq();
    const auto  first = std::max(scrollback_.firstSeq(),
                                 end > accessibleLines ? end - accessibleLines : 0);
    std::string text;
    for (auto seq = first; seq < end; ++seq) {
      text += scrollback_.line(seq).text;
      text += '\n';
    }
    setAccessibleText(this, fromUtf8(text));
    if (!pendingSpeech_.empty()) {
      std::string speech;
      for (const auto &line : pendingSpeech_) {
        speech += line;
        speech += '\n';
      }
      pendingSpeech_.clear();
      announce(this, fromUtf8(speech));
    }
  }

}  // namespace telnetica::app
