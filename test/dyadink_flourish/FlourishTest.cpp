// dip-q1f.32: the closing flourish on the cover display. A fake display takes
// the row writes; every flourish must end on the display state the plain path
// leaves (the frame streamed, the band and the pet drawn over it), within the
// row and time budget.
#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <random>
#include <vector>

#include "clock_band.h"
#include "dyadink/CoverFlourish.h"
#include "dyadink/PetSprites.h"

namespace {
using namespace cover_flourish;

using Frame = std::vector<uint8_t>;  // HEIGHT rows of ROW_BYTES, 1 = white

uint8_t* rowOf(Frame& f, const int row) { return f.data() + static_cast<size_t>(row) * ROW_BYTES; }
const uint8_t* rowOf(const Frame& f, const int row) { return f.data() + static_cast<size_t>(row) * ROW_BYTES; }
bool white(const Frame& f, const int x, const int y) { return (rowOf(f, y)[x / 8] >> (7 - x % 8)) & 1; }

Frame noise(const uint32_t seed) {
  std::mt19937 rng(seed);
  Frame f(static_cast<size_t>(HEIGHT) * ROW_BYTES);
  for (auto& b : f) b = static_cast<uint8_t>(rng());
  return f;
}

Frame filled(const uint8_t value) { return Frame(static_cast<size_t>(HEIGHT) * ROW_BYTES, value); }

// A text page: white, with lines of "words" (black runs) every 24 rows.
Frame textPage() {
  Frame f = filled(0xFF);
  for (int y = 30; y < HEIGHT - 40; ++y) {
    if ((y - 30) % 24 >= 14) continue;
    for (int b = 2; b < ROW_BYTES - 2; ++b) {
      if ((b + y / 24) % 7 != 0) rowOf(f, y)[b] = static_cast<uint8_t>(0x0F ^ (y & 0x3C));
    }
  }
  return f;
}

// A cover's dither: dense, every row different.
Frame dithered() {
  Frame f = filled(0xFF);
  for (int y = 0; y < HEIGHT; ++y) {
    for (int x = 0; x < WIDTH; ++x) {
      const int level = (x * 7 + y * 3) % 16;
      if (BAYER[y & 3][x & 3] >= level) rowOf(f, y)[x / 8] &= static_cast<uint8_t>(~(0x80 >> (x % 8)));
    }
  }
  return f;
}

std::vector<Frame> frames() { return {noise(1), textPage(), dithered(), filled(0x00), filled(0xFF)}; }

struct Write {
  int first;
  int count;
};

// The display: whole rows written, nothing read back.
class FakeDisplay final : public Io {
 public:
  FakeDisplay(const Frame& frame, Frame shown) : frame(frame), shown(std::move(shown)) {}

  bool frameRow(const int row, uint8_t* out) override {
    EXPECT_GE(row, 0);
    EXPECT_LT(row, HEIGHT);
    if (row == failReadAt || (failReadAfterRows >= 0 && rows_ >= failReadAfterRows)) return false;
    memcpy(out, rowOf(frame, row), ROW_BYTES);
    ++reads;
    return true;
  }

  bool writeRows(const int first, const int count, const uint8_t* rows) override {
    EXPECT_GE(first, 0);
    EXPECT_GE(count, 1);
    EXPECT_LE(count, BURST_ROWS);
    EXPECT_LE(first + count, HEIGHT);
    for (int i = 0; i < count; ++i) memcpy(rowOf(shown, first + i), rows + i * ROW_BYTES, ROW_BYTES);
    if (keptPet) checkPet(first, count, rows);
    writes.push_back({first, count});
    rows_ += count;
    return true;
  }

  void wait(const int ms) override {
    pauseMs += ms;
    atWaits.push_back(shown);
  }

  // Every row written over the kept pet's strip has the pet drawn in it: drawing
  // it again changes nothing.
  void checkPet(const int first, const int count, const uint8_t* rows) {
    const int top = keptPet->floor - PET_HEIGHT;
    for (int i = 0; i < count; ++i) {
      const int r = first + i;
      if (r < top || r >= keptPet->floor) continue;
      uint8_t again[ROW_BYTES];
      pet_strip_line(keptPet->frames, &keptPet->pose, r - top, rows + i * ROW_BYTES, again);
      EXPECT_EQ(memcmp(again, rows + i * ROW_BYTES, ROW_BYTES), 0) << "row " << r << " written without the pet";
      ++petRowsChecked;
    }
  }

