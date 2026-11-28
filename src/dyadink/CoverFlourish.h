#pragma once

#include <cstdint>
#include <initializer_list>

#include "SharpLcd.h"
#include "pet.h"

// dip-q1f.32: the closing flourish, a short animation on the cover display as
// the lid shuts, ending on the display state the plain path leaves. The
// display takes whole rows only and cannot be read back, so a flourish is a
// sequence of steps: runs of rows built from the final frame's rows (masked,
// or with a shape drawn in), then a pause. Rows below `Setup::rows` are left
// alone: the clock band is drawn over them afterwards. The cover pet stays
// drawn in every row written over its strip, but in Pet's own hop. Pure: the
// firmware gives it the frame file and the display (CoverDisplay.cpp), the
// tests a fake.
namespace cover_flourish {

// The setting's values, in its options' order (SETTINGS.coverFlourish). The
// value is stored in the settings: add a kind at the end, never reorder, and
// a removed kind keeps its value (2 was Page, now Curtain).
enum Kind : uint8_t { OFF = 0, RIBBON, CURTAIN, IRIS, INK, PET, KIND_COUNT };

constexpr int WIDTH = sharp_lcd::WIDTH;
constexpr int HEIGHT = sharp_lcd::HEIGHT;
constexpr int ROW_BYTES = sharp_lcd::ROW_BYTES;
constexpr int BURST_ROWS = 8;  // rows the caller's burst buffer holds (CoverDisplay.cpp's LINES_PER_BURST)

// The budget for any flourish, rows written and time taken by the model below.
constexpr int MAX_ROWS = 3 * HEIGHT;
constexpr int MAX_MS = 600;
// One row by the model: 44 bytes at 1 MHz (352 us), a share of its burst's
// tail and select timing, and its read from the SD card; rounded up.
constexpr int ROW_US = 400;

constexpr int modelMs(const int rows, const int pauseMs) { return rows * ROW_US / 1000 + pauseMs; }
constexpr bool fits(const int rows, const int pauseMs) { return rows <= MAX_ROWS && modelMs(rows, pauseMs) <= MAX_MS; }

// The real-time cap: past it the firmware's frame reads fail, so the
// flourish stops and the frame is streamed plainly.
constexpr unsigned long DEADLINE_MS = 900;
constexpr bool pastDeadline(const unsigned long startMs, const unsigned long nowMs) {
  return nowMs - startMs > DEADLINE_MS;
}

// The cover pet as it is drawn: its poses, its pose and its floor. No pet
// when `frames` is null.
struct Pet {
  const uint8_t* frames = nullptr;  // PET_FRAMES poses, as cover_pet draws them
  pet_pose pose{};
  int floor = 0;  // the display row under its feet
};

// What the flourish works through. A frame row is ROW_BYTES, 1 = white.
class Io {
 public:
  // Row `row` of the frame the flourish ends on; false when it cannot be read.
  virtual bool frameRow(int row, uint8_t* out) = 0;
  // Display rows [first, first + count), consecutive, ROW_BYTES each.
  virtual bool writeRows(int first, int count, const uint8_t* rows) = 0;
  virtual void wait(int ms) = 0;

 protected:
  ~Io() = default;
};

// The flourish for a sleep: only when the lid has closed, and Pet only with a
// pet on the display. Anything else, an unknown value included, is OFF.
constexpr Kind pick(const int setting, const bool lidClosed, const bool petOnDisplay) {
  if (!lidClosed || setting <= OFF || setting >= KIND_COUNT) return OFF;
  if (setting == PET && !petOnDisplay) return OFF;
  return static_cast<Kind>(setting);
}

// The flourishes play() draws the frame with (all but OFF).
constexpr bool drawsFrame(const Kind kind) { return kind >= RIBBON && kind <= PET; }

namespace detail {
inline void setPixel(uint8_t* row, const int x, const bool white) {
  if (x < 0 || x >= WIDTH) return;
  const auto bit = static_cast<uint8_t>(0x80 >> (x & 7));
  if (white) {
    row[x >> 3] |= bit;
  } else {
    row[x >> 3] &= static_cast<uint8_t>(~bit);
  }
}

inline bool isWhite(const uint8_t* row, const int x) { return (row[x >> 3] >> (7 - (x & 7))) & 1; }

// Gathers rows into bursts of consecutive rows, as the display takes them,
// with the pet, when given, drawn into the rows over its floor.
class Burst {
 public:
  Burst(Io& io, uint8_t* buffer, const Pet* pet = nullptr) : io(io), buffer(buffer), pet(pet) {}

