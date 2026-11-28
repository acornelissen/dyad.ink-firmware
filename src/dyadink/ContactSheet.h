#pragma once

#include <cstdint>

// dip-q1f.26: the contact sheet, both panels a grid of small pages of a
// chapter to riffle through. A sheet is PER_SHEET pages of one chapter in
// reading order: the first PER_PANEL on the panel read first, the rest on the
// other. Pages are 0-based within the chapter's section.
namespace contact_sheet {

// 4 x 4 a panel: at a fifth of the 480 x 800 page, four rows with their page
// numbers fill the panel's height, four columns its width, and a page at
// 96 x 160 still shows its shape (paragraphs, headings, a picture, a short
// last page).
constexpr int COLS = 4;
constexpr int ROWS = 4;
constexpr int PER_PANEL = COLS * ROWS;
constexpr int PER_SHEET = 2 * PER_PANEL;
constexpr int PAGE_W = 480;
constexpr int PAGE_H = 800;
constexpr int SCALE = 5;
constexpr int THUMB_W = PAGE_W / SCALE;
constexpr int THUMB_H = PAGE_H / SCALE;
constexpr int THUMB_ROW_BYTES = (THUMB_W + 7) / 8;
constexpr int THUMB_BYTES = THUMB_ROW_BYTES * THUMB_H;

// The cell the sheet opens with focus on: as many pages before it as after.
constexpr int OPEN_CELL = PER_PANEL;

// Where a panel's cells sit, in portrait pixels.
constexpr int HEADER_Y = 1;  // the chapter's title, over the panel read first; clear of a top-row focus frame
constexpr int TOP = 32;
constexpr int ROW_PITCH = 190;
constexpr int COL_PITCH = 112;  // 16 px between pages, 4 between focus frames
constexpr int LEFT = (PAGE_W - (COLS - 1) * COL_PITCH - THUMB_W) / 2;
constexpr int LABEL_H = 22;  // the page number, under the page
constexpr int FOCUS_GAP = 3;
constexpr int FOCUS_LINE = 3;

struct Rect {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
};

// `cell` is 0 to PER_PANEL - 1 on its panel.
constexpr Rect thumbRect(const int cell) {
  return Rect{LEFT + (cell % COLS) * COL_PITCH, TOP + (cell / COLS) * ROW_PITCH, THUMB_W, THUMB_H};
}
constexpr Rect labelRect(const int cell) {
  const Rect t = thumbRect(cell);
  return Rect{t.x, t.y + t.h, t.w, LABEL_H};
}
// The focus frame goes round the page and its number.
constexpr Rect focusRect(const int cell) {
  const Rect t = thumbRect(cell);
  constexpr int out = FOCUS_GAP + FOCUS_LINE;
  return Rect{t.x - out, t.y - out, t.w + 2 * out, t.h + LABEL_H + 2 * out};
}

// What the sheet knows of a chapter: the pages laid out so far, and whether
// more follow (still building, a partial cache, or not built yet).
struct Chapter {
  int spine = 0;
  int pages = 0;
  bool more = false;
};

// The sheet on show: its chapter, its first page and the focused page.
struct View {
  int spine = 0;
  int first = 0;
  int focus = 0;
  constexpr bool operator==(const View& o) const = default;
};

// The furthest page focus may take: the last page, or while more follow the
// first one not laid out yet (opened, the reader builds on to it).
constexpr int lastFocus(const Chapter& c) {
  if (c.more) return c.pages;
  return c.pages > 0 ? c.pages - 1 : 0;
}

constexpr int clampInt(const int v, const int lo, const int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// The sheet opened on `page`: at OPEN_CELL, or nearer the edge of a chapter
// too short for that, so a finished chapter's last sheet ends on its last page.
constexpr View openAt(const Chapter& c, const int page) {
  const int focus = clampInt(page, 0, lastFocus(c));
  int first = focus - OPEN_CELL;
  if (!c.more && first > c.pages - PER_SHEET) first = c.pages - PER_SHEET;
  if (first < 0) first = 0;
  return View{c.spine, first, focus};
}

enum class Move : uint8_t {
  None,         // the book's first or last page: nothing moves
  Focus,        // on the same sheet
  Sheet,        // the chapter's next or previous sheet
  NextChapter,  // past the chapter's end: open the next chapter (enterNext)
  PrevChapter,  // before its start: open the previous one (enterPrev)
};

// One cell on (`forward`) or back. A sheet's pages run from `first`, a whole
// sheet at a time; going back from a sheet near the chapter's start stops at
// page 0, so that sheet shares pages with the one after it.
constexpr Move moveCell(View& v, const Chapter& c, const bool forward, const int spineCount) {
  if (forward) {
    if (v.focus + 1 > lastFocus(c)) return v.spine + 1 < spineCount ? Move::NextChapter : Move::None;
    ++v.focus;
    if (v.focus < v.first + PER_SHEET) return Move::Focus;
    v.first += PER_SHEET;
    return Move::Sheet;
  }
  if (v.focus == 0) return v.spine > 0 ? Move::PrevChapter : Move::None;
  --v.focus;
  if (v.focus >= v.first) return Move::Focus;
  v.first = v.first - PER_SHEET < 0 ? 0 : v.first - PER_SHEET;
  return Move::Sheet;
}

// A whole sheet on or back, focus keeping its cell where the pages allow. From
// the chapter's last sheet on, or its first back, the next or previous chapter.
constexpr Move moveSheet(View& v, const Chapter& c, const bool forward, const int spineCount) {
  const int last = lastFocus(c);
  if (forward) {
    if (v.first + PER_SHEET <= last) {
      v.first += PER_SHEET;
      v.focus = v.focus + PER_SHEET > last ? last : v.focus + PER_SHEET;
      return Move::Sheet;
    }
    if (v.spine + 1 < spineCount) return Move::NextChapter;
    if (v.focus == last) return Move::None;
    v.focus = last;
    return Move::Focus;
  }
  if (v.first > 0) {
    v.first = v.first - PER_SHEET < 0 ? 0 : v.first - PER_SHEET;
    v.focus = v.focus - PER_SHEET < 0 ? 0 : v.focus - PER_SHEET;
    return Move::Sheet;
  }
  if (v.spine > 0) return Move::PrevChapter;
  if (v.focus == 0) return Move::None;
  v.focus = 0;
  return Move::Focus;
}

// Into the next chapter, at its first page.
constexpr View enterNext(const Chapter& next) { return View{next.spine, 0, 0}; }

// Into the previous chapter, at its last page laid out (all of it, for a
// chapter that was read), on the sheet that ends there.
constexpr View enterPrev(const Chapter& prev) {
  const int focus = prev.pages > 0 ? prev.pages - 1 : 0;
  const int first = focus - (PER_SHEET - 1) < 0 ? 0 : focus - (PER_SHEET - 1);
  return View{prev.spine, first, focus};
}

enum class Cell : uint8_t {
  Empty,     // past the chapter's end
  Page,      // a page laid out
  Building,  // not laid out yet, more to come
};

// `cell` is 0 to PER_SHEET - 1, in reading order.
constexpr Cell cellAt(const View& v, const Chapter& c, const int cell) {
  const int page = v.first + cell;
  if (page < c.pages) return Cell::Page;
  return c.more ? Cell::Building : Cell::Empty;
}

// The sheet's cells on a panel: the panel read first holds cells 0 to
// PER_PANEL - 1. Upside down (mirrored), panel B is read first.
constexpr int firstCellOn(const bool panelA, const bool mirrored) { return panelA != mirrored ? 0 : PER_PANEL; }

// The page keys held: a press moves one cell; held HOLD_MS, a whole sheet,
// and another every REPEAT_MS while it stays down.
class Repeat {
 public:
  static constexpr unsigned long HOLD_MS = 500;
  static constexpr unsigned long REPEAT_MS = 700;

  struct Steps {
    int cells = 0;   // +1 on, -1 back
    int sheets = 0;  // likewise
  };

  // `press`: the way a page key went down this frame (0 for none); `held`:
  // the way the page keys held now turn (0 for none, or both); `heldMs`: how
  // long the press has been down.
  Steps update(const int press, const int held, const unsigned long heldMs) {
    if (press != 0) {
      way = press;
      sheets = 0;
      return Steps{press, 0};
    }
    if (way == 0 || held != way) {
      way = 0;
      return {};
    }
    if (heldMs < HOLD_MS) return {};
    // One sheet a frame at most: a frame held up by a render does not jump on.
    const auto due = static_cast<int>(1 + (heldMs - HOLD_MS) / REPEAT_MS);
    if (due <= sheets) return {};
    sheets = due;
    return Steps{0, way};
  }

 private:
  int way = 0;
  int sheets = 0;
};

// Which of SLOTS kept thumbnails holds a page, the least recently used given
// up for a new one. Each sheet shown touches its pages, so with SLOTS at
// least PER_SHEET a sheet never pushes out its own.
template <int SLOTS>
class Slots {
 public:
  static_assert(SLOTS >= PER_SHEET, "a sheet's pages must all fit");

  int find(const int spine, const int page) const {
    for (int i = 0; i < SLOTS; ++i) {
      if (keys[i].used && keys[i].spine == spine && keys[i].page == page) return i;
    }
    return -1;
  }

  // Marks slot `i` as used now.
  void touch(const int i) { keys[i].stamp = ++clock; }

  // A slot for a page to draw into: a free one, else the least recently used.
  // The page is not found there until fill() says it was drawn.
  int claim(const int spine, const int page) {
    int pick = 0;
    for (int i = 0; i < SLOTS; ++i) {
      if (!keys[i].used) {
        pick = i;
        break;
      }
      if (keys[i].stamp < keys[pick].stamp) pick = i;
    }
    keys[pick] = Key{false, spine, page, ++clock};
    return pick;
  }
  void fill(const int i) { keys[i].used = true; }

 private:
  struct Key {
    bool used = false;
    int spine = -1;
    int page = -1;
    uint32_t stamp = 0;
  };
  Key keys[SLOTS];
  uint32_t clock = 0;
};

}  // namespace contact_sheet