  int rowsWritten() const { return rows_; }
  int ms() const { return modelMs(rows_, pauseMs); }

  const Frame& frame;
  Frame shown;
  std::vector<Write> writes;
  std::vector<Frame> atWaits;  // the display as each pause began
  int pauseMs = 0;
  int reads = 0;
  int failReadAt = -1;
  int failReadAfterRows = -1;  // a deadline: reads fail once this many rows are written
  const Pet* keptPet = nullptr;
  int petRowsChecked = 0;

 private:
  int rows_ = 0;
};

// The plain path's stream, HalCoverDisplay::writeFrameFile: every row, in
// bursts of BURST_ROWS.
void writeFrameFile(Io& io, const Frame& frame) {
  for (int row = 0; row < HEIGHT; row += BURST_ROWS) {
    const int n = std::min(BURST_ROWS, HEIGHT - row);
    io.writeRows(row, n, rowOf(frame, row));
  }
}

constexpr int BAND_ROWS = CLOCK_BAND_FIRST_ROW;  // the frame's rows above the clock band
const uint8_t* const PET_FRAMES_HOWARD = pet_sprites::SPRITES[PET_HOWARD - 1][0];

struct Scene {
  bool band = true;
  bool pet = true;
  int floor = CLOCK_BAND_FIRST_ROW;
  pet_pose pose{PET_FRAME_STAND, 0, 140};
  int rows() const { return band ? BAND_ROWS : HEIGHT; }
};

// What the plain path does after the stream (cover_clock::drawNow): the band
// over its rows, then the pet over the frame's rows above its floor.
void tail(Io& io, const Frame& frame, const Scene& scene) {
  uint8_t line[ROW_BYTES];
  if (scene.band) {
    for (int r = CLOCK_BAND_FIRST_ROW; r < HEIGHT; ++r) {
      memset(line, static_cast<uint8_t>(r * 37), ROW_BYTES);
      io.writeRows(r, 1, line);
    }
  }
  if (scene.pet) {
    for (int r = 0; r < PET_HEIGHT; ++r) {
      pet_strip_line(PET_FRAMES_HOWARD, &scene.pose, r, rowOf(frame, scene.floor - PET_HEIGHT + r), line);
      io.writeRows(scene.floor - PET_HEIGHT + r, 1, line);
    }
  }
}

Frame plainPath(const Frame& frame, const Frame& before, const Scene& scene) {
  FakeDisplay display(frame, before);
  writeFrameFile(display, frame);
  tail(display, frame, scene);
  return display.shown;
}

// The pet as cover_pet::shownAt gives it; no pet when the scene has none.
Pet petOf(const Scene& scene) {
  Pet p;
  p.frames = scene.pet ? PET_FRAMES_HOWARD : nullptr;
  p.pose = scene.pose;
  p.floor = scene.floor;
  return p;
}

// CoverDisplay.cpp's showFrame with a flourish: the flourish (then Pet's
// hop), or for OFF the plain stream; then the same tail.
Frame flourishPath(Kind kind, const Frame& frame, const Frame& before, const Scene& scene, const int progress = -1) {
  FakeDisplay display(frame, before);
  uint8_t buffer[BURST_ROWS * ROW_BYTES];
  kind = pick(kind, true, scene.pet);
  const Pet pet = petOf(scene);
  if (drawsFrame(kind)) {
    if (kind != PET && scene.pet) display.keptPet = &pet;
    EXPECT_TRUE(play({kind, scene.rows(), progress, pet}, display, buffer));
    display.keptPet = nullptr;
  } else {
    writeFrameFile(display, frame);  // OFF: the plain path itself
  }
  if (kind == PET) EXPECT_TRUE(hop(pet, display, buffer));
  tail(display, frame, scene);
  return display.shown;
}

constexpr Kind ALL[] = {RIBBON, CURTAIN, IRIS, INK, PET};

std::vector<Scene> scenes() {
  Scene noBand;
  noBand.band = false;
  noBand.floor = HEIGHT;
  Scene noPet;
  noPet.pet = false;
  Scene bookInfo;  // the pet on Book info's progress bar, part way along
  bookInfo.floor = 300;
  bookInfo.pose.x = 20;
  Scene rightEdge;
  rightEdge.pose = {PET_FRAME_SLEEP, 1, static_cast<int16_t>(WIDTH - PET_WIDTH)};
  return {Scene{}, noBand, noPet, bookInfo, rightEdge};
}
}  // namespace

