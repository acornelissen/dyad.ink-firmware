// The cover pet's seasonal scenery (dip-q1f.40): the season by the date, and
// the overlay drawn behind the pet.
#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>

// First, as CoverDisplay.cpp has it: its macros (PET_ROWS and the rest) must
// not clash with the names below.
#include "dyadink/CoverDust.h"
#include "dyadink/CoverScenery.h"
#include "dyadink/FrameOverlays.h"
#include "dyadink/PetSeason.h"
#include "dyadink/ReadingLog.h"
#include "pet.h"

namespace {
using namespace cover_scenery;
using pet_season::Season;
using Page = std::vector<uint8_t>;  // HEIGHT rows of ROW_BYTES, 1 = white

constexpr int BAND_FLOOR = 438;  // the clock band's first row (CLOCK_BAND_FIRST_ROW)

int32_t day(const int y, const int m, const int d) { return reading_log::dayNumber(y, m, d); }

Season seasonOn(const int y, const int m, const int d) { return pet_season::at(day(y, m, d)); }

Overlay overlay(const Season season, const int32_t d, const int floor = BAND_FLOOR, const bool onPicture = false) {
  Overlay o;
  o.season = season;
  o.day = d;
  o.floor = floor;
  o.first = floor - BAND_ROWS;
  o.left = 0;
  o.right = WIDTH;
  o.onPicture = onPicture;
  return o;
}

Page blank(const uint8_t fill) { return Page(static_cast<size_t>(HEIGHT) * ROW_BYTES, fill); }

// The page as streamed: each row drawn over in turn.
Page drawn(const Overlay& o, const uint8_t fill = 0xFF) {
  Page page = blank(fill);
  for (int y = 0; y < HEIGHT; ++y) applyRow(o, y, &page[static_cast<size_t>(y) * ROW_BYTES]);
  return page;
}

bool white(const Page& p, const int x, const int y) {
  return (p[static_cast<size_t>(y) * ROW_BYTES + x / 8] >> (7 - x % 8)) & 1;
}

// The pixels of `p` that differ from `base`, a byte each.
std::vector<uint8_t> changed(const Page& p, const Page& base) {
  std::vector<uint8_t> out(static_cast<size_t>(WIDTH) * HEIGHT);
  for (int y = 0; y < HEIGHT; ++y) {
    for (int x = 0; x < WIDTH; ++x) out[static_cast<size_t>(y) * WIDTH + x] = white(p, x, y) != white(base, x, y);
  }
  return out;
}

struct Box {
  int left = WIDTH, top = HEIGHT, right = -1, bottom = -1, pixels = 0;
};

// The 8-connected groups of set pixels in `mask`: one for each mark.
std::vector<Box> marks(const std::vector<uint8_t>& mask, std::vector<int>* labels = nullptr) {
  std::vector<int> label(mask.size(), -1);
  std::vector<Box> boxes;
  std::vector<int> stack;
  for (int start = 0; start < static_cast<int>(mask.size()); ++start) {
    if (!mask[start] || label[start] >= 0) continue;
    Box box;
    const int id = static_cast<int>(boxes.size());
    stack.push_back(start);
    label[start] = id;
    while (!stack.empty()) {
      const int i = stack.back();
      stack.pop_back();
      const int x = i % WIDTH, y = i / WIDTH;
      box.left = std::min(box.left, x);
      box.right = std::max(box.right, x);
      box.top = std::min(box.top, y);
      box.bottom = std::max(box.bottom, y);
      ++box.pixels;
      for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
          const int nx = x + dx, ny = y + dy;
          if (nx < 0 || ny < 0 || nx >= WIDTH || ny >= HEIGHT) continue;
          const int j = ny * WIDTH + nx;
          if (mask[j] && label[j] < 0) {
            label[j] = id;
            stack.push_back(j);
          }
        }
      }
    }
    boxes.push_back(box);
  }
  if (labels) *labels = label;
  return boxes;
}

// The first and last rows that differ from `base`; last is -1 for none.
void changedRows(const Page& p, const Page& base, int& first, int& last) {
  first = HEIGHT;
  last = -1;
  for (int y = 0; y < HEIGHT; ++y) {
    if (memcmp(&p[static_cast<size_t>(y) * ROW_BYTES], &base[static_cast<size_t>(y) * ROW_BYTES], ROW_BYTES) != 0) {
      first = std::min(first, y);
      last = y;
    }
  }
}

