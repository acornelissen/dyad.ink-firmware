// Dust and cobwebs on the cover display while the book stays shut (dip-q1f.35).
#include <gtest/gtest.h>

#include <algorithm>
#include <climits>
#include <cstring>
#include <string>
#include <vector>

#include "CoverDustReference.h"
#include "dyadink/CoverDust.h"
#include "dyadink/FrameOverlays.h"
#include "dyadink/PetStats.h"
#include "pet.h"

namespace {
using namespace cover_dust;
using Page = std::vector<uint8_t>;  // HEIGHT rows of ROW_BYTES, 1 = white

constexpr int32_t DAY = 20420;  // a reading day (2025-11-28)

// The page as streamed: white rows, with the dust drawn over each.
Page drawn(Overlay o) {
  Page page(static_cast<size_t>(HEIGHT) * ROW_BYTES, 0xFF);
  for (int y = 0; y < HEIGHT; ++y) applyRow(o, y, &page[static_cast<size_t>(y) * ROW_BYTES]);
  return page;
}

Overlay at(int lvl, uint32_t seed);

Page webOnly(const uint32_t seed, const int lvl) {
  Overlay o = at(lvl, seed);
  Page page(static_cast<size_t>(HEIGHT) * ROW_BYTES, 0xFF);
  for (int y = 0; y < HEIGHT; ++y) detail::cobwebRow(o, y, &page[static_cast<size_t>(y) * ROW_BYTES]);
  return page;
}

// The same page from the row code as first written.
Page drawnByReference(const int lvl, const uint32_t seed) {
  cover_dust_reference::Overlay o;
  o.level = lvl;
  o.seed = seed;
  Page page(static_cast<size_t>(HEIGHT) * ROW_BYTES, 0xFF);
  for (int y = 0; y < HEIGHT; ++y) cover_dust_reference::applyRow(o, y, &page[static_cast<size_t>(y) * ROW_BYTES]);
  return page;
}

Overlay at(const int lvl, const uint32_t seed) {
  Overlay o;
  o.level = lvl;
  o.seed = seed;
  return o;
}

bool inked(const Page& p, const int x, const int y) {
  if (x < 0 || y < 0 || x >= WIDTH || y >= HEIGHT) return false;
  return !((p[static_cast<size_t>(y) * ROW_BYTES + x / 8] >> (7 - x % 8)) & 1);
}

int inkIn(const Page& p, const int x0, const int y0, const int x1, const int y1) {
  int n = 0;
  for (int y = y0; y < y1; ++y) {
    for (int x = x0; x < x1; ++x) n += inked(p, x, y);
  }
  return n;
}

// The page's middle, where the reading is: 64 px in from every edge.
constexpr int MIDDLE = 64;
double middleShare(const Page& p) {
  return static_cast<double>(inkIn(p, MIDDLE, MIDDLE, WIDTH - MIDDLE, HEIGHT - MIDDLE)) /
         ((WIDTH - 2 * MIDDLE) * (HEIGHT - 2 * MIDDLE));
}

// Whether the pixel is one of a 2x2 block of ink: no dust is finer than that.
bool inBlock(const Page& p, const int x, const int y) {
  for (int dy = -1; dy <= 0; ++dy) {
    for (int dx = -1; dx <= 0; ++dx) {
      if (inked(p, x + dx, y + dy) && inked(p, x + dx + 1, y + dy) && inked(p, x + dx, y + dy + 1) &&
          inked(p, x + dx + 1, y + dy + 1)) {
        return true;
      }
    }
  }
  return false;
}
}  // namespace

