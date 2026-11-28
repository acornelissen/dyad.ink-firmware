#include "CoverDust.h"

#include <cmath>

namespace cover_dust {
namespace detail {
namespace {
constexpr uint32_t hash(const uint32_t seed, const uint32_t salt, const int a, const int b) {
  return mix(mix(seed ^ salt * 0x9E3779B1u) ^ mix(static_cast<uint32_t>(a) * 0x85EBCA77u + static_cast<uint32_t>(b)));
}

constexpr uint32_t SALT_SPECK = 1, SALT_SHAPE = 2, SALT_CLUMP = 3, SALT_SPOKE = 4, SALT_RING = 5, SALT_TORN = 6;

void ink(uint8_t* out, const int x) {
  if (x >= 0 && x < WIDTH) out[x >> 3] &= static_cast<uint8_t>(~(0x80u >> (x & 7)));
}

// --- Specks. A cell's speck shows once the level brings the cell's chance
// over its own draw, so a speck, once there, stays. The chance is highest at
// the edges and corners, and a smooth random field gathers the specks in
// clumps; the specks grow bigger towards the edges.
constexpr int EDGE_REACH = 64;      // px over which the sides and bottom thicken
constexpr int TOP_REACH = 96;       // dust settles from above: the top thickens further in
constexpr int MIDDLE_DENSITY = 60;  // of 1024: a cell's chance of a speck at the limit, mid-page
constexpr int EDGE_DENSITY = 1024;  // and at an edge
constexpr int CLUMP = 48;           // px between the clumping field's points
enum { MOTE = 0, GRAIN = 1, GRAINS = 4, ROUND = 5, FLUFF = 6, FLUFFS = 3, FIBRE = 9, FIBRES = 2 };

// 0..256: how near a point is to an edge, 256 at the edge, falling off as a square.
constexpr int nearness(const int distance, const int reach) {
  return distance >= reach ? 0 : (reach - distance) * (reach - distance) * 256 / (reach * reach);
}

// 0..256 for the cell's centre: how near the edges it is, corners most.
int cellEdge(const int cx, const int cy) {
  const int x = cx * CELL + CELL / 2, y = cy * CELL + CELL / 2;
  const int across = nearness(x < WIDTH - x ? x : WIDTH - x, EDGE_REACH);
  const int fromTop = y * EDGE_REACH / TOP_REACH;  // the top's reach, on the others' scale
  const int down = nearness(fromTop < HEIGHT - y ? fromTop : HEIGHT - y, EDGE_REACH);
  return 256 - (256 - across) * (256 - down) / 256;
}

// Of 256, 16..781: a smooth random field cubed, so most of the page has few
// specks and its clumps many.
int clumping(const uint32_t seed, const int cx, const int cy) {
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
int shapeFor(const int pick, const int edge) {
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

// The specks of cell row `cy`, each as a shape and its place in its cell; a
// speck that would touch a row kept clear is left out.
void decideCellRow(Overlay& o, const int level, const int cy) {
  Work& w = o.work;
  w.cellRow = cy;
  for (int cx = 0; cx < CELLS_ACROSS; ++cx) {
    w.speck[cx] = NO_SPECK;
    const uint32_t draw = hash(o.seed, SALT_SPECK, cx, cy) & 0xFFFFF;
    const int edge = cellEdge(cx, cy);
    const int density = MIDDLE_DENSITY + (EDGE_DENSITY - MIDDLE_DENSITY) * edge / 256;
    if (draw >= chance(density, CLUMP_MOST, level)) continue;  // even the thickest clump leaves it out
    if (draw >= chance(density, clumping(o.seed, cx, cy), level)) continue;
    const uint32_t pick = hash(o.seed, SALT_SHAPE, cx, cy);
    const int index = shapeFor(static_cast<int>(pick % 1000), edge);
    const Shape& shape = SHAPES[index];
    const int ox = static_cast<int>((pick >> 12) % static_cast<uint32_t>(CELL - shape.width + 1));
    const int oy = static_cast<int>((pick >> 20) % static_cast<uint32_t>(CELL - shape.height + 1));
    bool clear = true;
    for (int r = 0; r < shape.height && clear; ++r) clear = !keptClear(o, cy * CELL + oy + r);
    if (!clear) continue;
    w.speck[cx] = static_cast<uint8_t>(index);
    w.at[cx] = static_cast<uint8_t>(ox | oy << 4);
  }
}

// --- Cobwebs, one from each top corner, in the corner's own frame: u along
// the top edge away from it, v down the side. Spokes fan out from the corner;
// strands at fixed radii sag between them, and between the outer spokes and
// the edges. The web reaches further each day, and a strand shows once both
// its ends are on spokes that reach it. Strokes are drawn with a 2x2 brush,
// so none is thinner than 2 px.
constexpr int RINGS = 4;
constexpr float RING_RADII[RINGS] = {26, 48, 71, 94};
constexpr float WEB_MIN = 40;          // px from the corner on the first cobweb day
constexpr float SPOKE_RADIUS = 0.75f;  // how far from a spoke the brush's centre goes down
constexpr float STRAND_RADIUS = 0.6f;
constexpr float SAG = 0.15f;     // a strand's middle, pulled towards the corner
constexpr float EDGE_INSET = 2;  // where strands meet an edge, clear of it so none is cut thin
constexpr float DEGREE = 3.14159265f / 180;

float webReach(const int level) {
  if (level < COBWEB_LEVEL) return 0;
  return WEB_MIN +
         (WEB_MAX - WEB_MIN) * static_cast<float>(level - COBWEB_LEVEL) / static_cast<float>(MAX_LEVEL - COBWEB_LEVEL);
}

float unit(const uint32_t h) { return static_cast<float>(h & 0xFFFF) / 65535.0f; }

struct Point {
  float u, v;
};

// Spoke `i` (1..SPOKES) of a corner's web; the rays 0 and SPOKES + 1 are its edges.
Spoke spokeAt(const uint32_t seed, const int corner, const int i, const float reach) {
  const float angle =
      (90.0f * static_cast<float>(i) / (SPOKES + 1) + (unit(hash(seed, SALT_SPOKE, corner, i)) - 0.5f) * 6.0f) * DEGREE;
  return {std::cos(angle), std::sin(angle), reach * (0.8f + 0.2f * unit(hash(seed, SALT_SPOKE, corner, i + 16)))};
}

// The point `r` out along ray `i`.
Point rayPoint(const Work& w, const int corner, const int i, const float r) {
  if (i == 0) return {r, EDGE_INSET};
  if (i == SPOKES + 1) return {EDGE_INSET, r};
  const Spoke& s = w.spokes[corner][i - 1];
  return {s.u * r, s.v * r};
}

float rayLength(const Work& w, const int corner, const int i) {
  return i == 0 || i == SPOKES + 1 ? w.reach : w.spokes[corner][i - 1].length;
}

float strandRadius(const uint32_t seed, const int corner, const int ray, const int ring) {
  return RING_RADII[ring] * (0.92f + 0.16f * unit(hash(seed, SALT_RING, corner, ray * 8 + ring)));
}

// Corner-local column `i` as a display column.
int column(const int corner, const int i) { return corner == 0 ? i : WIDTH - 1 - i; }

// The brush's block (i, j) covers columns i, i + 1 and rows j, j + 1 and is
// centred on the point (i + 1, j + 1); row y is covered by the blocks of rows
// y - 1 and y. Only blocks wholly on the display and clear of the rows kept
// clear are drawn, so neither cuts one in half.
template <typename Hits>
void brushRow(const Overlay& o, const int corner, const int y, const float uFrom, const float uTo, Hits hits,
              uint8_t* out) {
  const int first = static_cast<int>(std::floor(uFrom)) - 1;
  const int last = static_cast<int>(std::ceil(uTo));
  for (int j = y - 1; j <= y; ++j) {
    if (j < 0 || j > HEIGHT - 2 || keptClear(o, j) || keptClear(o, j + 1)) continue;
    for (int i = first < 0 ? 0 : first; i <= last && i <= WIDTH - 2; ++i) {
      if (!hits(static_cast<float>(i + 1), static_cast<float>(j + 1))) continue;
      ink(out, column(corner, i));
      ink(out, column(corner, i + 1));
    }
  }
}

// A spoke: a flat-ended strip from the corner, so a longer one covers every
// pixel of a shorter.
void spokeRow(const Overlay& o, const Spoke& s, const int corner, const int y, uint8_t* out) {
  const float fy = static_cast<float>(y);
  if (fy > s.v * s.length + SPOKE_RADIUS + 1) return;
  const float middle = (fy + 0.5f) * s.u / s.v, spread = (SPOKE_RADIUS + 1) / s.v;
  brushRow(
      o, corner, y, middle - spread, middle + spread,
      [&s](const float u, const float v) {
        const float r = SPOKE_RADIUS;
        const float across = u * s.v - v * s.u, along = u * s.u + v * s.v;
        return across >= -r && across <= r && along >= -r && along <= s.length;
      },
      out);
}

// A strand's straight run a-b. The distance from the infinite line, with no
// divide, rules out most points first, with room to spare for rounding; the
// rest are measured as before, so the rows do not change.
void strandRow(const Overlay& o, const Point a, const Point b, const int corner, const int y, uint8_t* out) {
  const float fy = static_cast<float>(y);
  if (fy < std::fmin(a.v, b.v) - STRAND_RADIUS - 1 || fy > std::fmax(a.v, b.v) + STRAND_RADIUS + 1) return;
  const float du = b.u - a.u, dv = b.v - a.v;
  const float length2 = du * du + dv * dv;
  const float lineLimit = STRAND_RADIUS * STRAND_RADIUS * length2 * 1.001f + 1e-6f;
  brushRow(
      o, corner, y, std::fmin(a.u, b.u) - STRAND_RADIUS, std::fmax(a.u, b.u) + STRAND_RADIUS,
      [&](const float u, const float v) {
        const float cross = (u - a.u) * dv - (v - a.v) * du;
        if (cross * cross > lineLimit) return false;
        const float r = STRAND_RADIUS;
        float t = length2 > 0 ? ((u - a.u) * du + (v - a.v) * dv) / length2 : 0;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        const float eu = a.u + t * du - u, ev = a.v + t * dv - v;
        return eu * eu + ev * ev <= r * r;
      },
      out);
}

// The frame's webs: the trigonometry, once.
void prepare(Overlay& o, const int level) {
  Work& w = o.work;
  w.ready = true;
  w.level = o.level;
  w.seed = o.seed;
  w.cellRow = -1;
  w.reach = webReach(level);
  for (int corner = 0; corner < 2; ++corner) {
    for (int i = 1; i <= SPOKES; ++i) w.spokes[corner][i - 1] = spokeAt(o.seed, corner, i, w.reach);
  }
}

int levelOf(const Overlay& o) { return o.level < 0 ? 0 : o.level > MAX_LEVEL ? MAX_LEVEL : o.level; }

void ready(Overlay& o) {
  if (!o.work.ready || o.work.level != o.level || o.work.seed != o.seed) prepare(o, levelOf(o));
}
}  // namespace

void specksRow(Overlay& o, const int row, uint8_t out[ROW_BYTES]) {
  ready(o);
  const int cy = row / CELL;
  if (o.work.cellRow != cy) decideCellRow(o, levelOf(o), cy);
  for (int cx = 0; cx < CELLS_ACROSS; ++cx) {
    if (o.work.speck[cx] == NO_SPECK) continue;
    const Shape& shape = SHAPES[o.work.speck[cx]];
    const int r = row - cy * CELL - (o.work.at[cx] >> 4);
    if (r < 0 || r >= shape.height) continue;
    out[cx] &= static_cast<uint8_t>(~(shape.rows[r] >> (o.work.at[cx] & 0x0F)));  // a speck stays in its cell
  }
}

void cobwebRow(Overlay& o, const int row, uint8_t out[ROW_BYTES]) {
  ready(o);
  const Work& w = o.work;
  if (w.reach <= 0 || static_cast<float>(row) > w.reach + SPOKE_RADIUS + 2) return;
  for (int corner = 0; corner < 2; ++corner) {
    for (int i = 0; i < SPOKES; ++i) spokeRow(o, w.spokes[corner][i], corner, row, out);
    for (int gap = 0; gap <= SPOKES; ++gap) {
      for (int ring = 0; ring < RINGS; ++ring) {
        if ((hash(o.seed, SALT_TORN, corner, gap * 8 + ring) & 0xFF) < 20) continue;  // torn
        const float ra = strandRadius(o.seed, corner, gap, ring), rb = strandRadius(o.seed, corner, gap + 1, ring);
        if (ra > rayLength(w, corner, gap) || rb > rayLength(w, corner, gap + 1)) continue;
        const Point a = rayPoint(w, corner, gap, ra), b = rayPoint(w, corner, gap + 1, rb);
        // A quadratic through a, b and the sagged middle, as three straight runs.
        const Point m{(a.u + b.u) * 0.5f * (1 - SAG), (a.v + b.v) * 0.5f * (1 - SAG)};
        const Point c{2 * m.u - (a.u + b.u) * 0.5f, 2 * m.v - (a.v + b.v) * 0.5f};
        Point from = a;
        for (int s = 1; s <= 3; ++s) {
          const float t = static_cast<float>(s) / 3, k = 1 - t;
          const Point to{k * k * a.u + 2 * k * t * c.u + t * t * b.u, k * k * a.v + 2 * k * t * c.v + t * t * b.v};
          strandRow(o, from, to, corner, row, out);
          from = to;
        }
      }
    }
  }
}
}  // namespace detail

void applyRow(Overlay& o, const int row, uint8_t out[ROW_BYTES]) {
  if (o.level <= 0 || row < 0 || row >= HEIGHT || keptClear(o, row)) return;
  detail::specksRow(o, row, out);
  detail::cobwebRow(o, row, out);
}

}  // namespace cover_dust