  // The frame's row `row`, to draw over; null once anything has failed.
  uint8_t* frameRow(const int row) {
    if (count > 0 && (row != first + count || count == BURST_ROWS)) send();
    if (failed) return nullptr;
    if (count == 0) first = row;
    uint8_t* out = buffer + count * ROW_BYTES;
    if (!io.frameRow(row, out)) {
      failed = true;
      return nullptr;
    }
    ++count;
    return out;
  }

  bool send() {
    if (count > 0 && !failed) {
      if (pet) {
        const int top = pet->floor - PET_HEIGHT;
        for (int i = 0; i < count; ++i) {
          uint8_t* row = buffer + i * ROW_BYTES;
          if (first + i >= top && first + i < pet->floor)
            pet_strip_line(pet->frames, &pet->pose, first + i - top, row, row);
        }
      }
      if (!io.writeRows(first, count, buffer)) failed = true;
    }
    count = 0;
    return !failed;
  }

 private:
  Io& io;
  uint8_t* buffer;
  const Pet* pet;
  int first = 0;
  int count = 0;
  bool failed = false;
};

// The frame's rows [from, to) as they are, top down.
inline bool plainDown(Burst& burst, const int from, const int to) {
  for (int r = from; r < to; ++r) {
    if (!burst.frameRow(r)) return false;
  }
  return burst.send();
}
}  // namespace detail

// ---- Ribbon: a bookmark ribbon drops down the cover to the reader's place,
// the frame revealed down to its end and below; it holds, then is drawn back
// up out of the top. ----
constexpr int RIBBON_LEFT = 256;  // display columns [RIBBON_LEFT, +RIBBON_WIDTH): the fore-edge side
constexpr int RIBBON_WIDTH = 24;
constexpr int RIBBON_EDGE = 2;       // white each side, so it reads on a dark cover
constexpr int RIBBON_NOTCH = 14;     // rows of the swallowtail cut at its end
constexpr int RIBBON_SHORTEST = 48;  // its end at 0 %
constexpr int RIBBON_BAND = 32;      // rows a withdraw step uncovers
constexpr int RIBBON_HOLD_MS = 160;

// The row below the ribbon's end, for `progress` 0 to 100 through the book;
// any other value (not known) puts it two thirds of the way.
constexpr int ribbonEnd(const int progress, const int rows) {
  const int span = rows - RIBBON_SHORTEST;
  if (progress < 0 || progress > 100) return RIBBON_SHORTEST + span * 2 / 3;
  return RIBBON_SHORTEST + span * progress / 100;
}

// The ribbon over display row `row` of a ribbon ending above row `end`; the
// swallowtail only when `notched`.
inline void drawRibbon(uint8_t* out, const int row, const int end, const bool notched) {
  if (row >= end) return;
  const int fromEnd = end - row;  // 1 on its last row
  const int cut = notched && fromEnd <= RIBBON_NOTCH ? (RIBBON_NOTCH - fromEnd) * RIBBON_WIDTH / 2 / RIBBON_NOTCH : 0;
  for (int i = 0; i < RIBBON_EDGE; ++i) {
    detail::setPixel(out, RIBBON_LEFT - 1 - i, true);
    detail::setPixel(out, RIBBON_LEFT + RIBBON_WIDTH + i, true);
  }
  const int middle = RIBBON_LEFT + RIBBON_WIDTH / 2;
  for (int x = RIBBON_LEFT; x < RIBBON_LEFT + RIBBON_WIDTH; ++x) {
    const int fromMiddle = x < middle ? middle - 1 - x : x - middle;
    if (fromMiddle >= cut) {
      detail::setPixel(out, x, false);
    } else if (fromMiddle == cut - 1) {
      detail::setPixel(out, x, true);  // the cut's white edge
    }
  }
}

// ---- Curtain: a dark curtain with a scalloped hem drops from the top over
// the picture, then rises on the frame. ----
constexpr int CURTAIN_SCALLOP = 8;                    // rows of scallops at the hem's foot, each 16 px wide
constexpr int CURTAIN_HEM = CURTAIN_SCALLOP + 3 + 3;  // the scallops, a black band, a white trim
constexpr int CURTAIN_PLEAT = 48;                     // columns between the folds' light lines
constexpr int CURTAIN_HOLD_MS = 40;

// Row `row` of a curtain whose hem ends above row `bottom`; rows from `bottom`
// down are left as they are (the frame).
inline void curtainRow(uint8_t* out, const int row, const int bottom) {
  const int fromBottom = bottom - row;  // 1 on the scallops' last row
  if (fromBottom <= 0) return;
  for (int x = 0; x < WIDTH; ++x) {
    if (fromBottom <= CURTAIN_SCALLOP) {
      // Half discs hanging from the band: black, ringed in white 3 px wide.
      const int dx = 2 * (x % 16) - 15;
      const int dy = 2 * (CURTAIN_SCALLOP - fromBottom) + 1;
      const int d = dx * dx + dy * dy;  // four times the squared distance
      if (d < 4 * 5 * 5) {
        detail::setPixel(out, x, false);
      } else if (d < 4 * 8 * 8) {
        detail::setPixel(out, x, true);
      }
    } else if (fromBottom <= CURTAIN_SCALLOP + 3) {
      detail::setPixel(out, x, false);
    } else if (fromBottom <= CURTAIN_HEM) {
      detail::setPixel(out, x, true);  // the trim
    } else {
      // The cloth: black, with a fold's faint sheen, a quarter of its dots, every CURTAIN_PLEAT columns.
      const int inFold = x % CURTAIN_PLEAT;
      detail::setPixel(out, x, inFold >= 20 && inFold < 28 && ((x + 2 * row) & 3) == 0);
    }
  }
}

// At most the rows a curtain moving `step` rows at a time writes over `rows`
// rows: each step past the first rewrites the hem it leaves, down and up.
constexpr int curtainRows(const int rows, const int step) {
  return 2 * (rows + ((rows + step - 1) / step - 1) * CURTAIN_HEM);
}

// The smallest step, so the finest motion, that fits the budget.
constexpr int curtainStep(const int rows) {
  for (const int step : {24, 32, 40, 48, 64}) {
    if (fits(curtainRows(rows, step), CURTAIN_HOLD_MS)) return step;
  }
  return 96;
}

// ---- Iris: black closes in from the top and bottom to a small circle on
// the frame at the centre, which opens wider, then the whole frame opens out
// from the middle. ----
constexpr int IRIS_CLOSED = 40;   // the small circle's radius
constexpr int IRIS_OPEN = 100;    // the wider one's
constexpr int IRIS_RING = 2;      // white round the circle's edge
constexpr int IRIS_BAND = 16;     // rows a closing or opening step writes at each end
constexpr int IRIS_HOLD_MS = 60;  // on the small circle

// Row `row` of an iris of `radius` centred on display row `centre`: the frame
// inside, a white ring, black outside.
inline void irisRow(uint8_t* out, const int row, const int centre, const int radius) {
  const int dy = row - centre;
  const int inner = radius * radius;
  const int outer = (radius + IRIS_RING) * (radius + IRIS_RING);
  for (int x = 0; x < WIDTH; ++x) {
    const int dx = 2 * x + 1 - WIDTH;  // twice the distance from the centre line, between columns
    const int d = (dx * dx) / 4 + dy * dy;
    if (d < inner) continue;
    detail::setPixel(out, x, d < outer);
  }
}

// ---- Ink: the whole frame, then again, its black pixels let through an
// ordered dither that thins each pass, so it develops from light to dark. ----
constexpr int INK_PAUSE_MS = 30;
constexpr uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

constexpr int inkPasses(const int rows) { return fits(3 * rows, 2 * INK_PAUSE_MS) ? 3 : 2; }

// The black pixels pass `pass` of `passes` shows, in sixteenths: a quarter,
// half, then all; or a quarter, then all.
constexpr int inkLevel(const int pass, const int passes) {
  if (pass >= passes - 1) return 16;
  return passes == 3 ? 4 * (pass + 1) : 4;
}

// Whether pass `pass` of `passes` shows a black frame pixel at (x, y).
constexpr bool inkShows(const int x, const int y, const int pass, const int passes) {
  return BAYER[y & 3][x & 3] < inkLevel(pass, passes);
}

inline void inkRow(uint8_t* out, const int row, const int pass, const int passes) {
  for (int x = 0; x < WIDTH; ++x) {
    if (!detail::isWhite(out, x) && !inkShows(x, row, pass, passes)) detail::setPixel(out, x, true);
  }
}

// What a flourish works on.
struct Setup {
  Kind kind = OFF;
  int rows = HEIGHT;  // the frame's rows it draws, [0, rows)
  int progress = -1;  // Ribbon: 0 to 100 through the book, -1 when not known
  Pet pet;            // the pet kept drawn over its floor; Pet's own hop moves it instead
};

// The pet to keep drawn: none for Pet, which hops it in after the stream, or
// one whose strip is not wholly in the rows drawn.
inline const Pet* keptPet(const Setup& s) {
  const Pet& p = s.pet;
  return s.kind != PET && p.frames && p.floor >= PET_HEIGHT && p.floor <= s.rows ? &p : nullptr;
}

inline bool ribbon(const Setup& s, Io& io, uint8_t* buffer) {
  detail::Burst burst(io, buffer, keptPet(s));
  const int end = ribbonEnd(s.progress, s.rows);
  for (int r = 0; r < s.rows; ++r) {
    uint8_t* out = burst.frameRow(r);
    if (!out) return false;
    drawRibbon(out, r, end, true);
  }
  if (!burst.send()) return false;
  io.wait(RIBBON_HOLD_MS);
  for (int to = end; to > 0; to -= RIBBON_BAND) {
    const int from = to > RIBBON_BAND ? to - RIBBON_BAND : 0;
    if (!detail::plainDown(burst, from, to)) return false;
  }
  return true;
}

inline bool curtain(const Setup& s, Io& io, uint8_t* buffer) {
  detail::Burst burst(io, buffer, keptPet(s));
  const int step = curtainStep(s.rows);
  // Down: the cloth's new rows to the hem first, then the old hem made cloth,
  // so a hem is always on show.
  for (int last = 0; last < s.rows;) {
    const int bottom = last + step < s.rows ? last + step : s.rows;
    for (int r = last; r < bottom; ++r) {
      uint8_t* out = burst.frameRow(r);
      if (!out) return false;
      curtainRow(out, r, bottom);
    }
    if (!burst.send()) return false;
    for (int r = last > CURTAIN_HEM ? last - CURTAIN_HEM : 0; r < last; ++r) {
      uint8_t* out = burst.frameRow(r);
      if (!out) return false;
      curtainRow(out, r, bottom);
    }
    if (!burst.send()) return false;
    last = bottom;
  }
  io.wait(CURTAIN_HOLD_MS);
  // Up: top down through each step, so the new hem shows before the old goes.
  for (int last = s.rows; last > 0;) {
    const int bottom = last > step ? last - step : 0;
    for (int r = bottom > CURTAIN_HEM ? bottom - CURTAIN_HEM : 0; r < last; ++r) {
      uint8_t* out = burst.frameRow(r);
      if (!out) return false;
      curtainRow(out, r, bottom);
    }
    if (!burst.send()) return false;
    last = bottom;
  }
  return true;
}

// Rows [from, to) in bands from the middle row `centre` outward, an upper
// band then a lower one, each band top down, with an iris of `radius` (0: the
// plain frame).
inline bool irisOut(detail::Burst& burst, const int from, const int to, const int centre, const int radius) {
  for (int up = centre, down = centre; up > from || down < to;) {
    const int top = up - IRIS_BAND > from ? up - IRIS_BAND : from;
    for (int r = top; r < up; ++r) {
      uint8_t* out = burst.frameRow(r);
      if (!out) return false;
      if (radius > 0) irisRow(out, r, centre, radius);
    }
    if (!burst.send()) return false;
    up = top;
    const int bottom = down + IRIS_BAND < to ? down + IRIS_BAND : to;
    for (int r = down; r < bottom; ++r) {
      uint8_t* out = burst.frameRow(r);
      if (!out) return false;
      if (radius > 0) irisRow(out, r, centre, radius);
    }
    if (!burst.send()) return false;
    down = bottom;
  }
  return true;
}

inline bool iris(const Setup& s, Io& io, uint8_t* buffer) {
  detail::Burst burst(io, buffer, keptPet(s));
  const int centre = s.rows / 2;
  // Closing: a band from the top, then one from the bottom, until they meet.
  for (int top = 0, bottom = s.rows; top < bottom;) {
    const int topEnd = top + IRIS_BAND < bottom ? top + IRIS_BAND : bottom;
    for (int r = top; r < topEnd; ++r) {
      uint8_t* out = burst.frameRow(r);
      if (!out) return false;
      irisRow(out, r, centre, IRIS_CLOSED);
    }
    if (!burst.send()) return false;
    top = topEnd;
    const int bottomStart = bottom - IRIS_BAND > top ? bottom - IRIS_BAND : top;
    for (int r = bottomStart; r < bottom; ++r) {
      uint8_t* out = burst.frameRow(r);
      if (!out) return false;
      irisRow(out, r, centre, IRIS_CLOSED);
    }
    if (!burst.send()) return false;
    bottom = bottomStart;
  }
  io.wait(IRIS_HOLD_MS);
  const int reach = IRIS_OPEN + IRIS_RING;
  const int from = centre - reach > 0 ? centre - reach : 0;
  const int to = centre + reach < s.rows ? centre + reach : s.rows;
  return irisOut(burst, from, to, centre, IRIS_OPEN) && irisOut(burst, 0, s.rows, centre, 0);
}

inline bool ink(const Setup& s, Io& io, uint8_t* buffer) {
  detail::Burst burst(io, buffer, keptPet(s));
  const int passes = inkPasses(s.rows);
  for (int pass = 0; pass < passes; ++pass) {
    if (pass > 0) io.wait(INK_PAUSE_MS);
    for (int r = 0; r < s.rows; ++r) {
      uint8_t* out = burst.frameRow(r);
      if (!out) return false;
      inkRow(out, r, pass, passes);
    }
    if (!burst.send()) return false;
  }
  return true;
}

// Plays a flourish (drawsFrame) over the frame's rows [0, s.rows), leaving
// them as the frame; Pet's is the plain stream, its hop follows (hop()).
// `buffer` holds BURST_ROWS rows. False when a row could not be read or
// written (the display is then part way), or for OFF.
inline bool play(const Setup& s, Io& io, uint8_t* buffer) {
  if (s.rows < RIBBON_SHORTEST || s.rows > HEIGHT) return false;
  switch (s.kind) {
    case RIBBON:
      return ribbon(s, io, buffer);
    case CURTAIN:
      return curtain(s, io, buffer);
    case IRIS:
      return iris(s, io, buffer);
    case INK:
      return ink(s, io, buffer);
    case PET: {
      detail::Burst burst(io, buffer);
      return detail::plainDown(burst, 0, s.rows);
    }
    default:
      return false;
  }
}

// ---- Pet: after the frame's rows are streamed plainly (play()), the cover
// pet hops along its floor to where it is drawn next, the frame's rows put
// back behind it each step. ----
constexpr int HOP_STEPS = 4;                          // the last is where it stays
constexpr int HOP_STRIDE = 15;                        // display columns a step
constexpr int HOP_RISE[HOP_STEPS] = {12, 22, 12, 0};  // rows off the floor
constexpr int HOP_TOP = 22;                           // the highest rise: rows above the strip each step rewrites
static_assert(HOP_RISE[0] <= HOP_TOP && HOP_RISE[1] <= HOP_TOP && HOP_RISE[2] <= HOP_TOP && HOP_RISE[3] == 0,
              "every step within the rows it rewrites, the last on the floor");
constexpr int HOP_PAUSE_MS = 70;
constexpr int HOP_ROWS = PET_HEIGHT + HOP_TOP;

// The pose of step `step`: on its way in from the side with room, walking,
// facing the way it goes; the last step is `end` itself.
inline pet_pose hopPose(const pet_pose& end, const int step) {
  if (step >= HOP_STEPS - 1) return end;
  const int run = (HOP_STEPS - 1) * HOP_STRIDE;
  const bool fromLeft = end.x - run >= 0;
  const int back = (HOP_STEPS - 1 - step) * HOP_STRIDE;
  int x = fromLeft ? end.x - back : end.x + back;
  if (x < 0) x = 0;
  if (x > PET_LCD_WIDTH - PET_WIDTH) x = PET_LCD_WIDTH - PET_WIDTH;
  pet_pose p{};
  p.frame = static_cast<uint8_t>(step % 2 == 0 ? PET_FRAME_WALK_A : PET_FRAME_WALK_B);
  p.flip = static_cast<uint8_t>(fromLeft ? 0 : 1);
  p.x = static_cast<int16_t>(x);
  return p;
}

// The display rows a hop step rewrites: [hopFirst, floor).
constexpr int hopFirst(const int floor) { return floor - HOP_ROWS > 0 ? floor - HOP_ROWS : 0; }

// Plays the hop over the frame already on the display, to `h.pose`; its last
// step leaves the pet's rows as cover_pet::draw would. False when a row could
// not be read or written (the rows over the floor may then hold part of a step).
inline bool hop(const Pet& h, Io& io, uint8_t* buffer) {
  if (!h.frames || h.floor < PET_HEIGHT || h.floor > HEIGHT) return false;
  detail::Burst burst(io, buffer);
  for (int step = 0; step < HOP_STEPS; ++step) {
    if (step > 0) io.wait(HOP_PAUSE_MS);
    const pet_pose pose = hopPose(h.pose, step);
    const int spriteTop = h.floor - PET_HEIGHT - HOP_RISE[step];
    for (int r = hopFirst(h.floor); r < h.floor; ++r) {
      uint8_t* out = burst.frameRow(r);
      if (!out) return false;
      pet_strip_line(h.frames, &pose, r - spriteTop, out, out);
    }
    if (!burst.send()) return false;
  }
  return true;
}

}  // namespace cover_flourish