const int32_t WINTER_DAY = day(2026, 12, 14);
const int32_t APRIL_DAY = day(2027, 4, 9);
}  // namespace

// --- The season, by the date alone.

TEST(PetSeason, WinterRunsFromTheFirstOfDecemberToTheSixthOfJanuary) {
  EXPECT_EQ(seasonOn(2026, 11, 30), pet_season::NONE);
  EXPECT_EQ(seasonOn(2026, 12, 1), pet_season::WINTER);
  EXPECT_EQ(seasonOn(2026, 12, 25), pet_season::WINTER);
  EXPECT_EQ(seasonOn(2026, 12, 31), pet_season::WINTER);
  EXPECT_EQ(seasonOn(2027, 1, 1), pet_season::WINTER);
  EXPECT_EQ(seasonOn(2027, 1, 6), pet_season::WINTER);
  EXPECT_EQ(seasonOn(2027, 1, 7), pet_season::NONE);
}

TEST(PetSeason, AprilIsShowers) {
  EXPECT_EQ(seasonOn(2027, 3, 31), pet_season::NONE);
  EXPECT_EQ(seasonOn(2027, 4, 1), pet_season::SHOWERS);
  EXPECT_EQ(seasonOn(2027, 4, 30), pet_season::SHOWERS);
  EXPECT_EQ(seasonOn(2027, 5, 1), pet_season::NONE);
}

TEST(PetSeason, LeapYearsMoveNoBoundary) {
  EXPECT_EQ(seasonOn(2028, 2, 29), pet_season::NONE);
  EXPECT_EQ(seasonOn(2028, 3, 31), pet_season::NONE);
  EXPECT_EQ(seasonOn(2028, 4, 1), pet_season::SHOWERS);
  EXPECT_EQ(seasonOn(2028, 11, 30), pet_season::NONE);
  EXPECT_EQ(seasonOn(2028, 12, 1), pet_season::WINTER);
  EXPECT_EQ(seasonOn(2100, 3, 1), pet_season::NONE);  // no 29 February in 2100
  EXPECT_EQ(seasonOn(2000, 12, 31), pet_season::WINTER);
  // Every day from 1990 to 2110 against its date.
  for (int32_t d = day(1990, 1, 1); d <= day(2110, 12, 31); ++d) {
    const reading_log::Date date = reading_log::dateOf(d);
    const Season want = date.month == 12 || (date.month == 1 && date.day <= 6) ? pet_season::WINTER
                        : date.month == 4                                      ? pet_season::SHOWERS
                                                                               : pet_season::NONE;
    ASSERT_EQ(pet_season::at(d), want) << date.year << "-" << date.month << "-" << date.day;
  }
}

TEST(PetSeason, NoSeasonWithoutTheClock) {
  EXPECT_EQ(pet_season::at(reading_log::NO_DAY), pet_season::NONE);
  EXPECT_EQ(pet_season::at(-400), pet_season::NONE);
  EXPECT_EQ(key(overlay(pet_season::at(reading_log::NO_DAY), reading_log::NO_DAY)), 0u);
}

// --- The overlay.

TEST(CoverScenery, NothingOutOfSeason) {
  const Overlay o = overlay(pet_season::NONE, day(2027, 6, 1));
  EXPECT_FALSE(draws(o));
  EXPECT_EQ(drawn(o), blank(0xFF));
  EXPECT_EQ(drawn(o, 0x00), blank(0x00));
  EXPECT_EQ(key(o), 0u);
}

TEST(CoverScenery, SnowAndRainDrawSomething) {
  for (const bool onPicture : {false, true}) {
    for (const Season s : {pet_season::WINTER, pet_season::SHOWERS}) {
      const Overlay o = overlay(s, s == pet_season::WINTER ? WINTER_DAY : APRIL_DAY, BAND_FLOOR, onPicture);
      EXPECT_TRUE(draws(o));
      EXPECT_NE(drawn(o), blank(0xFF)) << s;
      EXPECT_NE(drawn(o, 0x00), blank(0x00)) << s;
    }
  }
}