// A frame that failed to go up is recorded as UNKNOWN_KEY, so the next
// sleep streams it again: no overlays may ever have that key.
TEST(CoverDust, NoOverlaysHaveTheUnknownKey) {
  frame_overlays::Overlays none{};
  EXPECT_EQ(frame_overlays::key(none), 0u);
  for (uint32_t seed = 0; seed < 2000; ++seed) {
    for (int level = 1; level <= 20; ++level) {
      frame_overlays::Overlays o{};
      o.dust.level = level;
      o.dust.seed = seed;
      ASSERT_NE(frame_overlays::key(o), frame_overlays::UNKNOWN_KEY) << seed << " " << level;
      ASSERT_NE(frame_overlays::key(o), 0u) << seed << " " << level;
    }
  }
}

TEST(CoverDust, NoDustOnTheFirstTwoDaysWithoutReading) {
  for (int days = 0; days < FIRST_DAY; ++days) {
    EXPECT_EQ(level(daysUnread(DAY, DAY + days)), 0) << days;
    EXPECT_EQ(drawn(at(level(daysUnread(DAY, DAY + days)), DAY)), drawn(at(0, DAY))) << days;
  }
  EXPECT_EQ(FIRST_DAY, 3);
  EXPECT_EQ(level(daysUnread(DAY, DAY + 3)), 1);
  EXPECT_GT(inkIn(drawn(at(level(daysUnread(DAY, DAY + 3)), DAY)), 0, 0, WIDTH, HEIGHT), 0);
}

TEST(CoverDust, NoDustWithTheDayUnknown) {
  EXPECT_EQ(daysUnread(NO_DAY, DAY), 0);
  EXPECT_EQ(daysUnread(DAY, NO_DAY), 0);
  EXPECT_EQ(daysUnread(NO_DAY, NO_DAY), 0);
  EXPECT_EQ(daysUnread(-12345, DAY), 0);  // RTC memory that is not a day
  const Page white(static_cast<size_t>(HEIGHT) * ROW_BYTES, 0xFF);
  EXPECT_EQ(drawn(at(0, DAY)), white);
  EXPECT_EQ(drawn(at(-3, DAY)), white);
}

TEST(CoverDust, NoDustWhenTheClockIsSetBack) {
  EXPECT_EQ(daysUnread(DAY + 1, DAY), 0);
  EXPECT_EQ(daysUnread(DAY + 400, DAY), 0);
  EXPECT_EQ(daysUnread(DAY, DAY), 0);
}

TEST(CoverDust, GetsNoWorseAfterTheLimit) {
  EXPECT_EQ(level(daysUnread(DAY, DAY + LAST_DAY)), MAX_LEVEL);
  EXPECT_LT(level(daysUnread(DAY, DAY + LAST_DAY - 1)), MAX_LEVEL);
  const Page limit = drawn(at(level(daysUnread(DAY, DAY + LAST_DAY)), DAY));
  for (const int32_t days : {22, 30, 365, 100000}) {
    EXPECT_EQ(level(daysUnread(DAY, DAY + days)), MAX_LEVEL) << days;
    EXPECT_EQ(drawn(at(level(daysUnread(DAY, DAY + days)), DAY)), limit) << days;
  }
  EXPECT_EQ(drawn(at(MAX_LEVEL + 7, DAY)), limit);  // a level past the limit draws the limit
}

TEST(CoverDust, OnlyAccumulates) {
  for (const uint32_t seed : {1u, 777u, 20420u, 0xDEADBEEFu, 4000000000u}) {
    Page before = drawn(at(0, seed));
    int count = 0;
    for (int lvl = 1; lvl <= MAX_LEVEL; ++lvl) {
      const Page now = drawn(at(lvl, seed));
      for (size_t i = 0; i < now.size(); ++i) {
        ASSERT_EQ(now[i] & before[i], now[i]) << "seed " << seed << " level " << lvl << " byte " << i;
      }
      const int n = inkIn(now, 0, 0, WIDTH, HEIGHT);
      EXPECT_GT(n, count) << "seed " << seed << " level " << lvl;
      count = n;
      before = now;
    }
  }
}

