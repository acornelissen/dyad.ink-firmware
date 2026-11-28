#pragma once

#include <cstdint>

// dip-q1f.27: the loupe. Panel A keeps the whole page and panel B shows one
// region of it enlarged; the right-hand keys step through the regions in
// reading order. The regions are the page's comic panels where they can be
// found, else a fixed grid, so the loupe always has something to step through.
//
// Panels are found by recursive XY-cut: a gutter is a run of rows (or columns)
// with no ink across the part of the page being cut, ink being whatever
// differs from the page's background (white or black). Rows are cut first, so
// panels read row by row, and each row's columns left to right, or right to
// left for manga. A cut piece too thin to be a panel (a caption, a page
// number) is left out of the regions; panel A still shows it.
//
// Everything here works on an 8-bit grey image (0 black, 255 white) and
// allocates nothing; the caller owns the pixels.
namespace loupe {

struct Rect {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
  constexpr int right() const { return x + w; }
  constexpr int bottom() const { return y + h; }
  constexpr bool empty() const { return w <= 0 || h <= 0; }
  constexpr bool operator==(const Rect& o) const { return x == o.x && y == o.y && w == o.w && h == o.h; }
};

// Row-major, `width` bytes a row.
struct Grey {
  const uint8_t* px = nullptr;
  int width = 0;
  int height = 0;
  uint8_t at(const int x, const int y) const { return px[static_cast<long>(y) * width + x]; }
};

constexpr int MAX_REGIONS = 12;

struct Regions {
  Rect rect[MAX_REGIONS];
  int count = 0;
  bool panels = false;  // comic panels were found; false for the grid
};

namespace detail {

constexpr int MAX_DEPTH = 4;    // rows, columns, rows, columns: enough for any comic layout
constexpr int MAX_PIECES = 12;  // pieces a single cut keeps; the rest join the last

constexpr bool dark(const uint8_t v) { return v < 128; }

// The page's background: dark when most of its outer edge is.
inline bool darkBackground(const Grey& g) {
  long darkCount = 0;
  long total = 0;
  for (int x = 0; x < g.width; ++x) {
    darkCount += dark(g.at(x, 0)) + dark(g.at(x, g.height - 1));
    total += 2;
  }
  for (int y = 0; y < g.height; ++y) {
    darkCount += dark(g.at(0, y)) + dark(g.at(g.width - 1, y));
    total += 2;
  }
  return darkCount * 2 > total;
}

// Ink in row `y` across [x0, x1). A pixel counts only when the one above or
// below it is ink too, so a scan's lone specks do not close a gutter while a
// panel's border (a line at least two pixels long) does.
inline bool inked(const Grey& g, const bool bgDark, const int x, const int y) { return dark(g.at(x, y)) != bgDark; }

inline int rowInk(const Grey& g, const bool bgDark, const int y, const int x0, const int x1) {
  int ink = 0;
  for (int x = x0; x < x1; ++x) {
    ink += inked(g, bgDark, x, y) &&
           ((y > 0 && inked(g, bgDark, x, y - 1)) || (y + 1 < g.height && inked(g, bgDark, x, y + 1)));
  }
  return ink;
}

// The same for column `x` down [y0, y1), pairing each pixel with its left or right neighbour.
inline int colInk(const Grey& g, const bool bgDark, const int x, const int y0, const int y1) {
  int ink = 0;
  for (int y = y0; y < y1; ++y) {
    ink += inked(g, bgDark, x, y) &&
           ((x > 0 && inked(g, bgDark, x - 1, y)) || (x + 1 < g.width && inked(g, bgDark, x + 1, y)));
  }
  return ink;
}

// A line is clear (a gutter line) with at most one inked pixel in 320.
constexpr bool clear(const int ink, const int span) { return ink <= span / 320; }

inline bool rowClear(const Grey& g, const bool bgDark, const int y, const Rect& r) {
  return clear(rowInk(g, bgDark, y, r.x, r.right()), r.w);
}
inline bool colClear(const Grey& g, const bool bgDark, const int x, const Rect& r) {
  return clear(colInk(g, bgDark, x, r.y, r.bottom()), r.h);
}

// `r` shrunk to the lines that hold ink; empty when none do.
inline Rect trim(const Grey& g, const bool bgDark, Rect r) {
  while (r.h > 0 && rowClear(g, bgDark, r.y, r)) {
    ++r.y;
    --r.h;
  }
  while (r.h > 0 && rowClear(g, bgDark, r.bottom() - 1, r)) --r.h;
  while (r.w > 0 && colClear(g, bgDark, r.x, r)) {
    ++r.x;
    --r.w;
  }
  while (r.w > 0 && colClear(g, bgDark, r.right() - 1, r)) --r.w;
  return r;
}

struct Span {
  int start;
  int end;  // exclusive
};

struct Pieces {
  Span span[MAX_PIECES];
  int count = 0;  // spans kept: those at least a panel thick
  int found = 0;  // spans between gutters, thin ones too
};

// The inked spans of `r` between gutters at least `minGutter` lines wide, along
// rows (`alongRows`) or columns, keeping those at least `minPiece` thick. A
// thinner one (a caption, a page number, a line of text) is no panel of its
// own and is left out, so it cannot bridge a gutter the next cut needs; panel
// A still shows it.
inline Pieces cut(const Grey& g, const bool bgDark, const Rect& r, const bool alongRows, const int minGutter,
                  const int minPiece) {
  Pieces p;
  const auto keep = [&p, minPiece](const int start, const int end) {
    ++p.found;
    if (end - start < minPiece) return;
    if (p.count < MAX_PIECES) {
      p.span[p.count++] = Span{start, end};
    } else {
      p.span[MAX_PIECES - 1].end = end;  // past the limit, the last span grows
    }
  };
  const int first = alongRows ? r.y : r.x;
  const int last = alongRows ? r.bottom() : r.right();
  int start = first;  // start of the inked span being read
  int clearRun = 0;
  for (int i = first; i < last; ++i) {
    const bool isClear = alongRows ? rowClear(g, bgDark, i, r) : colClear(g, bgDark, i, r);
    if (isClear) {
      ++clearRun;
      continue;
    }
    if (clearRun >= minGutter && i - clearRun > start) {
      keep(start, i - clearRun);
      start = i;
    }
    clearRun = 0;
  }
  if (last - clearRun > start) keep(start, last - clearRun);
  return p;
}

struct Search {
  const Grey& g;
  bool bgDark;
  bool rightToLeft;
  int minGutterRows;
  int minGutterCols;
  int minPanelH;
  int minPanelW;
  Regions* out;
  int found = 0;  // panels found, also past MAX_REGIONS
};

inline void add(Search& s, const Rect& r) {
  if (s.found < MAX_REGIONS) s.out->rect[s.found] = r;
  ++s.found;
}

inline void split(Search& s, const Rect& area, const int depth) {
  const Rect r = trim(s.g, s.bgDark, area);
  if (r.empty()) return;
  // Specks and page numbers make no region; panel A still shows them.
  if (r.w < s.minPanelW / 2 && r.h < s.minPanelH / 2) return;
  if (depth < MAX_DEPTH) {
    // A cut that finds gutters splits on them, unless every piece is too thin
    // to be a panel: then this is one panel (its art has gaps), or text.
    {
      const Pieces rows = cut(s.g, s.bgDark, r, true, s.minGutterRows, s.minPanelH);
      if (rows.found >= 2 && rows.count >= 1) {
        for (int i = 0; i < rows.count; ++i) {
          split(s, Rect{r.x, rows.span[i].start, r.w, rows.span[i].end - rows.span[i].start}, depth + 1);
        }
        return;
      }
    }
    const Pieces cols = cut(s.g, s.bgDark, r, false, s.minGutterCols, s.minPanelW);
    if (cols.found >= 2 && cols.count >= 1) {
      for (int k = 0; k < cols.count; ++k) {
        const int i = s.rightToLeft ? cols.count - 1 - k : k;
        split(s, Rect{cols.span[i].start, r.y, cols.span[i].end - cols.span[i].start, r.h}, depth + 1);
      }
      return;
    }
  }
  add(s, r);
}

}  // namespace detail

// The comic panels of `page` in reading order, or none (count 0) when the
// page does not split into a plausible 2 to MAX_REGIONS panels: one panel (a
// splash page, a page with no gutters), too many (a page of text), or panels
// that cover too little of the page to be its art.
inline Regions findPanels(const Grey& page, const bool rightToLeft) {
  Regions found;
  if (page.px == nullptr || page.width < 16 || page.height < 16) return found;
  detail::Search s{page,
                   detail::darkBackground(page),
                   rightToLeft,
                   page.height / 160 > 3 ? page.height / 160 : 3,
                   page.width / 160 > 3 ? page.width / 160 : 3,
                   page.height / 10,
                   page.width / 10,
                   &found};
  detail::split(s, Rect{0, 0, page.width, page.height}, 0);
  if (s.found < 2 || s.found > MAX_REGIONS) return Regions{};
  // Together the panels hold most of the page's inked area.
  const Rect content = detail::trim(page, s.bgDark, Rect{0, 0, page.width, page.height});
  long area = 0;
  for (int i = 0; i < s.found; ++i) {
    const Rect& r = found.rect[i];
    if (r.w < s.minPanelW / 2 || r.h < s.minPanelH / 2) return Regions{};
    area += static_cast<long>(r.w) * r.h;
  }
  if (area * 5 < static_cast<long>(content.w) * content.h * 2) return Regions{};  // under 40%
  found.count = s.found;
  found.panels = true;
  return found;
}

// The fallback: `area` in a grid read row by row. Two columns by three rows
// for a portrait area (the six-panel page comics are drawn on), three by two
// for a landscape one.
inline Regions grid(const Rect& area, const bool rightToLeft) {
  Regions g;
  if (area.empty()) return g;
  const int cols = area.h >= area.w ? 2 : 3;
  const int rows = area.h >= area.w ? 3 : 2;
  for (int row = 0; row < rows; ++row) {
    for (int k = 0; k < cols; ++k) {
      const int col = rightToLeft ? cols - 1 - k : k;
      const int x0 = area.x + area.w * col / cols;
      const int x1 = area.x + area.w * (col + 1) / cols;
      const int y0 = area.y + area.h * row / rows;
      const int y1 = area.y + area.h * (row + 1) / rows;
      g.rect[g.count++] = Rect{x0, y0, x1 - x0, y1 - y0};
    }
  }
  return g;
}

// The regions the loupe steps through on `page`: its panels, else the grid
// over its inked area (the whole page when that is small or blank).
inline Regions regionsFor(const Grey& page, const bool rightToLeft) {
  const Regions panels = findPanels(page, rightToLeft);
  if (panels.count > 0) return panels;
  const Rect whole{0, 0, page.width, page.height};
  if (page.px == nullptr || page.width < 16 || page.height < 16) return grid(whole, rightToLeft);
  const Rect content = detail::trim(page, detail::darkBackground(page), whole);
  const bool useContent =
      !content.empty() && static_cast<long>(content.w) * content.h * 4 >= static_cast<long>(page.width) * page.height;
  return grid(useContent ? content : whole, rightToLeft);
}

// `w` x `h` scaled to fit `box`, keeping its aspect, centred in it.
inline Rect fit(const int w, const int h, const Rect& box) {
  if (w <= 0 || h <= 0 || box.empty()) return Rect{};
  int fw = box.w;
  int fh = static_cast<int>(static_cast<long>(h) * box.w / w);
  if (fh > box.h) {
    fh = box.h;
    fw = static_cast<int>(static_cast<long>(w) * box.h / h);
  }
  if (fw < 1) fw = 1;
  if (fh < 1) fh = 1;
  return Rect{box.x + (box.w - fw) / 2, box.y + (box.h - fh) / 2, fw, fh};
}

// Grey levels as panel B's grey planes take them: 0 black, 1 dark grey, 2
// light grey, 3 white (the EPUB pixel cache's order).
constexpr uint8_t level(const uint8_t v) { return static_cast<uint8_t>((v * 3 + 127) / 255); }

// `region` of `src` drawn into `dst` of the `outW` x `outH` level map `out`
// (one byte a pixel, row-major), bilinear so an enlarged edge keeps its
// greys; the rest of `out` white. `region` and `dst` must lie inside their
// images.
inline void scale(const Grey& src, const Rect& region, const Rect& dst, uint8_t* out, const int outW, const int outH) {
  for (long i = 0; i < static_cast<long>(outW) * outH; ++i) out[i] = 3;
  if (region.empty() || dst.empty()) return;
  constexpr int SHIFT = 16;
  constexpr long ONE = 1L << SHIFT;
  // The source position of each target pixel's centre, in 16.16.
  const auto source = [](const int d, const int dstLen, const int srcStart, const int srcLen) {
    const long long pos = (static_cast<long long>(2 * d + 1) * srcLen * ONE) / (2LL * dstLen) - ONE / 2;
    long long clamped = pos < 0 ? 0 : pos;
    const long long max = static_cast<long long>(srcLen - 1) * ONE;
    if (clamped > max) clamped = max;
    return static_cast<long>(srcStart * ONE + clamped);
  };
  for (int dy = 0; dy < dst.h; ++dy) {
    const long sy = source(dy, dst.h, region.y, region.h);
    const int y0 = static_cast<int>(sy >> SHIFT);
    const int y1 = y0 + 1 < region.bottom() ? y0 + 1 : y0;
    const long fy = sy & (ONE - 1);
    uint8_t* row = out + static_cast<long>(dst.y + dy) * outW + dst.x;
    for (int dx = 0; dx < dst.w; ++dx) {
      const long sx = source(dx, dst.w, region.x, region.w);
      const int x0 = static_cast<int>(sx >> SHIFT);
      const int x1 = x0 + 1 < region.right() ? x0 + 1 : x0;
      const long fx = sx & (ONE - 1);
      // 64-bit: a 16.16 weight times a weighted pixel overflows 32 bits.
      const int64_t top = static_cast<int64_t>(src.at(x0, y0)) * (ONE - fx) + static_cast<int64_t>(src.at(x1, y0)) * fx;
      const int64_t bottom =
          static_cast<int64_t>(src.at(x0, y1)) * (ONE - fx) + static_cast<int64_t>(src.at(x1, y1)) * fx;
      const int64_t v = (top * (ONE - fy) + bottom * fy) >> (2 * SHIFT);
      row[dx] = level(static_cast<uint8_t>(v > 255 ? 255 : v));
    }
  }
}

// Where the loupe is: a page, and a region on it. LAST is the page's last
// region, for a step back onto a page whose regions are not found yet.
constexpr int LAST = -1;

struct Spot {
  uint32_t page = 0;
  int region = 0;
  constexpr bool operator==(const Spot& o) const { return page == o.page && region == o.region; }
};

// `region` on a page of `count` regions: LAST and anything past the end is
// the last, anything before the start the first.
constexpr int resolve(const int region, const int count) {
  if (count <= 0) return 0;
  if (region == LAST || region >= count) return count - 1;
  return region < 0 ? 0 : region;
}

// R-NEXT: the next region, else the next page's first; the last region of the
// book stays put.
constexpr Spot next(const Spot at, const int count, const uint32_t pageCount) {
  const int here = resolve(at.region, count);
  if (here + 1 < count) return Spot{at.page, here + 1};
  if (at.page + 1 < pageCount) return Spot{at.page + 1, 0};
  return Spot{at.page, here};
}

// R-PREV: the previous region, else the previous page's last.
constexpr Spot prev(const Spot at, const int count) {
  const int here = resolve(at.region, count);
  if (here > 0) return Spot{at.page, here - 1};
  if (at.page > 0) return Spot{at.page - 1, LAST};
  return Spot{at.page, here};
}

// L-NEXT and L-PREV: a whole page on or back, at its first region.
constexpr Spot nextPage(const Spot at, const uint32_t pageCount) {
  return at.page + 1 < pageCount ? Spot{at.page + 1, 0} : at;
}
constexpr Spot prevPage(const Spot at) { return at.page > 0 ? Spot{at.page - 1, 0} : at; }

// The frame panel A draws around `region` (page at `origin`): `gap` pixels
// outside it, kept inside `bounds`.
constexpr Rect frameAround(const Rect& region, const int originX, const int originY, const int gap,
                           const Rect& bounds) {
  int x0 = region.x + originX - gap;
  int y0 = region.y + originY - gap;
  int x1 = region.right() + originX + gap;
  int y1 = region.bottom() + originY + gap;
  if (x0 < bounds.x) x0 = bounds.x;
  if (y0 < bounds.y) y0 = bounds.y;
  if (x1 > bounds.right()) x1 = bounds.right();
  if (y1 > bounds.bottom()) y1 = bounds.bottom();
  return Rect{x0, y0, x1 - x0, y1 - y0};
}

}  // namespace loupe