// The same inputs draw the same rows, in any order: the pet's kept rows are
// drawn on their own, after the whole frame.
TEST(CoverScenery, SameInputsSameRowsInAnyOrder) {
  for (const Season s : {pet_season::WINTER, pet_season::SHOWERS}) {
    for (const bool onPicture : {false, true}) {
      const Overlay o = overlay(s, WINTER_DAY + 3, BAND_FLOOR, onPicture);
      const Page whole = drawn(o);
      EXPECT_EQ(drawn(o), whole);
      const Overlay copy = o;
      EXPECT_EQ(drawn(copy), whole);
      for (const int y : {437, 402, 366, 420, 401, 436, 380, 0, 535}) {
        uint8_t row[ROW_BYTES];
        memset(row, 0xFF, sizeof(row));
        applyRow(o, y, row);
        EXPECT_EQ(0, memcmp(row, &whole[static_cast<size_t>(y) * ROW_BYTES], ROW_BYTES)) << y;
      }
      for (int y = BAND_FLOOR - 1; y >= BAND_FLOOR - PET_STRIP; --y) {  // the pet's rows, backwards
        uint8_t row[ROW_BYTES];
        memset(row, 0xFF, sizeof(row));
        applyRow(o, y, row);
        ASSERT_EQ(0, memcmp(row, &whole[static_cast<size_t>(y) * ROW_BYTES], ROW_BYTES)) << y;
      }
    }
  }
}

TEST(CoverScenery, ANewScatterEachDay) {
  for (const Season s : {pet_season::WINTER, pet_season::SHOWERS}) {
    const int32_t first = s == pet_season::WINTER ? day(2026, 12, 1) : day(2027, 4, 1);
    int same = 0;
    for (int i = 0; i < 30; ++i) same += drawn(overlay(s, first + i)) == drawn(overlay(s, first + i + 1));
    EXPECT_EQ(same, 0) << s;
  }
}

// Only rows [first, floor), never more than BAND_ROWS over the floor, and
// never off the display; on white and on black, so a ring counts too.
TEST(CoverScenery, DrawsOnlyInItsRows) {
  for (int32_t d = WINTER_DAY; d < WINTER_DAY + 40; ++d) {
    for (const Season s : {pet_season::WINTER, pet_season::SHOWERS}) {
      for (const int floor : {BAND_FLOOR, HEIGHT, 342, 60, PET_STRIP}) {
        for (const int rows : {BAND_ROWS + 40, BAND_ROWS, 50, PET_STRIP, 17, 9, 1}) {
          for (const bool onPicture : {false, true}) {
            Overlay o = overlay(s, d, floor, onPicture);
            o.first = floor - rows;
            const int lowest = std::max({0, floor - rows, floor - BAND_ROWS});
            for (const uint8_t fill : {uint8_t{0xFF}, uint8_t{0x00}}) {
              int first = 0, last = 0;
              changedRows(drawn(o, fill), blank(fill), first, last);
              if (last < 0) continue;
              ASSERT_GE(first, lowest) << d << " " << floor << " " << rows;
              ASSERT_LT(last, floor) << d << " " << floor << " " << rows;
            }
          }
        }
      }
    }
  }
}

TEST(CoverScenery, NothingWithNoRowsOrAFloorOffTheDisplay) {
  for (const Season s : {pet_season::WINTER, pet_season::SHOWERS}) {
    Overlay o = overlay(s, WINTER_DAY);
    o.first = o.floor;
    EXPECT_FALSE(draws(o));
    EXPECT_EQ(key(o), 0u);
    EXPECT_EQ(drawn(o, 0x00), blank(0x00));
    o.first = o.floor + 9;
    EXPECT_FALSE(draws(o));
    EXPECT_EQ(drawn(o, 0x00), blank(0x00));
    for (const int floor : {0, -5, HEIGHT + 1, 9999}) {
      const Overlay off = overlay(s, WINTER_DAY, floor);
      EXPECT_FALSE(draws(off)) << floor;
      EXPECT_EQ(key(off), 0u) << floor;
      EXPECT_EQ(drawn(off, 0x00), blank(0x00)) << floor;
    }
  }
}