TEST(CoverFlourish, EveryFlourishEndsAsThePlainPathDoes) {
  int checked = 0;
  for (const Kind kind : ALL) {
    for (const Frame& frame : frames()) {
      for (const Scene& scene : scenes()) {
        for (const int progress : {-1, 0, 50, 100}) {
          const Frame before = noise(99);  // what the display showed: never read
          ASSERT_EQ(flourishPath(kind, frame, before, scene, progress), plainPath(frame, before, scene))
              << "kind " << +kind << " band " << scene.band << " pet " << scene.pet << " progress " << progress;
          ++checked;
        }
      }
    }
  }
  EXPECT_EQ(checked, 5 * 5 * 5 * 4);
}

TEST(CoverFlourish, AFrameFlourishLeavesTheFrameAndNothingBelowItsRows) {
  for (const Kind kind : ALL) {
    for (const int rows : {BAND_ROWS, HEIGHT}) {
      const Frame frame = noise(7);
      const Frame before = noise(8);
      FakeDisplay display(frame, before);
      uint8_t buffer[BURST_ROWS * ROW_BYTES];
      ASSERT_TRUE(play({kind, rows, 30, {}}, display, buffer));
      for (int r = 0; r < HEIGHT; ++r) {
        const Frame& want = r < rows ? frame : before;
        ASSERT_EQ(memcmp(rowOf(display.shown, r), rowOf(want, r), ROW_BYTES), 0) << "kind " << +kind << " row " << r;
      }
      for (const Write& w : display.writes) EXPECT_LE(w.first + w.count, rows);
    }
  }
}

TEST(CoverFlourish, EachFlourishKeepsToTheBudget) {
  static_assert(MAX_ROWS == 1608 && MAX_MS == 600, "the owner's budget");
  for (const Kind kind : ALL) {
    for (const Scene& scene : scenes()) {
      if (kind == PET && !scene.pet) continue;  // pick() makes it OFF
      for (const int progress : {-1, 0, 50, 100}) {
        const Frame frame = dithered();
        FakeDisplay display(frame, noise(3));
        uint8_t buffer[BURST_ROWS * ROW_BYTES];
        ASSERT_TRUE(play({kind, scene.rows(), progress, {}}, display, buffer));
        if (kind == PET) ASSERT_TRUE(hop(petOf(scene), display, buffer));
        EXPECT_LE(display.rowsWritten(), MAX_ROWS) << "kind " << +kind << " rows " << scene.rows();
        EXPECT_LE(display.ms(), MAX_MS) << "kind " << +kind << " rows " << scene.rows() << " progress " << progress;
        EXPECT_GE(display.ms(), 300) << "kind " << +kind << ": about half a second";
      }
    }
  }
}

