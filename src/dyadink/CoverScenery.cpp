#include "CoverScenery.h"

namespace cover_scenery {
namespace {
// murmur3's finaliser.
constexpr uint32_t mix(uint32_t h) {
  h ^= h >> 16;
  h *= 0x85EBCA6Bu;
  h ^= h >> 13;
  h *= 0xC2B2AE35u;
  h ^= h >> 16;
  return h;
}

constexpr uint32_t hash(const Overlay& o, const uint32_t salt, const int a, const int b) {
  return mix(mix(static_cast<uint32_t>(o.day) * 0x9E3779B1u ^ o.season * 0x85EBCA77u ^ salt) ^
             mix(static_cast<uint32_t>(a) * 0xC2B2AE3Du + static_cast<uint32_t>(b)));
}

constexpr uint32_t SALT_FALL = 1, SALT_LIE = 2;

// A mark: its ink, and the white inside it, in a box of width x height. A
// black mark's white ring, a pixel round its ink, is worked out as it is
// drawn. Pixel x of a row is bit 30 - x, so the ring's columns fit too.
constexpr int MAX_ROWS = 16;
constexpr int MARK_MAX_WIDTH = 29;
struct Shape {
  int width = 0, height = 0;
  uint32_t ink[MAX_ROWS] = {};
  uint32_t fill[MAX_ROWS] = {};
  bool ringless = false;  // a pale mark: its white is inside its ink
};

// A shape from its picture, each character a 2x2 block of pixels, as the
// pet's cells are: '#' ink, 'o' white, anything else left as it is.
struct Art {
  const char* rows[MAX_ROWS / 2];
};
constexpr Shape shape(const Art& art) {
  Shape s;
  for (int r = 0; r < MAX_ROWS / 2 && art.rows[r]; ++r) {
    int x = 0;
    for (; art.rows[r][x] != '\0'; ++x) {
      const uint32_t block = 3u << (29 - 2 * x);
      for (int half = 0; half < 2; ++half) {
        if (art.rows[r][x] == '#') s.ink[2 * r + half] |= block;
        if (art.rows[r][x] == 'o') s.fill[2 * r + half] |= block;
      }
    }
    if (2 * x > s.width) s.width = 2 * x;
    s.height += 2;
  }
  return s;
}

// A pale mark: `white`'s ink drawn white, as the pet is, with a black line
// round it that shows it on white and is lost on black. Without `lineUnder`
// the line under it is left off: a heap's is the floor.
constexpr Shape pale(const Shape& white, const bool lineUnder) {
  Shape s;
  s.width = white.width + 2;
  s.height = white.height + (lineUnder ? 2 : 1);
  const auto at = [&white](const int y) { return y >= 0 && y < white.height ? white.ink[y] >> 1 : 0u; };
  for (int y = 0; y < s.height; ++y) {
    const uint32_t here = at(y - 1), around = at(y - 2) | here | at(y);
    s.fill[y] = here;
    s.ink[y] = (around | around << 1 | around >> 1) & ~here;
  }
  s.ringless = true;
  return s;
}

// A raindrop's streak, `length` rows of 2 px, falling a pixel to the left
// every three rows; a whole number of threes, so no step is a lone row.
constexpr Shape streak(const int length) {
  Shape s;
  s.height = length;
  s.width = 2 + (length - 1) / 3;
  for (int r = 0; r < length; ++r) s.ink[r] = 3u << (29 - (length - 1 - r) / 3);
  return s;
}

// --- Winter: flakes falling, and snow lying in heaps along the floor.
// On a white page, black stars; over a picture, white flakes with a black line.
constexpr Shape STAR = shape({{"#.#.#", ".###.", "#####", ".###.", "#.#.#"}});
constexpr Shape STARS[] = {
    STAR,
    STAR,
    shape({{"..#..", "..#..", "#####", "..#..", "..#.."}}),
    shape({{".#.", "###", ".#."}}),
};
constexpr Shape FLAKES[] = {
    pale(shape({{"..#..", "..#..", "#####", "..#..", "..#.."}}), true),
    pale(shape({{".#.", "###", ".#."}}), true),
};
// Heaps: on a page, a black line two pixels wide round white snow; over a
// picture, pale.
constexpr Shape HEAPS[] = {
    shape({{"..###..", ".#ooo#.", "#ooooo#"}}),
    shape({{".###.", "#ooo#"}}),
    shape({{"...###...", ".##ooo##.", "#ooooooo#"}}),
};
constexpr Shape PALE_HEAPS[] = {
    pale(shape({{"..###..", "#######"}}), false),
    pale(shape({{".##.", "####"}}), false),
    pale(shape({{"...###...", ".#######.", "#########"}}), false),
};

// --- April: rain falling: black streaks on a white page, white ones with a
// black line over a picture.
constexpr Shape DROPS[] = {streak(9), streak(12)};
constexpr Shape PALE_DROPS[] = {pale(streak(9), true), pale(streak(12), true)};
static_assert(STAR.width + 2 <= MARK_MAX_WIDTH && PALE_HEAPS[2].width <= MARK_MAX_WIDTH,
              "a mark and its ring fit a row's bits");

struct Kit {
  const Shape* falling;
  int fallingCount;
  const Shape* lying;
  int lyingCount;
  uint8_t chance[4];  // of 256: a mark in a cell, by cell row up from the floor
};
// Fewer in the pet's rows than above them, and fewer again at the top.
constexpr Kit WINTER_PAGE_KIT{STARS, 4, HEAPS, 3, {60, 80, 180, 120}};
constexpr Kit WINTER_PICTURE_KIT{FLAKES, 2, PALE_HEAPS, 3, {60, 80, 180, 120}};
constexpr Kit SHOWERS_PAGE_KIT{DROPS, 2, nullptr, 0, {70, 90, 200, 140}};
constexpr Kit SHOWERS_PICTURE_KIT{PALE_DROPS, 2, nullptr, 0, {70, 90, 200, 140}};

// The rows a mark needs: a falling one's box, ring and all; a lying one's
// ink and the ring's row above it.
constexpr int fallingRows(const Shape& s) { return s.height + (s.ringless ? 0 : 2); }
constexpr int lyingRows(const Shape& s) { return s.height + 1; }

// The fewest rows any of the kit's marks fits in.
int fewestRows(const Kit& kit) {
  int fewest = BAND_ROWS + 1;
  for (int i = 0; i < kit.fallingCount; ++i) {
    if (fallingRows(kit.falling[i]) < fewest) fewest = fallingRows(kit.falling[i]);
  }
  for (int i = 0; i < kit.lyingCount; ++i) {
    if (lyingRows(kit.lying[i]) < fewest) fewest = lyingRows(kit.lying[i]);
  }
  return fewest;
}

const Kit* kitFor(const Overlay& o) {
  switch (o.season) {
    case pet_season::WINTER:
      return o.onPicture ? &WINTER_PICTURE_KIT : &WINTER_PAGE_KIT;
    case pet_season::SHOWERS:
      return o.onPicture ? &SHOWERS_PICTURE_KIT : &SHOWERS_PAGE_KIT;
    case pet_season::NONE:
      break;
  }
  return nullptr;
}

// Falling marks: at most one in each cell, cells counted up from the floor,
// every other row of them half a cell across. With lying marks, the lowest
// row of cells leaves LYING_ROWS (and a ring) to them.
constexpr int CELL_WIDTH = 24;
constexpr int CELL_HEIGHT = 18;
constexpr int CELL_PAD = 2;  // columns kept clear at each side of a cell, so marks never touch
constexpr int CELL_ROWS = BAND_ROWS / CELL_HEIGHT;
constexpr int CELLS_ACROSS = WIDTH / CELL_WIDTH + 1;
constexpr int LYING_ROWS = 7;
constexpr int SEGMENT = 48;  // lying marks: at most one in each SEGMENT columns of the floor
static_assert(CELL_ROWS * CELL_HEIGHT == BAND_ROWS && CELL_ROWS == 4, "a chance for each row of cells");
static_assert(HEAPS[2].height + 1 <= LYING_ROWS && PALE_HEAPS[2].height <= LYING_ROWS, "heaps, rings too, lie low");

// The rows the overlay may draw in, clamped to the band and the display.
struct Span {
  int first, end;
};
// Empty for a floor off the display.
Span span(const Overlay& o) {
  if (o.floor <= 0 || o.floor > HEIGHT) return {0, 0};
  int first = o.first < o.floor - BAND_ROWS ? o.floor - BAND_ROWS : o.first;
  if (first < 0) first = 0;
  return {first, o.floor};
}

// The floor's columns on the display, where snow lies.
int floorLeft(const Overlay& o) { return o.left < 0 ? 0 : o.left; }
int floorRight(const Overlay& o) { return o.right > WIDTH ? WIDTH : o.right; }

void setPixel(uint8_t* out, const int x, const bool black) {
  if (x < 0 || x >= WIDTH) return;
  const auto bit = static_cast<uint8_t>(0x80u >> (x & 7));
  if (black) {
    out[x >> 3] &= static_cast<uint8_t>(~bit);
  } else {
    out[x >> 3] |= bit;
  }
}

// Row `r` (-1 to height, the ring's rows included) of `s` with its box's
// left column at `x`: the ring and fill white, the ink black.
void drawShapeRow(const Shape& s, const int x, const int r, uint8_t* out) {
  const auto inkAt = [&s](const int i) { return i >= 0 && i < s.height ? s.ink[i] : 0u; };
  const uint32_t here = inkAt(r);
  const uint32_t around = inkAt(r - 1) | here | inkAt(r + 1);
  const uint32_t ring = s.ringless ? 0u : around | around << 1 | around >> 1;
  const uint32_t white = ring | (r >= 0 && r < s.height ? s.fill[r] : 0u);
  for (int p = -1; p <= s.width; ++p) {
    const uint32_t bit = 1u << (30 - p);
    if (here & bit) {
      setPixel(out, x + p, true);
    } else if (white & bit) {
      setPixel(out, x + p, false);
    }
  }
}

void fallingRow(const Overlay& o, const Kit& kit, const Span& rows, const int row, uint8_t* out) {
  const int k = (o.floor - 1 - row) / CELL_HEIGHT;  // the cell row, up from the floor
  if (k < 0 || k >= CELL_ROWS) return;
  const int cellBottom = o.floor - k * CELL_HEIGHT;  // one past its last row
  const int cellTop = cellBottom - CELL_HEIGHT;
  const int roomBottom = k == 0 && kit.lyingCount > 0 ? cellBottom - LYING_ROWS - 1 : cellBottom;
  const int shift = (k & 1) ? CELL_WIDTH / 2 : 0;
  for (int cx = 0; cx < CELLS_ACROSS; ++cx) {
    const uint32_t h = hash(o, SALT_FALL, k, cx);
    if ((h & 0xFF) >= kit.chance[k]) continue;
    const Shape& s = kit.falling[(h >> 8) % static_cast<uint32_t>(kit.fallingCount)];
    const int margin = s.ringless ? 0 : 1;  // the ring
    const int boxWidth = s.width + 2 * margin, boxHeight = fallingRows(s);
    const int cellLeft = cx * CELL_WIDTH - shift;
    const int across = CELL_WIDTH - 2 * CELL_PAD - boxWidth + 1, down = roomBottom - cellTop - boxHeight + 1;
    if (across <= 0 || down <= 0) continue;
    const int left = cellLeft + CELL_PAD + static_cast<int>((h >> 12) % static_cast<uint32_t>(across));
    const int top = cellTop + static_cast<int>((h >> 20) % static_cast<uint32_t>(down));
    // Whole, ring and all, or not at all.
    if (left < 0 || left + boxWidth > WIDTH || top < rows.first || top + boxHeight > rows.end) continue;
    if (row < top || row >= top + boxHeight) continue;
    drawShapeRow(s, left + margin, row - top - margin, out);
  }
}

// Lying marks stand on the floor: their ink's last row is the one above it,
// and the ring under them is the floor's, so left off.
void lyingRow(const Overlay& o, const Kit& kit, const Span& rows, const int row, uint8_t* out) {
  if (kit.lyingCount == 0 || row < o.floor - LYING_ROWS) return;
  const int left = floorLeft(o);
  const int right = floorRight(o);
  for (int seg = 0; left + seg * SEGMENT < right; ++seg) {
    const uint32_t h = hash(o, SALT_LIE, seg, 0);
    if ((h & 0xFF) >= 150) continue;
    const Shape& s = kit.lying[(h >> 8) % static_cast<uint32_t>(kit.lyingCount)];
    const int segLeft = left + seg * SEGMENT;
    const int across = SEGMENT - (s.width + 2) + 1;
    const int x = segLeft + 1 + static_cast<int>((h >> 12) % static_cast<uint32_t>(across));
    const int top = o.floor - s.height;
    if (x - 1 < left || x + s.width + 1 > right || o.floor - lyingRows(s) < rows.first) continue;
    if (row < top - 1) continue;
    drawShapeRow(s, x, row - top, out);
  }
}
}  // namespace

bool draws(const Overlay& o) {
  const Kit* kit = kitFor(o);
  const Span rows = span(o);
  return kit && rows.end - rows.first >= fewestRows(*kit);
}

void applyRow(const Overlay& o, const int row, uint8_t out[ROW_BYTES]) {
  if (!draws(o)) return;
  const Span rows = span(o);
  if (row < rows.first || row >= rows.end) return;
  const Kit& kit = *kitFor(o);
  fallingRow(o, kit, rows, row, out);
  lyingRow(o, kit, rows, row, out);
}

uint32_t key(const Overlay& o) {
  if (!draws(o)) return 0;
  const Span rows = span(o);
  uint32_t k = mix(static_cast<uint32_t>(o.season) + 1);
  for (const int part :
       {static_cast<int>(o.day), o.floor, rows.first, floorLeft(o), floorRight(o), o.onPicture ? 1 : 0}) {
    k = mix(k ^ static_cast<uint32_t>(part) * 0x9E3779B1u);
  }
  return k | 1;
}

}  // namespace cover_scenery