TEST(CoverDust, CobwebsFromTheSeventhDayInTheTopCorners) {
  EXPECT_EQ(COBWEB_LEVEL, level(7));
  constexpr int REACH = static_cast<int>(detail::WEB_MAX) + 3;
  for (const uint32_t seed : {3u, 20420u, 99999u}) {
    for (int lvl = 0; lvl < COBWEB_LEVEL; ++lvl) {
      EXPECT_EQ(inkIn(webOnly(seed, lvl), 0, 0, WIDTH, HEIGHT), 0) << lvl;
    }
    int lowest = -1;  // the web's lowest inked row
    for (int lvl = COBWEB_LEVEL; lvl <= MAX_LEVEL; ++lvl) {
      const Page web = webOnly(seed, lvl);
      int bottom = -1;
      for (int y = 0; y < HEIGHT; ++y) {
        for (int x = 0; x < WIDTH; ++x) {
          if (!inked(web, x, y)) continue;
          bottom = y;
          const int dx = x < WIDTH / 2 ? x : WIDTH - 1 - x;  // from the nearer top corner
          ASSERT_LE(dx * dx + y * y, REACH * REACH) << x << "," << y;
        }
      }
      EXPECT_GE(bottom, lowest) << lvl;
      lowest = bottom;
      EXPECT_GT(inkIn(web, 0, 0, WIDTH / 2, HEIGHT), 0) << lvl;
      EXPECT_GT(inkIn(web, WIDTH / 2, 0, WIDTH, HEIGHT), 0) << lvl;
    }
    EXPECT_GT(inkIn(webOnly(seed, MAX_LEVEL), 0, 0, WIDTH, HEIGHT),
              2 * inkIn(webOnly(seed, COBWEB_LEVEL), 0, 0, WIDTH, HEIGHT));
  }
}

// At the limit, the dust covers at most 1% of the page's middle on any seed,
// and at most 8% of any 32x32 px patch of it (about two lines of text), so
// the words stay clear; along the edges it is several times as thick.
TEST(CoverDust, MiddleStaysReadableAtTheLimit) {
  double most = 0, sum = 0, edgeSum = 0;
  int worstPatch = 0;
  constexpr int SEEDS = 400;
  constexpr int BORDER = 24;
  for (uint32_t seed = 0; seed < SEEDS; ++seed) {
    const Page page = drawn(at(MAX_LEVEL, seed * 2654435761u + 12345));
    const double share = middleShare(page);
    most = std::max(most, share);
    sum += share;
    for (int y = MIDDLE; y + 32 <= HEIGHT - MIDDLE; y += 8) {
      for (int x = MIDDLE; x + 32 <= WIDTH - MIDDLE; x += 8) {
        worstPatch = std::max(worstPatch, inkIn(page, x, y, x + 32, y + 32));
      }
    }
    const int all = inkIn(page, 0, 0, WIDTH, HEIGHT);
    const int inner = inkIn(page, BORDER, BORDER, WIDTH - BORDER, HEIGHT - BORDER);
    edgeSum += static_cast<double>(all - inner) / (WIDTH * HEIGHT - (WIDTH - 2 * BORDER) * (HEIGHT - 2 * BORDER));
  }
  RecordProperty("middle_mean_percent", std::to_string(100 * sum / SEEDS));
  RecordProperty("middle_most_percent", std::to_string(100 * most));
  RecordProperty("patch_most_percent", std::to_string(100.0 * worstPatch / (32 * 32)));
  RecordProperty("border_mean_percent", std::to_string(100 * edgeSum / SEEDS));
  EXPECT_LE(most, 0.01);
  EXPECT_LE(worstPatch, 32 * 32 * 8 / 100);
  EXPECT_GT(edgeSum / SEEDS, 6 * sum / SEEDS);
}