// A mark is drawn whole or not at all: with fewer rows, each mark left is one
// the full band draws, pixel for pixel, and none is part of one.
TEST(CoverScenery, MarksAreWholeOrLeftOut) {
  for (int32_t d = WINTER_DAY; d < WINTER_DAY + 30; ++d) {
    for (const Season s : {pet_season::WINTER, pet_season::SHOWERS}) {
      for (const bool onPicture : {false, true}) {
        // Black marks change a white page; pale ones a black page.
        const uint8_t fill = onPicture ? 0x00 : 0xFF;
        const Overlay full = overlay(s, d, BAND_FLOOR, onPicture);
        std::vector<int> fullLabels;
        const std::vector<Box> fullMarks = marks(changed(drawn(full, fill), blank(fill)), &fullLabels);
        for (const int rows : {60, 45, PET_STRIP, 25, 17, 12}) {
          Overlay cut = full;
          cut.first = BAND_FLOOR - rows;
          std::vector<int> labels;
          const std::vector<uint8_t> mask = changed(drawn(cut, fill), blank(fill));
          const std::vector<Box> left = marks(mask, &labels);
          for (size_t i = 0; i < mask.size(); ++i) {
            if (!mask[i]) continue;
            ASSERT_GE(fullLabels[i], 0) << "a pixel the full band leaves alone";
            ASSERT_EQ(left[labels[i]].pixels, fullMarks[fullLabels[i]].pixels)
                << "a mark cut at " << rows << " rows, day " << d << " season " << s << " picture " << onPicture;
          }
        }
      }
    }
  }
}

// Bold, for a display about 14% reflective: what shows of each mark is at
// least 3x3, and every pixel of it is in a 2x2 block of its own, as the pet's
// are. Black marks on white for a page; white marks on black for a picture.
TEST(CoverScenery, MarksAreBold) {
  for (int32_t d = WINTER_DAY; d < WINTER_DAY + 20; ++d) {
    for (const Season s : {pet_season::WINTER, pet_season::SHOWERS}) {
      for (const bool onPicture : {false, true}) {
        const uint8_t fill = onPicture ? 0x00 : 0xFF;
        const std::vector<uint8_t> mask = changed(drawn(overlay(s, d, BAND_FLOOR, onPicture), fill), blank(fill));
        for (const Box& b : marks(mask)) {
          ASSERT_GE(b.right - b.left + 1, 3);
          ASSERT_GE(b.bottom - b.top + 1, 3);
        }
        const auto set = [&mask](const int x, const int y) {
          return x >= 0 && y >= 0 && x < WIDTH && y < HEIGHT && mask[static_cast<size_t>(y) * WIDTH + x];
        };
        for (int y = 0; y < HEIGHT; ++y) {
          for (int x = 0; x < WIDTH; ++x) {
            if (!set(x, y)) continue;
            bool inBlock = false;
            for (int dy = -1; dy <= 0 && !inBlock; ++dy) {
              for (int dx = -1; dx <= 0 && !inBlock; ++dx) {
                inBlock = set(x + dx, y + dy) && set(x + dx + 1, y + dy) && set(x + dx, y + dy + 1) &&
                          set(x + dx + 1, y + dy + 1);
              }
            }
            ASSERT_TRUE(inBlock) << x << "," << y << " day " << d << " season " << s << " picture " << onPicture;
          }
        }
      }
    }
  }
}

// The pet's own rows are kept sparse: less ink there than in the rows above.
TEST(CoverScenery, ThePetsRowsAreSparse) {
  for (const Season s : {pet_season::WINTER, pet_season::SHOWERS}) {
    long strip = 0, above = 0;
    for (int32_t d = WINTER_DAY; d < WINTER_DAY + 60; ++d) {
      const std::vector<uint8_t> mask = changed(drawn(overlay(s, d)), blank(0xFF));
      for (int y = BAND_FLOOR - BAND_ROWS; y < BAND_FLOOR; ++y) {
        for (int x = 0; x < WIDTH; ++x) {
          (y >= BAND_FLOOR - PET_STRIP ? strip : above) += mask[static_cast<size_t>(y) * WIDTH + x];
        }
      }
    }
    EXPECT_LT(strip * 3, above * 2) << s;  // under two thirds of the ink above
    EXPECT_GT(strip, 0) << s;
  }
}