TEST(CoverFlourish, ThePlansAsBuilt) {
  // Rows written and model time, with the clock band (438 rows) and without (536).
  struct Expect {
    Kind kind;
    int rows;
    int progress;
    int written;
    int ms;
  };
  const Expect EXPECTED[] = {
      {RIBBON, BAND_ROWS, 100, 438 + 438, 350 + RIBBON_HOLD_MS},
      {RIBBON, HEIGHT, 100, 536 + 536, 428 + RIBBON_HOLD_MS},
      {RIBBON, HEIGHT, 0, 536 + RIBBON_SHORTEST, 233 + RIBBON_HOLD_MS},
      {CURTAIN, BAND_ROWS, -1, 1372, 548 + CURTAIN_HOLD_MS},
      {CURTAIN, HEIGHT, -1, 1374, 549 + CURTAIN_HOLD_MS},
      {IRIS, BAND_ROWS, -1, 438 + 2 * (IRIS_OPEN + IRIS_RING) + 438, 432 + IRIS_HOLD_MS},
      {IRIS, HEIGHT, -1, 536 + 2 * (IRIS_OPEN + IRIS_RING) + 536, 510 + IRIS_HOLD_MS},
      {INK, BAND_ROWS, -1, 3 * 438, 525 + 2 * INK_PAUSE_MS},
      {INK, HEIGHT, -1, 2 * 536, 428 + INK_PAUSE_MS},
  };
  for (const Expect& e : EXPECTED) {
    const Frame frame = textPage();
    FakeDisplay display(frame, frame);
    uint8_t buffer[BURST_ROWS * ROW_BYTES];
    ASSERT_TRUE(play({e.kind, e.rows, e.progress, {}}, display, buffer));
    EXPECT_EQ(display.rowsWritten(), e.written) << "kind " << +e.kind << " rows " << e.rows;
    EXPECT_EQ(display.ms(), e.ms) << "kind " << +e.kind << " rows " << e.rows;
  }
  // Pet: the frame's rows plainly, then four steps over the strip and the rise above it.
  for (const int rows : {BAND_ROWS, HEIGHT}) {
    const Frame frame = textPage();
    FakeDisplay display(frame, frame);
    uint8_t buffer[BURST_ROWS * ROW_BYTES];
    ASSERT_TRUE(play({PET, rows, -1, {}}, display, buffer));
    ASSERT_TRUE(hop(petOf(Scene{}), display, buffer));
    EXPECT_EQ(display.rowsWritten(), rows + HOP_STEPS * HOP_ROWS);
    EXPECT_EQ(display.ms(), modelMs(rows + HOP_STEPS * HOP_ROWS, (HOP_STEPS - 1) * HOP_PAUSE_MS));
  }
}

TEST(CoverFlourish, OffAndUnknownValuesPlayNothing) {
  EXPECT_EQ(pick(OFF, true, true), OFF);
  EXPECT_EQ(pick(KIND_COUNT, true, true), OFF);
  EXPECT_EQ(pick(200, true, true), OFF);
  EXPECT_EQ(pick(-1, true, true), OFF);
  for (const Kind kind : ALL) EXPECT_EQ(pick(kind, true, true), kind);
  EXPECT_FALSE(drawsFrame(OFF));
  EXPECT_FALSE(drawsFrame(KIND_COUNT));
  // OFF leaves the stream to HalCoverDisplay::writeFrameFile, unchanged.
  for (const Kind kind : {OFF, KIND_COUNT}) {
    const Frame frame = noise(5);
    FakeDisplay display(frame, noise(6));
    uint8_t buffer[BURST_ROWS * ROW_BYTES];
    EXPECT_FALSE(play({kind, HEIGHT, -1, {}}, display, buffer));
    EXPECT_TRUE(display.writes.empty());
    EXPECT_EQ(display.reads, 0);
  }
}

TEST(CoverFlourish, OnlyALidClosePlaysOne) {
  for (const Kind kind : ALL) EXPECT_EQ(pick(kind, false, true), OFF);
}

TEST(CoverFlourish, PetWithNoPetOnTheDisplayIsOff) {
  EXPECT_EQ(pick(PET, true, false), OFF);
  EXPECT_EQ(pick(RIBBON, true, false), RIBBON);
  // A hop with no poses or no room for the pet writes nothing.
  const Frame frame = noise(5);
  FakeDisplay display(frame, noise(6));
  uint8_t buffer[BURST_ROWS * ROW_BYTES];
  EXPECT_FALSE(hop(Pet{}, display, buffer));
  Pet low = petOf(Scene{});
  low.floor = PET_HEIGHT - 1;
  EXPECT_FALSE(hop(low, display, buffer));
  EXPECT_TRUE(display.writes.empty());
}