TEST(CoverDust, NothingInTheRowsKeptClear) {
  // As the cover gives them: the band and the date under it, the pet's strip
  // above a progress bar, and the finish forecast's rows.
  constexpr int BAND = 438, STRIP = 300 - PET_HEIGHT, FORECAST = 360, FORECAST_ROWS = 21;
  for (const uint32_t seed : {5u, 20420u}) {
    for (int lvl = 1; lvl <= MAX_LEVEL; lvl += 6) {
      Overlay o = at(lvl, seed);
      keepClear(o, BAND, HEIGHT - BAND);
      keepClear(o, STRIP, PET_HEIGHT);
      keepClear(o, FORECAST, FORECAST_ROWS);
      const Page page = drawn(o);
      EXPECT_EQ(inkIn(page, 0, BAND, WIDTH, HEIGHT), 0);
      EXPECT_EQ(inkIn(page, 0, STRIP, WIDTH, STRIP + PET_HEIGHT), 0);
      EXPECT_EQ(inkIn(page, 0, FORECAST, WIDTH, FORECAST + FORECAST_ROWS), 0);
      EXPECT_GT(inkIn(page, 0, 0, WIDTH, STRIP), 0);
      // Elsewhere as without them, but for specks that would reach into them,
      // left out whole: beside them, only less.
      const Page free = drawn(at(lvl, seed));
      for (int y = 0; y < BAND; ++y) {
        if ((y >= STRIP && y < STRIP + PET_HEIGHT) || (y >= FORECAST && y < FORECAST + FORECAST_ROWS)) continue;
        const size_t at = static_cast<size_t>(y) * ROW_BYTES;
        const bool beside = (y >= STRIP - 7 && y < STRIP) || (y >= FORECAST - 7 && y < FORECAST) ||
                            (y >= STRIP + PET_HEIGHT && y < STRIP + PET_HEIGHT + 7) ||
                            (y >= FORECAST + FORECAST_ROWS && y < FORECAST + FORECAST_ROWS + 7) || y >= BAND - 7;
        for (int b = 0; b < ROW_BYTES; ++b) {
          if (beside) {
            ASSERT_EQ(page[at + b] | free[at + b], page[at + b]) << y;  // its ink is the free page's
          } else {
            ASSERT_EQ(page[at + b], free[at + b]) << y;
          }
        }
      }
    }
  }
}

TEST(CoverDust, RowsThatCannotBeKeptClearMeanNoDust) {
  Overlay o = at(MAX_LEVEL, DAY);
  for (int i = 0; i < MAX_CLEAR; ++i) keepClear(o, i * 10, 5);
  EXPECT_EQ(o.level, MAX_LEVEL);
  keepClear(o, 0, 0);  // an empty span takes no room
  EXPECT_EQ(o.level, MAX_LEVEL);
  keepClear(o, 400, 10);
  EXPECT_EQ(o.level, 0);
  const Page white(static_cast<size_t>(HEIGHT) * ROW_BYTES, 0xFF);
  EXPECT_EQ(drawn(o), white);
}

TEST(CoverDust, TheSameDayAndSeedGiveTheSameDust) {
  for (int lvl = 1; lvl <= MAX_LEVEL; ++lvl) EXPECT_EQ(drawn(at(lvl, 42)), drawn(at(lvl, 42))) << lvl;
  EXPECT_NE(drawn(at(MAX_LEVEL, 42)), drawn(at(MAX_LEVEL, 43)));
}

TEST(CoverDust, StaysInTheRowItIsGiven) {
  constexpr int GUARD = 16;
  uint8_t buffer[GUARD + ROW_BYTES + GUARD];
  for (const int row : {INT_MIN, -1, HEIGHT, HEIGHT + 5, INT_MAX}) {
    memset(buffer, 0xFF, sizeof(buffer));
    Overlay o = at(MAX_LEVEL, DAY);
    applyRow(o, row, buffer + GUARD);
    for (const uint8_t b : buffer) ASSERT_EQ(b, 0xFF) << row;
  }
  for (const uint32_t seed : {1u, 2u, 3u}) {
    for (int row = 0; row < HEIGHT; ++row) {
      memset(buffer, 0xFF, sizeof(buffer));
      Overlay o = at(MAX_LEVEL, seed);
      applyRow(o, row, buffer + GUARD);
      for (int i = 0; i < GUARD; ++i) {
        ASSERT_EQ(buffer[i], 0xFF) << row;
        ASSERT_EQ(buffer[GUARD + ROW_BYTES + i], 0xFF) << row;
      }
    }
  }
}