// Snow lies on the floor, and only where there is floor: on Book info, the
// bar as far as the reader has got.
TEST(CoverScenery, SnowLiesOnTheFloorOnly) {
  int lying = 0;
  for (int32_t d = WINTER_DAY; d < WINTER_DAY + 30; ++d) {
    Overlay o = overlay(pet_season::WINTER, d, 342);
    o.left = 24;
    o.right = 200;
    const std::vector<uint8_t> mask = changed(drawn(o, 0x00), blank(0x00));
    for (int x = 0; x < WIDTH; ++x) {
      if (!mask[static_cast<size_t>(341) * WIDTH + x]) continue;
      ++lying;
      ASSERT_GE(x, o.left);
      ASSERT_LT(x, o.right);
    }
  }
  EXPECT_GT(lying, 0);
}

// firstRow over a white page with ink on rows `inkRows`, its rows read as
// the display reads them.
int firstRowOver(const std::vector<int>& inkRows, const int floor = BAND_FLOOR) {
  Page page = blank(0xFF);
  for (const int y : inkRows) page[static_cast<size_t>(y) * ROW_BYTES + ROW_BYTES / 2] = 0xF0;
  return firstRow(floor, [&page](const int y, uint8_t* row) {
    memcpy(row, &page[static_cast<size_t>(y) * ROW_BYTES], ROW_BYTES);
    return true;
  });
}

// A page set in type keeps the scenery TEXT_GAP rows under its lowest ink.
TEST(CoverScenery, StaysClearOfAPagesType) {
  EXPECT_EQ(firstRowOver({}), BAND_FLOOR - BAND_ROWS);
  EXPECT_EQ(firstRowOver({BAND_FLOOR - BAND_ROWS - TEXT_GAP - 1}), BAND_FLOOR - BAND_ROWS);  // too high to matter
  EXPECT_EQ(firstRowOver({BAND_FLOOR - BAND_ROWS - TEXT_GAP}), BAND_FLOOR - BAND_ROWS + 1);
  EXPECT_EQ(firstRowOver({380, 396}), 396 + 1 + TEXT_GAP);  // the jacket's author line
  EXPECT_EQ(firstRowOver({414}), 414 + 1 + TEXT_GAP);       // a long last line
  // The floor's own ink, such as Book info's bar, is not the page's type.
  EXPECT_EQ(firstRowOver({BAND_FLOOR, BAND_FLOOR + 5}), BAND_FLOOR - BAND_ROWS);
  EXPECT_GE(firstRowOver({BAND_FLOOR - 1}), BAND_FLOOR);
  uint8_t row[ROW_BYTES];
  memset(row, 0xFF, sizeof(row));
  EXPECT_FALSE(inked(row));
  row[ROW_BYTES - 1] = 0xFE;
  EXPECT_TRUE(inked(row));
  for (int32_t d = WINTER_DAY; d < WINTER_DAY + 30; ++d) {
    // Type down to row 414: no mark, nor its ring, within TEXT_GAP of it.
    for (const Season s : {pet_season::WINTER, pet_season::SHOWERS}) {
      Overlay o = overlay(s, d);
      o.first = firstRowOver({414});
      int first = 0, last = 0;
      changedRows(drawn(o, 0x00), blank(0x00), first, last);
      if (last >= 0) ASSERT_GE(first, 414 + 1 + TEXT_GAP);
    }
    // Type right down to the floor: nothing at all.
    Overlay none = overlay(pet_season::WINTER, d);
    none.first = firstRowOver({BAND_FLOOR - 1});
    EXPECT_EQ(key(none), 0u);
    EXPECT_EQ(drawn(none, 0x00), blank(0x00));
  }
}

// The rows read are those from TEXT_GAP over the band down to the floor, in
// order; a row that cannot be read leaves the page clear.
TEST(CoverScenery, FirstRowReadsTheBandAndTheGapAboveIt) {
  std::vector<int> asked;
  const int first = firstRow(BAND_FLOOR, [&asked](const int y, uint8_t* row) {
    asked.push_back(y);
    memset(row, 0xFF, ROW_BYTES);
    return true;
  });
  EXPECT_EQ(first, BAND_FLOOR - BAND_ROWS);
  ASSERT_EQ(asked.size(), static_cast<size_t>(BAND_ROWS + TEXT_GAP));
  for (size_t i = 0; i < asked.size(); ++i)
    ASSERT_EQ(asked[i], BAND_FLOOR - BAND_ROWS - TEXT_GAP + static_cast<int>(i));

  const auto failsAt = [](const int bad) {
    return [bad](const int y, uint8_t* row) {
      memset(row, 0xFF, ROW_BYTES);
      return y != bad;
    };
  };
  for (const int bad : {BAND_FLOOR - BAND_ROWS - TEXT_GAP, 400, BAND_FLOOR - 1}) {
    Overlay o = overlay(pet_season::WINTER, WINTER_DAY);
    o.first = firstRow(BAND_FLOOR, failsAt(bad));
    EXPECT_EQ(o.first, BAND_FLOOR) << bad;
    EXPECT_FALSE(draws(o)) << bad;
    EXPECT_EQ(key(o), 0u) << bad;
  }
}