TEST(CoverFlourish, RibbonEndsAtTheReadersPlace) {
  EXPECT_EQ(ribbonEnd(0, HEIGHT), RIBBON_SHORTEST);
  EXPECT_EQ(ribbonEnd(50, HEIGHT), RIBBON_SHORTEST + (HEIGHT - RIBBON_SHORTEST) / 2);
  EXPECT_EQ(ribbonEnd(100, HEIGHT), HEIGHT);
  EXPECT_EQ(ribbonEnd(100, BAND_ROWS), BAND_ROWS);
  EXPECT_EQ(ribbonEnd(-1, HEIGHT), RIBBON_SHORTEST + (HEIGHT - RIBBON_SHORTEST) * 2 / 3);  // not known
  EXPECT_EQ(ribbonEnd(101, HEIGHT), ribbonEnd(-1, HEIGHT));
  // On the display, as it holds: black down the ribbon to its end, nothing below.
  for (const int progress : {-1, 0, 50, 100}) {
    const Frame frame = filled(0xFF);
    FakeDisplay display(frame, filled(0xFF));
    uint8_t buffer[BURST_ROWS * ROW_BYTES];
    ASSERT_TRUE(play({RIBBON, BAND_ROWS, progress, {}}, display, buffer));
    ASSERT_EQ(display.atWaits.size(), 1u);
    const Frame& held = display.atWaits[0];
    const int end = ribbonEnd(progress, BAND_ROWS);
    int lowest = -1;
    for (int y = 0; y < HEIGHT; ++y) {
      for (int x = RIBBON_LEFT; x < RIBBON_LEFT + RIBBON_WIDTH; ++x) {
        if (!white(held, x, y)) lowest = y;
      }
    }
    EXPECT_EQ(lowest, end - 1) << "progress " << progress;  // the swallowtail's points
    const int middle = RIBBON_LEFT + RIBBON_WIDTH / 2;
    EXPECT_TRUE(white(held, middle, end - 1)) << "the notch";
    EXPECT_FALSE(white(held, middle, end - RIBBON_NOTCH - 1)) << "solid above the notch";
    EXPECT_TRUE(white(held, RIBBON_LEFT - 1, 0)) << "its white edge";
  }
}

TEST(CoverFlourish, InkMaskOnlyEverAddsPixels) {
  for (const int passes : {2, 3}) {
    for (int pass = 0; pass + 1 < passes; ++pass) {
      int shown = 0;
      for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
          if (inkShows(x, y, pass, passes)) {
            ++shown;
            EXPECT_TRUE(inkShows(x, y, pass + 1, passes));
          }
        }
      }
      EXPECT_EQ(shown, inkLevel(pass, passes));
    }
    for (int i = 0; i < 16; ++i) EXPECT_TRUE(inkShows(i % 4, i / 4, passes - 1, passes));
  }
  EXPECT_EQ(inkLevel(0, 3), 4);  // a quarter, half, all
  EXPECT_EQ(inkLevel(1, 3), 8);
  EXPECT_EQ(inkLevel(2, 3), 16);
  // On the display: each pass's black pixels are the last's and more.
  const Frame frame = noise(11);
  FakeDisplay display(frame, filled(0xFF));
  uint8_t buffer[BURST_ROWS * ROW_BYTES];
  ASSERT_TRUE(play({INK, BAND_ROWS, -1, {}}, display, buffer));
  std::vector<Frame> passes = display.atWaits;
  passes.push_back(display.shown);
  ASSERT_EQ(passes.size(), 3u);
  for (size_t p = 0; p < passes.size(); ++p) {
    int black = 0;
    for (int y = 0; y < BAND_ROWS; ++y) {
      for (int x = 0; x < WIDTH; ++x) {
        if (white(passes[p], x, y)) continue;
        ++black;
        EXPECT_FALSE(white(frame, x, y));
        if (p + 1 < passes.size()) ASSERT_FALSE(white(passes[p + 1], x, y));
      }
    }
    if (p > 0) EXPECT_GT(black, 0);
  }
}