TEST(CoverDust, NothingFinerThanTwoPixels) {
  for (const auto& shape : detail::SHAPES) {
    Page page(static_cast<size_t>(HEIGHT) * ROW_BYTES, 0xFF);
    for (int r = 0; r < shape.height; ++r) {
      for (int c = 0; c < shape.width; ++c) {
        if (shape.rows[r] & (0x80 >> c)) {
          page[static_cast<size_t>(r + 10) * ROW_BYTES + (c + 16) / 8] &=
              static_cast<uint8_t>(~(0x80 >> ((c + 16) % 8)));
        }
      }
    }
    for (int y = 0; y < 20; ++y) {
      for (int x = 0; x < 32; ++x) {
        if (inked(page, x, y)) EXPECT_TRUE(inBlock(page, x, y)) << int{shape.width} << "x" << int{shape.height};
      }
    }
  }
  // Rows kept clear that cut through cell rows and webs, as the pet's strip
  // over the band (402), the band (438) and a Book info bar's strip do.
  const auto keptClear = [](Overlay o) {
    keepClear(o, 85, 9);
    keepClear(o, 263, 36);
    keepClear(o, 402, 36);
    keepClear(o, 438, HEIGHT - 438);
    return o;
  };
  for (const uint32_t seed : {11u, 20420u, 31337u, 0xFFFFFFFFu}) {
    for (const Page& page : {drawn(at(MAX_LEVEL, seed)), drawn(at(COBWEB_LEVEL, seed)), webOnly(seed, MAX_LEVEL),
                             webOnly(seed, COBWEB_LEVEL + 3), drawn(keptClear(at(MAX_LEVEL, seed))),
                             drawn(keptClear(at(COBWEB_LEVEL + 4, seed)))}) {
      for (int y = 0; y < HEIGHT; ++y) {
        for (int x = 0; x < WIDTH; ++x) {
          if (inked(page, x, y)) ASSERT_TRUE(inBlock(page, x, y)) << "seed " << seed << " at " << x << "," << y;
        }
      }
    }
  }
}

// The dust comes the day the cover pet turns mopey for want of reading, and
// goes when it cheers up: the two count from the same last reading day.
TEST(CoverDust, AgreesWithThePetsMood) {
  for (int32_t today = DAY - 5; today <= DAY + 40; ++today) {
    const bool mopey = pet_mood(today, DAY, PET_NO_DAY) == PET_MOOD_MOPEY;
    EXPECT_EQ(level(daysUnread(DAY, today)) > 0, mopey) << today - DAY;
  }
  EXPECT_EQ(level(daysUnread(DAY, NO_DAY)), 0);
  EXPECT_NE(pet_mood(PET_NO_DAY, DAY, PET_NO_DAY), PET_MOOD_MOPEY);
}

// The streaming paths draw every overlay through frame_overlays: the dust
// there is the dust here, and its key tells when what is due has changed.
TEST(FrameOverlays, DrawsTheDustAndKeysWhatItDraws) {
  frame_overlays::Overlays overlays;
  EXPECT_EQ(frame_overlays::key(overlays), 0u);
  overlays.dust = at(9, 77);
  cover_dust::keepClear(overlays.dust, 438, HEIGHT - 438);
  Page page(static_cast<size_t>(HEIGHT) * ROW_BYTES, 0xFF);
  for (int y = 0; y < HEIGHT; ++y) frame_overlays::applyRow(overlays, y, &page[static_cast<size_t>(y) * ROW_BYTES]);
  EXPECT_EQ(page, drawn(overlays.dust));
  EXPECT_EQ(frame_overlays::key(overlays), cover_dust::key(overlays.dust));
  EXPECT_NE(frame_overlays::key(overlays), 0u);
  frame_overlays::Overlays later = overlays;
  later.dust.level = 10;
  EXPECT_NE(frame_overlays::key(later), frame_overlays::key(overlays));
  later.dust = at(9, 78);  // read again, and as long without since
  EXPECT_NE(frame_overlays::key(later), frame_overlays::key(overlays));
  later.dust.level = 0;
  EXPECT_EQ(frame_overlays::key(later), 0u);
}