// Type ending just over the floor leaves too few rows for any mark: nothing
// drawn, and a key of 0.
TEST(CoverScenery, TypeJustOverTheFloorKeysNothing) {
  struct Case {
    Season season;
    int lowestInk;
  };
  // Winter's smallest mark is a heap on the floor, 5 rows; April's a drop, 11.
  for (const Case c : {Case{pet_season::WINTER, BAND_FLOOR - 13}, Case{pet_season::SHOWERS, BAND_FLOOR - 19}}) {
    for (int32_t d = WINTER_DAY; d < WINTER_DAY + 30; ++d) {
      Overlay o = overlay(c.season, d);
      o.first = firstRowOver({c.lowestInk});
      ASSERT_FALSE(draws(o)) << static_cast<int>(c.season);
      ASSERT_EQ(key(o), 0u) << static_cast<int>(c.season);
      ASSERT_EQ(drawn(o, 0x00), blank(0x00)) << static_cast<int>(c.season);
    }
  }
}

// --- Which frames have it (cover_scenery::choose).

namespace {
Facts withPet(const bool picture = false) {
  Facts f;
  f.petChosen = true;
  f.picture = picture;
  return f;
}
}  // namespace

TEST(SceneryFrames, APageOrAPictureBehindAChosenPet) {
  EXPECT_EQ(choose(withPet()), Backdrop::PAGE);         // the jacket, Book info, Last line, Highlight
  EXPECT_EQ(choose(withPet(true)), Backdrop::PICTURE);  // a book's cover, the custom image
  Facts colophon = withPet();
  colophon.colophon = true;
  EXPECT_EQ(choose(colophon), Backdrop::PAGE);
}

TEST(SceneryFrames, NoneWithoutAPet) {
  EXPECT_EQ(choose(Facts{}), Backdrop::NONE);
  Facts f;
  f.picture = true;
  EXPECT_EQ(choose(f), Backdrop::NONE);
}

TEST(SceneryFrames, NoneOnTheClocksIfFoundOrTheLogo) {
  for (const bool picture : {false, true}) {
    Facts f = withPet(picture);
    f.largeClock = true;
    EXPECT_EQ(choose(f), Backdrop::NONE);
    f = withPet(picture);
    f.literaryClock = true;  // its how-to page
    EXPECT_EQ(choose(f), Backdrop::NONE);
    f.literaryPack = true;
    EXPECT_EQ(choose(f), Backdrop::NONE);
    f = withPet(picture);
    f.literaryPack = true;  // the pack, whatever the layout
    EXPECT_EQ(choose(f), Backdrop::NONE);
    f = withPet(picture);
    f.ifFound = true;
    EXPECT_EQ(choose(f), Backdrop::NONE);
    f = withPet(picture);
    f.logo = true;
    EXPECT_EQ(choose(f), Backdrop::NONE);
  }
}

// dip-q1f.33: a finished book's colophon in the literary clock's place is a
// page like any other; Clock (large) and If found never show one.
TEST(SceneryFrames, TheLiteraryClocksColophonHasIt) {
  Facts f = withPet();
  f.literaryClock = true;
  f.colophon = true;
  EXPECT_EQ(choose(f), Backdrop::PAGE);
  f = withPet();
  f.colophon = true;
  f.largeClock = true;
  EXPECT_EQ(choose(f), Backdrop::NONE);
  f = withPet();
  f.colophon = true;
  f.ifFound = true;
  EXPECT_EQ(choose(f), Backdrop::NONE);
}