TEST(CoverFlourish, CurtainDropsThenRises) {
  EXPECT_EQ(curtainStep(BAND_ROWS), 24);
  EXPECT_EQ(curtainStep(HEIGHT), 48);
  const Frame frame = filled(0xFF);
  FakeDisplay display(frame, filled(0xFF));
  uint8_t buffer[BURST_ROWS * ROW_BYTES];
  ASSERT_TRUE(play({CURTAIN, BAND_ROWS, -1, {}}, display, buffer));
  ASSERT_EQ(display.atWaits.size(), 1u);
  const Frame& drawn = display.atWaits[0];  // fully down
  EXPECT_FALSE(white(drawn, 0, 0));
  EXPECT_FALSE(white(drawn, WIDTH - 1, BAND_ROWS / 2));
  const int trim = BAND_ROWS - CURTAIN_HEM;  // the hem's white trim, full width
  for (int x = 0; x < WIDTH; ++x) ASSERT_TRUE(white(drawn, x, trim)) << x;
  EXPECT_FALSE(white(drawn, 0, trim + 3));  // the band under it
  // Scallops: black in the middle of each, white rims, the frame between them.
  const int scallopTop = BAND_ROWS - CURTAIN_SCALLOP;
  EXPECT_FALSE(white(drawn, 7, scallopTop + 1));
  EXPECT_TRUE(white(drawn, 7, scallopTop + 6));
  EXPECT_TRUE(white(drawn, 0, BAND_ROWS - 1));
  EXPECT_EQ(display.writes[0].first, 0);   // it drops from the top
  EXPECT_EQ(display.rowsWritten(), 1372);  // curtainRows(438, 24) less the last hem's rows cut off by the top
  EXPECT_LE(display.rowsWritten(), curtainRows(BAND_ROWS, 24));
}

TEST(CoverFlourish, IrisClosesToTheCentre) {
  const Frame frame = filled(0xFF);
  FakeDisplay display(frame, noise(4));
  uint8_t buffer[BURST_ROWS * ROW_BYTES];
  ASSERT_TRUE(play({IRIS, BAND_ROWS, -1, {}}, display, buffer));
  ASSERT_EQ(display.atWaits.size(), 1u);
  const Frame& closed = display.atWaits[0];
  const int cx = WIDTH / 2;
  const int cy = BAND_ROWS / 2;
  EXPECT_TRUE(white(closed, cx, cy));                                 // the frame at the centre
  EXPECT_TRUE(white(closed, cx + IRIS_CLOSED, cy));                   // the ring
  EXPECT_FALSE(white(closed, cx + IRIS_CLOSED + IRIS_RING + 1, cy));  // black beyond
  EXPECT_FALSE(white(closed, 0, 0));
  EXPECT_FALSE(white(closed, WIDTH - 1, BAND_ROWS - 1));
  EXPECT_FALSE(white(closed, cx, cy - IRIS_CLOSED - IRIS_RING - 1));
  // The first writes are at the two ends, closing in.
  ASSERT_GE(display.writes.size(), 4u);
  EXPECT_EQ(display.writes[0].first, 0);
  EXPECT_EQ(display.writes[2].first, BAND_ROWS - IRIS_BAND);  // after the top band's two bursts
}

TEST(CoverFlourish, PetHopsInAndLandsWhereItIsDrawn) {
  for (const Scene& scene : scenes()) {
    if (!scene.pet) continue;
    const Frame frame = textPage();
    FakeDisplay display(frame, frame);
    uint8_t buffer[BURST_ROWS * ROW_BYTES];
    ASSERT_TRUE(hop(petOf(scene), display, buffer));
    for (const Write& w : display.writes) {
      EXPECT_GE(w.first, hopFirst(scene.floor));
      EXPECT_LE(w.first + w.count, scene.floor);
    }
    ASSERT_EQ(display.atWaits.size(), static_cast<size_t>(HOP_STEPS - 1));
    // The last step: the pet as cover_pet::draw leaves it, the frame above it.
    for (int r = hopFirst(scene.floor); r < scene.floor; ++r) {
      uint8_t want[ROW_BYTES];
      pet_strip_line(PET_FRAMES_HOWARD, &scene.pose, r - (scene.floor - PET_HEIGHT), rowOf(frame, r), want);
      ASSERT_EQ(memcmp(rowOf(display.shown, r), want, ROW_BYTES), 0) << "row " << r;
    }
    // On its way: walking, a stride a step, facing the way it goes.
    int lastX = -1;
    for (int step = 0; step < HOP_STEPS - 1; ++step) {
      const pet_pose p = hopPose(scene.pose, step);
      EXPECT_TRUE(p.frame == PET_FRAME_WALK_A || p.frame == PET_FRAME_WALK_B);
      EXPECT_GE(p.x, 0);
      EXPECT_LE(p.x, WIDTH - PET_WIDTH);
      if (lastX >= 0) EXPECT_EQ(std::abs(p.x - lastX) <= HOP_STRIDE, true);
      lastX = p.x;
      EXPECT_EQ(p.flip == 0, p.x <= scene.pose.x);
    }
  }
}