// The rows as drawn now, with the frame's work kept between rows, are the
// rows the first, row-at-a-time code drew, pixel for pixel.
TEST(CoverDust, DrawsTheSameRowsAsTheReference) {
  for (const uint32_t seed : {0u, 1u, 11u, 777u, 20420u, 31337u, 0xDEADBEEFu, 0xFFFFFFFFu}) {
    for (int lvl = 0; lvl <= MAX_LEVEL + 1; ++lvl) {
      ASSERT_EQ(drawn(at(lvl, seed)), drawnByReference(lvl, seed)) << "seed " << seed << " level " << lvl;
    }
  }
  for (uint32_t seed = 0; seed < 200; ++seed) {
    const uint32_t s = seed * 2654435761u + 12345;
    for (const int lvl : {1, COBWEB_LEVEL, 12, MAX_LEVEL}) {
      ASSERT_EQ(drawn(at(lvl, s)), drawnByReference(lvl, s)) << "seed " << s << " level " << lvl;
    }
  }
}

// One frame's work is kept between rows, and drawn in any order the rows
// come out the same: the pet's strip is drawn after the whole frame.
TEST(CoverDust, RowsInAnyOrderComeOutTheSame) {
  Overlay o = at(MAX_LEVEL, 99);
  const Page whole = drawn(o);
  for (const int y : {420, 5, 433, 0, 102, 101, 535, 7, 8}) {
    uint8_t row[ROW_BYTES];
    memset(row, 0xFF, sizeof(row));
    applyRow(o, y, row);
    EXPECT_EQ(0, memcmp(row, &whole[static_cast<size_t>(y) * ROW_BYTES], ROW_BYTES)) << y;
  }
  o.level = 4;  // a changed level is worked out afresh
  EXPECT_EQ(drawn(o), drawn(at(4, 99)));
}

// The dust and the pet's mood count from one last reading day
// (pet_stats::lastRead): the pet only adds the day it was first chosen.
TEST(CoverDust, CountsFromTheDayThePetIsFedBy) {
  pet_stats::Stats stats;
  EXPECT_EQ(pet_stats::lastRead(stats, pet_stats::NO_DAY, 0), pet_stats::NO_DAY);  // nothing read: no dust
  EXPECT_EQ(pet_stats::lastRead(stats, DAY, 60000), DAY);                          // no pet: the log alone
  EXPECT_EQ(pet_stats::lastRead(stats, DAY, 0), pet_stats::NO_DAY);                // a log day with nothing read
  stats.lastReadDay = DAY - 4;
  EXPECT_EQ(pet_stats::lastRead(stats, DAY - 6, 1000), DAY - 4);
  EXPECT_EQ(pet_stats::lastRead(stats, DAY - 1, 1000), DAY - 1);
  for (int32_t today = DAY - 6; today <= DAY + 30; ++today) {
    const int32_t read = pet_stats::lastRead(stats, DAY - 1, 1000);
    EXPECT_EQ(pet_stats::lastFed(stats, PET_HOWARD, DAY - 1, 1000), read);  // not adopted: the same day
    const bool mopey =
        pet_mood(today, pet_stats::lastFed(stats, PET_HOWARD, DAY - 1, 1000), PET_NO_DAY) == PET_MOOD_MOPEY;
    EXPECT_EQ(level(daysUnread(read, today)) > 0, mopey) << today - DAY;
  }
}