TEST(CoverScenery, TheKeyFollowsWhatItDraws) {
  const Overlay o = overlay(pet_season::WINTER, WINTER_DAY);
  const uint32_t k = key(o);
  EXPECT_NE(k, 0u);
  EXPECT_EQ(k & 1, 1u);
  EXPECT_NE(k, frame_overlays::UNKNOWN_KEY);
  EXPECT_EQ(key(o), k);
  Overlay other = o;
  other.season = pet_season::SHOWERS;
  EXPECT_NE(key(other), k);
  other = o;
  other.day = WINTER_DAY + 1;
  EXPECT_NE(key(other), k);
  other = o;
  other.floor = 342;
  other.first = 342 - BAND_ROWS;
  EXPECT_NE(key(other), k);
  other = o;
  other.first = 421;
  EXPECT_NE(key(other), k);
  other = o;
  other.right = 200;
  EXPECT_NE(key(other), k);
  other = o;
  other.onPicture = true;
  EXPECT_NE(key(other), k);
  // A first row above the band is the band's: the same drawing, the same key.
  other = o;
  other.first = o.floor - BAND_ROWS - 50;
  EXPECT_EQ(key(other), k);
  EXPECT_EQ(drawn(other), drawn(o));
  for (int32_t d = day(2026, 12, 1); d <= day(2027, 1, 6); ++d) {
    for (const bool onPicture : {false, true}) {
      const uint32_t dk = key(overlay(pet_season::WINTER, d, BAND_FLOOR, onPicture));
      ASSERT_NE(dk, 0u);
      ASSERT_NE(dk, frame_overlays::UNKNOWN_KEY);
    }
  }
}

// A floor past the display's edges lies only on the display: the same
// drawing, the same key.
TEST(CoverScenery, TheKeyTakesTheFloorAsDrawn) {
  const Overlay o = overlay(pet_season::WINTER, WINTER_DAY);
  Overlay wider = o;
  wider.left = -30;
  wider.right = WIDTH + 30;
  EXPECT_EQ(drawn(wider), drawn(o));
  EXPECT_EQ(drawn(wider, 0x00), drawn(o, 0x00));
  EXPECT_EQ(key(wider), key(o));
}

// A band too short for the smallest mark, ring and all, draws nothing and
// keys nothing, on any day; one just tall enough draws on some day.
TEST(CoverScenery, ABandTooShortForAnyMarkKeysNothing) {
  for (const Season s : {pet_season::WINTER, pet_season::SHOWERS}) {
    for (const bool onPicture : {false, true}) {
      const int32_t first = s == pet_season::WINTER ? WINTER_DAY : APRIL_DAY;
      const auto band = [&](const int rows, const int32_t d) {
        Overlay o = overlay(s, d, BAND_FLOOR, onPicture);
        o.first = BAND_FLOOR - rows;
        return o;
      };
      const auto drawsOn = [](const Overlay& o) { return drawn(o) != blank(0xFF) || drawn(o, 0x00) != blank(0x00); };
      int fewest = 0;  // the fewest rows any of the days draws in
      for (int rows = 1; rows <= BAND_ROWS && fewest == 0; ++rows) {
        for (int32_t d = first; d < first + 60 && fewest == 0; ++d) {
          if (drawsOn(band(rows, d))) fewest = rows;
        }
      }
      const int season = static_cast<int>(s);
      ASSERT_GT(fewest, 1) << season << " picture " << onPicture;
      for (int rows = 1; rows < fewest; ++rows) {
        for (int32_t d = first; d < first + 60; ++d) {
          ASSERT_FALSE(draws(band(rows, d))) << rows << " rows, season " << season << " picture " << onPicture;
          ASSERT_EQ(key(band(rows, d)), 0u) << rows << " rows, season " << season << " picture " << onPicture;
        }
      }
      EXPECT_TRUE(draws(band(fewest, first))) << season << " picture " << onPicture;
    }
  }
}

