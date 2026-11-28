#pragma once

// The cover's dust as first written (dip-q1f.35), one row at a time with no
// work kept between rows: the reference the faster CoverDust.cpp must match
// pixel for pixel. Test code only.
#include <cmath>
#include <cstdint>

#include "dyadink/SharpLcd.h"

namespace cover_dust_reference {

constexpr int WIDTH = sharp_lcd::WIDTH;
constexpr int HEIGHT = sharp_lcd::HEIGHT;
constexpr int ROW_BYTES = sharp_lcd::ROW_BYTES;
constexpr int32_t NO_DAY = -1;  // reading_log::NO_DAY

// Days without reading. The first day with dust is the cover pet's first
// mopey one (pet_mood in ulp/pet.c), so the two agree.
constexpr int FIRST_DAY = 3;
constexpr int COBWEB_DAY = 7;
constexpr int LAST_DAY = 21;

// Whole days from the last reading day to `today`, at most LAST_DAY: none
// when either is unknown, or the clock reads that day or earlier (set back).
inline int daysUnread(const int32_t lastReadDay, const int32_t today) {
  if (lastReadDay < 0 || today < 0 || today <= lastReadDay) return 0;
  const int32_t days = today - lastReadDay;
  return days > LAST_DAY ? LAST_DAY : static_cast<int>(days);
}

// How thick the dust is after `days` without reading: 0 for none, then 1 on
// FIRST_DAY, one more each day, up to MAX_LEVEL on LAST_DAY and after.
constexpr int MAX_LEVEL = LAST_DAY - FIRST_DAY + 1;
constexpr int level(const int days) {
  return days < FIRST_DAY ? 0 : days >= LAST_DAY ? MAX_LEVEL : days - FIRST_DAY + 1;
}
constexpr int COBWEB_LEVEL = level(COBWEB_DAY);

struct Rows {
  int first;
  int count;
};
constexpr int MAX_CLEAR = 4;

// What to draw over a frame: the level, a seed (the same seed, the same dust)
// and the rows to leave as the frame has them.
struct Overlay {
  int level = 0;  // 0 draws nothing
  uint32_t seed = 0;
  Rows clear[MAX_CLEAR] = {};
  int clearCount = 0;
};

// Leaves rows [first, first + count) free of dust. With no room left for
// them, the overlay draws nothing rather than draw in rows another owns.
inline void keepClear(Overlay& o, const int first, const int count) {
  if (count <= 0) return;
  if (o.clearCount >= MAX_CLEAR) {
    o.level = 0;
    return;
  }
  o.clear[o.clearCount++] = Rows{first, count};
}

inline bool keptClear(const Overlay& o, const int row) {
  for (int i = 0; i < o.clearCount && i < MAX_CLEAR; ++i) {
    if (row >= o.clear[i].first && row - o.clear[i].first < o.clear[i].count) return true;
  }
  return false;
}

namespace detail {
// murmur3's finaliser.
constexpr uint32_t mix(uint32_t h) {
  h ^= h >> 16;
  h *= 0x85EBCA6Bu;
  h ^= h >> 13;
  h *= 0xC2B2AE35u;
  h ^= h >> 16;
  return h;
}

constexpr uint32_t hash(const uint32_t seed, const uint32_t salt, const int a, const int b) {
  return mix(mix(seed ^ salt * 0x9E3779B1u) ^ mix(static_cast<uint32_t>(a) * 0x85EBCA77u + static_cast<uint32_t>(b)));
}

constexpr uint32_t SALT_SPECK = 1, SALT_SHAPE = 2, SALT_CLUMP = 3, SALT_SPOKE = 4, SALT_RING = 5, SALT_TORN = 6;

inline void ink(uint8_t* out, const int x) {
  if (x >= 0 && x < WIDTH) out[x >> 3] &= static_cast<uint8_t>(~(0x80u >> (x & 7)));
}

// Specks: at most one in each 8x8 cell. A cell's speck shows once the level
// brings the cell's chance over its own draw, so a speck, once there, stays.
// The chance is highest at the edges and corners, and a smooth random field
// gathers the specks in clumps; the specks grow bigger towards the edges.
constexpr int CELL = 8;
constexpr int CELLS_ACROSS = WIDTH / CELL;
constexpr int EDGE_REACH = 64;      // px over which the sides and bottom thicken
constexpr int TOP_REACH = 96;       // dust settles from above: the top thickens further in
constexpr int MIDDLE_DENSITY = 60;  // of 1024: a cell's chance of a speck at the limit, mid-page
constexpr int EDGE_DENSITY = 1024;  // and at an edge
constexpr int CLUMP = 48;           // px between the clumping field's points

// A speck's shape: up to 8x7 px, each row's pixels from the MSB (left). Every
// pixel is in a 2x2 block of the shape's own.
struct Shape {
  uint8_t width, height;
  uint8_t rows[7];
};
constexpr Shape SHAPES[] = {
    {2, 2, {0xC0, 0xC0}},                                // a mote
    {3, 3, {0x60, 0xE0, 0xE0}},                          // grains, a corner off each
    {3, 3, {0xC0, 0xE0, 0xE0}},                          //
    {3, 3, {0xE0, 0xE0, 0x60}},                          //
    {3, 3, {0xE0, 0xE0, 0xC0}},                          //
    {4, 4, {0x60, 0xF0, 0xF0, 0x60}},                    // a round one
    {6, 5, {0x60, 0xF0, 0xF8, 0x3C, 0x3C}},              // fluff
    {5, 6, {0x60, 0xF0, 0xF0, 0x78, 0x38, 0x18}},        //
    {6, 6, {0x30, 0x78, 0xF8, 0xF8, 0x7C, 0x6C}},        //
    {7, 7, {0xC0, 0xE0, 0x70, 0x38, 0x1C, 0x0E, 0x06}},  // fibres
    {7, 7, {0x06, 0x0E, 0x1C, 0x38, 0x70, 0xE0, 0xC0}},  //
};
enum { MOTE = 0, GRAIN = 1, GRAINS = 4, ROUND = 5, FLUFF = 6, FLUFFS = 3, FIBRE = 9, FIBRES = 2 };

// 0..256: how near a point is to an edge, 256 at the edge, falling off as a square.
constexpr int nearness(const int distance, const int reach) {
  return distance >= reach ? 0 : (reach - distance) * (reach - distance) * 256 / (reach * reach);
}

// 0..256 for the cell's centre: how near the edges it is, corners most.
inline int cellEdge(const int cx, const int cy) {
  const int x = cx * CELL + CELL / 2, y = cy * CELL + CELL / 2;
  const int across = nearness(x < WIDTH - x ? x : WIDTH - x, EDGE_REACH);
  const int fromTop = y * EDGE_REACH / TOP_REACH;  // the top's reach, on the others' scale
  const int down = nearness(fromTop < HEIGHT - y ? fromTop : HEIGHT - y, EDGE_REACH);
  return 256 - (256 - across) * (256 - down) / 256;
}

// Of 256, 16..781: a smooth random field cubed, so
// most of the page has few specks and its clumps many.
inline int clumping(const uint32_t seed, const int cx, const int cy) {
  const int x = cx * CELL + CELL / 2, y = cy * CELL + CELL / 2;
  const int gx = x / CLUMP, gy = y / CLUMP;
  const int fx = x % CLUMP, fy = y % CLUMP;
  const auto at = [seed](const int i, const int j) { return static_cast<int>(hash(seed, SALT_CLUMP, i, j) & 0xFF); };
  const int top = at(gx, gy) * (CLUMP - fx) + at(gx + 1, gy) * fx;
  const int bottom = at(gx, gy + 1) * (CLUMP - fx) + at(gx + 1, gy + 1) * fx;
  const int v = (top * (CLUMP - fy) + bottom * fy) / (CLUMP * CLUMP);  // 0..255
  return 16 + 3 * (v * v / 255) * v / 255;
}
constexpr int CLUMP_MOST = 16 + 3 * 255;

// Of 1 << 20: density/1024 x clump/256 x level/MAX_LEVEL.
constexpr uint32_t chance(const int density, const int clump, const int level) {
  return static_cast<uint32_t>(density) * static_cast<uint32_t>(clump) * static_cast<uint32_t>(level) * 4 /
         static_cast<uint32_t>(MAX_LEVEL);
}

// A speck's shape by a draw of 0..999: motes and grains mid-page, and
// round specks, fluff and fibres more often towards the edges.
inline int shapeFor(const int pick, const int edge) {
  const int round = 100 + 150 * edge / 256;
  const int fluff = 220 * edge / 256;
  const int fibre = 80 * edge / 256;
  const int mote = (1000 - round - fluff - fibre) * 45 / 100;
  if (pick < mote) return MOTE;
  if (pick < 1000 - round - fluff - fibre) return GRAIN + pick % GRAINS;
  if (pick < 1000 - fluff - fibre) return ROUND;
  if (pick < 1000 - fibre) return FLUFF + pick % FLUFFS;
  return FIBRE + pick % FIBRES;
}

// The speck in cell (cx, cy), if any, on display row `y` of that cell row.
inline void speckRow(const uint32_t seed, const int level, const int cx, const int cy, const int y, uint8_t* out) {
  const uint32_t draw = hash(seed, SALT_SPECK, cx, cy) & 0xFFFFF;
  const int edge = cellEdge(cx, cy);
  const int density = MIDDLE_DENSITY + (EDGE_DENSITY - MIDDLE_DENSITY) * edge / 256;
  if (draw >= chance(density, CLUMP_MOST, level)) return;  // even the thickest clump leaves it out
  if (draw >= chance(density, clumping(seed, cx, cy), level)) return;
  const uint32_t pick = hash(seed, SALT_SHAPE, cx, cy);
  const Shape& shape = SHAPES[shapeFor(static_cast<int>(pick % 1000), edge)];
  const int ox = static_cast<int>((pick >> 12) % static_cast<uint32_t>(CELL - shape.width + 1));
  const int oy = static_cast<int>((pick >> 20) % static_cast<uint32_t>(CELL - shape.height + 1));
  const int r = y - cy * CELL - oy;
  if (r < 0 || r >= shape.height) return;
  for (int c = 0; c < shape.width; ++c) {
    if (shape.rows[r] & (0x80 >> c)) ink(out, cx * CELL + ox + c);
  }
}

// Cobwebs, one from each top corner, in the corner's own frame: u along the
// top edge away from it, v down the side. Spokes fan out from the corner;
// strands at fixed radii sag between them, and between the outer spokes and
// the edges. The web reaches further each day, and a strand shows once both
// its ends are on spokes that reach it.
constexpr int SPOKES = 3;
constexpr int RINGS = 4;
constexpr float RING_RADII[RINGS] = {26, 48, 71, 94};
constexpr float WEB_MIN = 40;          // px from the corner on the first cobweb day
constexpr float WEB_MAX = 100;         // and at the limit
constexpr float SPOKE_RADIUS = 0.75f;  // how far from a spoke the 2x2 brush's centre goes down
constexpr float STRAND_RADIUS = 0.6f;
constexpr float SAG = 0.15f;     // a strand's middle, pulled towards the corner
constexpr float EDGE_INSET = 2;  // where strands meet an edge, clear of it so none is cut thin
constexpr float DEGREE = 3.14159265f / 180;

inline float webReach(const int level) {
  if (level < COBWEB_LEVEL) return 0;
  return WEB_MIN +
         (WEB_MAX - WEB_MIN) * static_cast<float>(level - COBWEB_LEVEL) / static_cast<float>(MAX_LEVEL - COBWEB_LEVEL);
}

inline float unit(const uint32_t h) { return static_cast<float>(h & 0xFFFF) / 65535.0f; }

struct Point {
  float u, v;
};

// Ray `i` of a corner's web: 0 and SPOKES + 1 are the edges, 1..SPOKES spokes.
inline Point rayDirection(const uint32_t seed, const int corner, const int i) {
  if (i == 0) return {1, 0};
  if (i == SPOKES + 1) return {0, 1};
  const float angle =
      (90.0f * static_cast<float>(i) / (SPOKES + 1) + (unit(hash(seed, SALT_SPOKE, corner, i)) - 0.5f) * 6.0f) * DEGREE;
  return {std::cos(angle), std::sin(angle)};
}

// How far spoke `i` reaches at `reach`; the edges reach as far as the web.
inline float rayLength(const uint32_t seed, const int corner, const int i, const float reach) {
  if (i == 0 || i == SPOKES + 1) return reach;
  return reach * (0.8f + 0.2f * unit(hash(seed, SALT_SPOKE, corner, i + 16)));
}

// The point `r` out along ray `i`.
inline Point rayPoint(const Point d, const int i, const float r) {
  if (i == 0) return {r, EDGE_INSET};
  if (i == SPOKES + 1) return {EDGE_INSET, r};
  return {d.u * r, d.v * r};
}

inline float strandRadius(const uint32_t seed, const int corner, const int ray, const int ring) {
  return RING_RADII[ring] * (0.92f + 0.16f * unit(hash(seed, SALT_RING, corner, ray * 8 + ring)));
}

// Corner-local column `i` as a display column.
inline int column(const int corner, const int i) { return corner == 0 ? i : WIDTH - 1 - i; }

// A web's line: a strand's straight run from a to b, or a spoke from the
// corner along unit direction d, as far as `length`. A spoke's ends are flat,
// so a longer spoke covers every pixel of a shorter one.
struct Line {
  bool spoke;
  Point a, b;    // a strand's run
  Point d;       // a spoke's direction
  float length;  // and reach
};

// Whether the brush goes down at (u, v): within the line's radius.
inline bool hits(const Line& line, const float u, const float v) {
  if (line.spoke) {
    const float r = SPOKE_RADIUS;
    const float across = u * line.d.v - v * line.d.u, along = u * line.d.u + v * line.d.v;
    return across >= -r && across <= r && along >= -r && along <= line.length;
  }
  const float r = STRAND_RADIUS;
  const float du = line.b.u - line.a.u, dv = line.b.v - line.a.v;
  const float length2 = du * du + dv * dv;
  float t = length2 > 0 ? ((u - line.a.u) * du + (v - line.a.v) * dv) / length2 : 0;
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  const float eu = line.a.u + t * du - u, ev = line.a.v + t * dv - v;
  return eu * eu + ev * ev <= r * r;
}

// Row `y` of `line`, drawn with a 2x2 brush so no strand is thinner than
// 2 px. The brush's block (i, j) covers columns i, i + 1 and rows j, j + 1
// and is centred on the point (i + 1, j + 1); row y is covered by the blocks
// of rows y - 1 and y. Only blocks wholly on the display are drawn, so the
// edge never cuts one in half.
inline void lineRow(const Line& line, const int corner, const int y, uint8_t* out) {
  float uFrom, uTo;
  const float fy = static_cast<float>(y);
  if (line.spoke) {
    if (fy > line.d.v * line.length + SPOKE_RADIUS + 1) return;
    const float middle = (fy + 0.5f) * line.d.u / line.d.v, spread = (SPOKE_RADIUS + 1) / line.d.v;
    uFrom = middle - spread;
    uTo = middle + spread;
  } else {
    if (fy < std::fmin(line.a.v, line.b.v) - STRAND_RADIUS - 1 ||
        fy > std::fmax(line.a.v, line.b.v) + STRAND_RADIUS + 1) {
      return;
    }
    uFrom = std::fmin(line.a.u, line.b.u) - STRAND_RADIUS;
    uTo = std::fmax(line.a.u, line.b.u) + STRAND_RADIUS;
  }
  const int first = static_cast<int>(std::floor(uFrom)) - 1;
  const int last = static_cast<int>(std::ceil(uTo));
  for (int j = y - 1; j <= y; ++j) {
    if (j < 0 || j > HEIGHT - 2) continue;
    for (int i = first < 0 ? 0 : first; i <= last && i <= WIDTH - 2; ++i) {
      if (!hits(line, static_cast<float>(i + 1), static_cast<float>(j + 1))) continue;
      ink(out, column(corner, i));
      ink(out, column(corner, i + 1));
    }
  }
}

inline void cobwebRow(const uint32_t seed, const int level, const int y, uint8_t* out) {
  const float reach = webReach(level);
  if (reach <= 0 || static_cast<float>(y) > reach + SPOKE_RADIUS + 2) return;
  for (int corner = 0; corner < 2; ++corner) {
    Point dir[SPOKES + 2];
    float length[SPOKES + 2];
    for (int i = 0; i < SPOKES + 2; ++i) {
      dir[i] = rayDirection(seed, corner, i);
      length[i] = rayLength(seed, corner, i, reach);
      if (i > 0 && i <= SPOKES) lineRow(Line{true, {}, {}, dir[i], length[i]}, corner, y, out);
    }
    for (int gap = 0; gap <= SPOKES; ++gap) {
      for (int ring = 0; ring < RINGS; ++ring) {
        if ((hash(seed, SALT_TORN, corner, gap * 8 + ring) & 0xFF) < 20) continue;  // torn
        const float ra = strandRadius(seed, corner, gap, ring), rb = strandRadius(seed, corner, gap + 1, ring);
        if (ra > length[gap] || rb > length[gap + 1]) continue;
        const Point a = rayPoint(dir[gap], gap, ra), b = rayPoint(dir[gap + 1], gap + 1, rb);
        // A quadratic through a, b and the sagged middle, as three straight runs.
        const Point m{(a.u + b.u) * 0.5f * (1 - SAG), (a.v + b.v) * 0.5f * (1 - SAG)};
        const Point c{2 * m.u - (a.u + b.u) * 0.5f, 2 * m.v - (a.v + b.v) * 0.5f};
        Point from = a;
        for (int s = 1; s <= 3; ++s) {
          const float t = static_cast<float>(s) / 3, k = 1 - t;
          const Point to{k * k * a.u + 2 * k * t * c.u + t * t * b.u, k * k * a.v + 2 * k * t * c.v + t * t * b.v};
          lineRow(Line{false, from, to, {}, 0}, corner, y, out);
          from = to;
        }
      }
    }
  }
}
}  // namespace detail

// Draws the dust over display row `row` (ROW_BYTES, as streamed): nothing at
// level 0, in a row kept clear, or for a row off the display.
inline void applyRow(const Overlay& o, const int row, uint8_t out[ROW_BYTES]) {
  if (o.level <= 0 || row < 0 || row >= HEIGHT || keptClear(o, row)) return;
  const int level = o.level > MAX_LEVEL ? MAX_LEVEL : o.level;
  const int cy = row / detail::CELL;
  for (int cx = 0; cx < detail::CELLS_ACROSS; ++cx) detail::speckRow(o.seed, level, cx, cy, row, out);
  detail::cobwebRow(o.seed, level, row, out);
}

}  // namespace cover_dust_reference