TEST(CoverFlourish, EveryRowOverThePetsStripHasThePet) {
  for (const Kind kind : {RIBBON, CURTAIN, IRIS, INK}) {
    for (const Scene& scene : scenes()) {
      if (!scene.pet) continue;
      const Pet pet = petOf(scene);
      const Frame frame = dithered();
      FakeDisplay display(frame, noise(2));
      display.keptPet = &pet;
      uint8_t buffer[BURST_ROWS * ROW_BYTES];
      ASSERT_TRUE(play({kind, scene.rows(), 40, pet}, display, buffer));
      EXPECT_GE(display.petRowsChecked, PET_HEIGHT) << "kind " << +kind;
    }
  }
  // Pet's own stream leaves the pet out: its hop brings it in.
  const Pet pet = petOf(Scene{});
  const Frame blank = filled(0xFF);
  FakeDisplay display(blank, blank);
  uint8_t buffer[BURST_ROWS * ROW_BYTES];
  ASSERT_TRUE(play({PET, BAND_ROWS, -1, pet}, display, buffer));
  EXPECT_EQ(display.shown, blank);
  // No pet kept when its strip is not in the rows drawn.
  cover_flourish::Setup below{RIBBON, BAND_ROWS, -1, pet};
  below.pet.floor = HEIGHT;
  EXPECT_EQ(keptPet(below), nullptr);
}

TEST(CoverFlourish, PastTheDeadlineThePlainStreamFinishesIt) {
  EXPECT_FALSE(pastDeadline(1000, 1000 + DEADLINE_MS));
  EXPECT_TRUE(pastDeadline(1000, 1001 + DEADLINE_MS));
  EXPECT_TRUE(pastDeadline(0xFFFFFF00UL, 0xFFFFFF00UL + DEADLINE_MS + 1));  // across millis() wrapping
  for (const Kind kind : {RIBBON, CURTAIN, IRIS, INK, PET}) {
    for (const int after : {0, 100, 400}) {
      const Frame frame = noise(21);
      const Frame before = noise(22);
      const Scene scene;
      FakeDisplay display(frame, before);
      display.failReadAfterRows = after;  // out of time part way
      uint8_t buffer[BURST_ROWS * ROW_BYTES];
      bool shown = play({kind, scene.rows(), 50, petOf(scene)}, display, buffer);
      if (shown && kind == PET) shown = hop(petOf(scene), display, buffer);
      ASSERT_FALSE(shown) << "kind " << +kind << " after " << after;
      // CoverDisplay.cpp's fallback: the plain stream, then the same tail.
      display.failReadAfterRows = -1;
      writeFrameFile(display, frame);
      tail(display, frame, scene);
      EXPECT_EQ(display.shown, plainPath(frame, before, scene)) << "kind " << +kind << " after " << after;
    }
  }
}

TEST(CoverFlourish, AnUnreadableRowStopsIt) {
  for (const Kind kind : ALL) {
    const Frame frame = noise(5);
    FakeDisplay display(frame, noise(6));
    display.failReadAt = 200;
    uint8_t buffer[BURST_ROWS * ROW_BYTES];
    EXPECT_FALSE(play({kind, BAND_ROWS, 50, {}}, display, buffer));
    const size_t written = display.writes.size();
    for (const Write& w : display.writes) EXPECT_FALSE(w.first <= 200 && 200 < w.first + w.count);
    EXPECT_GT(written, 0u);
  }
  const Frame frame = noise(5);
  FakeDisplay display(frame, noise(6));
  display.failReadAt = CLOCK_BAND_FIRST_ROW - 10;
  uint8_t buffer[BURST_ROWS * ROW_BYTES];
  EXPECT_FALSE(hop(petOf(Scene{}), display, buffer));
}