// On a page, every pixel round a black mark's ink is white, its corners too:
// a page inked all over touches each mark corner to corner.
TEST(CoverScenery, ABlackMarksRingClearsItsCorners) {
  for (int32_t d = WINTER_DAY; d < WINTER_DAY + 20; ++d) {
    for (const Season s : {pet_season::WINTER, pet_season::SHOWERS}) {
      const Overlay o = overlay(s, d);
      const Page ink = drawn(o);  // the marks' ink alone, on white
      const Page onInk = drawn(o, 0x00);
      int checked = 0;
      for (int y = 0; y < HEIGHT; ++y) {
        for (int x = 0; x < WIDTH; ++x) {
          if (white(ink, x, y)) continue;
          for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
              const int nx = x + dx, ny = y + dy;
              // Under a lying mark is the floor, not its ring.
              if (nx < 0 || nx >= WIDTH || ny < 0 || ny >= o.floor || !white(ink, nx, ny)) continue;
              ASSERT_TRUE(white(onInk, nx, ny)) << nx << "," << ny << " day " << d << " season " << static_cast<int>(s);
              ++checked;
            }
          }
        }
      }
      EXPECT_GT(checked, 0);
    }
  }
}

// Dust and scenery together: the dust keeps the pet's strip clear of dust
// only, the scenery draws there and over the dust, and the key changes with
// either.
TEST(FrameOverlays, DrawsTheDustAndTheSceneryAndKeysBoth) {
  frame_overlays::Overlays both;
  both.dust.level = cover_dust::MAX_LEVEL;
  both.dust.seed = 20420;
  cover_dust::keepClear(both.dust, BAND_FLOOR, HEIGHT - BAND_FLOOR);
  cover_dust::keepClear(both.dust, BAND_FLOOR - PET_HEIGHT, PET_HEIGHT);
  both.scenery = overlay(pet_season::WINTER, WINTER_DAY);
  Page page = blank(0xFF);
  for (int y = 0; y < HEIGHT; ++y) frame_overlays::applyRow(both, y, &page[static_cast<size_t>(y) * ROW_BYTES]);
  Page want = blank(0xFF);
  for (int y = 0; y < HEIGHT; ++y) {
    cover_dust::applyRow(both.dust, y, &want[static_cast<size_t>(y) * ROW_BYTES]);
    applyRow(both.scenery, y, &want[static_cast<size_t>(y) * ROW_BYTES]);
  }
  EXPECT_EQ(page, want);
  const Page sceneryAlone = drawn(both.scenery);
  for (int y = BAND_FLOOR - PET_HEIGHT; y < BAND_FLOOR; ++y) {
    ASSERT_EQ(0, memcmp(&page[static_cast<size_t>(y) * ROW_BYTES], &sceneryAlone[static_cast<size_t>(y) * ROW_BYTES],
                        ROW_BYTES))
        << y;
  }
  EXPECT_NE(page, sceneryAlone);  // and the dust elsewhere

  // Each alone keeps its own key; both together differ from either.
  frame_overlays::Overlays dustOnly = both;
  dustOnly.scenery = Overlay{};
  frame_overlays::Overlays sceneryOnly = both;
  sceneryOnly.dust.level = 0;
  const uint32_t k = frame_overlays::key(both);
  EXPECT_EQ(frame_overlays::key(dustOnly), cover_dust::key(both.dust));
  EXPECT_EQ(frame_overlays::key(sceneryOnly), key(both.scenery));
  EXPECT_NE(k, 0u);
  EXPECT_EQ(k & 1, 1u);
  EXPECT_NE(k, frame_overlays::key(dustOnly));
  EXPECT_NE(k, frame_overlays::key(sceneryOnly));
  frame_overlays::Overlays later = both;
  later.scenery.day += 1;
  EXPECT_NE(frame_overlays::key(later), k);
  later = both;
  later.dust.level -= 1;
  EXPECT_NE(frame_overlays::key(later), k);
  EXPECT_EQ(frame_overlays::key(frame_overlays::Overlays{}), 0u);
}

// Not a check of the device's time: a frame's rows on the host, and the sizes,
// logged so a change that makes them much larger shows.
TEST(CoverScenery, RowsAreCheap) {
  const Overlay o = overlay(pet_season::WINTER, WINTER_DAY);
  constexpr int FRAMES = 200;
  const auto start = std::chrono::steady_clock::now();
  for (int i = 0; i < FRAMES; ++i) EXPECT_FALSE(drawn(o).empty());
  const auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start);
  printf("scenery: %.1f us a frame on the host; Overlay %zu bytes, Overlays %zu bytes\n",
         static_cast<double>(us.count()) / FRAMES, sizeof(Overlay), sizeof(frame_overlays::Overlays));
}
