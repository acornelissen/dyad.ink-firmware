// The moon's phase beside the cover's date (dip-q1f.38).
#include <gtest/gtest.h>

#include <cstdlib>
#include <cstring>

#include "dyadink/MoonPhase.h"
#include "dyadink/ReadingLog.h"

namespace {
using namespace moon_phase;

int32_t day(int year, int month, int d) { return reading_log::dayNumber(year, month, d); }

// The mean model's worst error over 1970-2100, at noon of the UTC date of each
// new moon, quarter and full moon, against Meeus's true phase times (ch. 49
// with its periodic terms): 1.25 days. A phase spans 3.69 days, so the date of
// a true phase still lands in it.
constexpr int64_t TOLERANCE = DAY_SECONDS * 5 / 4;

// How far `day`'s age is from the age at which `phase` is exact, in seconds.
int64_t offFrom(const int32_t d, const int p) {
  int64_t off = age(d) - p * MONTH_SECONDS / PHASES;
  if (off > MONTH_SECONDS / 2) off -= MONTH_SECONDS;
  if (off < -MONTH_SECONDS / 2) off += MONTH_SECONDS;
  return std::llabs(off);
}

struct Known {
  int year, month, day;
};

int litCount(const int p) {
  int n = 0;
  for (int r = 0; r < SIZE; ++r) {
    for (int c = 0; c < SIZE; ++c) n += lit(p, c, r) ? 1 : 0;
  }
  return n;
}

bool white(const uint8_t* line, int x) { return (line[x / 8] >> (7 - x % 8)) & 1; }
}  // namespace

// Solar eclipses happen only at new moon: NASA's eclipse catalogue (Espenak).
TEST(MoonPhase, SolarEclipseDatesAreNewMoons) {
  for (const Known k : {Known{1999, 8, 11}, Known{2017, 8, 21}, Known{2024, 4, 8}, Known{2026, 2, 17},
                        Known{2026, 8, 12}, Known{2027, 8, 2}}) {
    const int32_t d = day(k.year, k.month, k.day);
    EXPECT_EQ(phase(d), NEW) << k.year << "-" << k.month << "-" << k.day;
    EXPECT_LE(offFrom(d, NEW), TOLERANCE) << k.year << "-" << k.month << "-" << k.day;
  }
}

// Lunar eclipses happen only at full moon: the same catalogue.
TEST(MoonPhase, LunarEclipseDatesAreFullMoons) {
  for (const Known k : {Known{2000, 1, 21}, Known{2019, 1, 21}, Known{2022, 11, 8}, Known{2025, 3, 14},
                        Known{2025, 9, 7}, Known{2026, 3, 3}}) {
    const int32_t d = day(k.year, k.month, k.day);
    EXPECT_EQ(phase(d), FULL) << k.year << "-" << k.month << "-" << k.day;
    EXPECT_LE(offFrom(d, FULL), TOLERANCE) << k.year << "-" << k.month << "-" << k.day;
  }
}

// Quarters, from Meeus's algorithm (ch. 49), which gives the eclipses above
// to the minute: 2026-11-17 11:47 UTC first quarter, 2026-12-01 06:08 UTC last
// quarter, 2026-11-24 14:54 UTC full moon.
TEST(MoonPhase, QuartersAndThisMonthsFullMoon) {
  EXPECT_EQ(phase(day(2026, 11, 17)), FIRST_QUARTER);
  EXPECT_LE(offFrom(day(2026, 11, 17), FIRST_QUARTER), TOLERANCE);
  EXPECT_EQ(phase(day(2026, 12, 1)), LAST_QUARTER);
  EXPECT_LE(offFrom(day(2026, 12, 1), LAST_QUARTER), TOLERANCE);
  EXPECT_EQ(phase(day(2026, 11, 24)), FULL);
}

TEST(MoonPhase, EachPhaseIsAnEighthCentredOnItself) {
  for (int p = 0; p < PHASES; ++p) {
    // The boundary after phase p is at (2p + 1) / 16 of the month.
    const int64_t boundary = (2 * p + 1) * MONTH_SECONDS / 16;
    EXPECT_EQ(phaseAtAge(boundary - 1), p);
    EXPECT_EQ(phaseAtAge(boundary + 2), (p + 1) % PHASES);
    EXPECT_EQ(phaseAtAge(p * MONTH_SECONDS / PHASES), p);  // the phase's own moment
  }
  EXPECT_EQ(phaseAtAge(0), NEW);
  EXPECT_EQ(phaseAtAge(MONTH_SECONDS - 1), NEW);  // just before the next new moon
}

TEST(MoonPhase, DaysRunThroughThePhasesInOrder) {
  const int32_t first = day(2026, 1, 1);
  int runStart = first;
  int seen = 1;
  for (int32_t d = first + 1; d < first + 3 * 30; ++d) {
    const int before = phase(d - 1), now = phase(d);
    if (now == before) continue;
    EXPECT_EQ(now, (before + 1) % PHASES) << "day " << d;
    // After the first run, which starts part way: 29.53 / 8 = 3.69 days each.
    if (runStart != first) {
      EXPECT_GE(d - runStart, 3);
      EXPECT_LE(d - runStart, 4);
    }
    runStart = d;
    ++seen;
  }
  EXPECT_GE(seen, 3 * PHASES - 1);  // three months show every phase three times
}

TEST(MoonPhase, AgeStaysInTheMonthBefore1970AndLongAfter) {
  for (const int32_t d : {day(1900, 1, 1), day(1969, 12, 31), int32_t{0}, day(2100, 12, 31)}) {
    EXPECT_GE(age(d), 0);
    EXPECT_LT(age(d), MONTH_SECONDS);
  }
}

TEST(MoonGlyph, NewMoonIsUnlitAndFullMoonIsTheWholeDisc) {
  EXPECT_EQ(litCount(NEW), 0);
  int disc = 0;
  for (int r = 0; r < SIZE; ++r) {
    for (int c = 0; c < SIZE; ++c) {
      disc += inDisc(c, r) ? 1 : 0;
      EXPECT_EQ(lit(FULL, c, r), inDisc(c, r));
    }
  }
  EXPECT_GT(disc, SIZE * SIZE * 3 / 4);  // a disc, not a dot
}

TEST(MoonGlyph, TheLitPartGrowsToFullAndShrinksAgain) {
  for (int p = NEW; p < FULL; ++p) EXPECT_LT(litCount(p), litCount(p + 1)) << p;
  for (int p = FULL; p < WANING_CRESCENT; ++p) EXPECT_GT(litCount(p), litCount(p + 1)) << p;
}

// Northern hemisphere: the waxing moon is lit on the right.
TEST(MoonGlyph, WaxingIsLitOnTheRightAndWaningOnTheLeft) {
  const int mid = SIZE / 2;
  for (const int p : {WAXING_CRESCENT, FIRST_QUARTER, WAXING_GIBBOUS}) {
    EXPECT_TRUE(lit(p, SIZE - 1, mid)) << p;
    EXPECT_FALSE(lit(p, 0, mid)) << p;
  }
  for (const int p : {WANING_GIBBOUS, LAST_QUARTER, WANING_CRESCENT}) {
    EXPECT_TRUE(lit(p, 0, mid)) << p;
    EXPECT_FALSE(lit(p, SIZE - 1, mid)) << p;
  }
  // A crescent and a quarter have nothing lit left of the centre.
  for (const int p : {WAXING_CRESCENT, FIRST_QUARTER}) {
    for (int r = 0; r < SIZE; ++r) {
      for (int c = 0; c <= mid; ++c) EXPECT_FALSE(lit(p, c, r)) << p << " " << c << "," << r;
    }
  }
}

TEST(MoonGlyph, WaningPhasesMirrorWaxingOnes) {
  for (int p = WAXING_CRESCENT; p < FULL; ++p) {
    for (int r = 0; r < SIZE; ++r) {
      for (int c = 0; c < SIZE; ++c) EXPECT_EQ(lit(PHASES - p, c, r), lit(p, SIZE - 1 - c, r)) << p;
    }
  }
}

TEST(MoonGlyph, TheRimShowsInEveryPhaseOnBothBackgrounds) {
  for (int p = 0; p < PHASES; ++p) {
    for (const bool onBand : {true, false}) {
      for (int r = 0; r < SIZE; ++r) {
        for (int c = 0; c < SIZE; ++c) {
          if (onRim(c, r)) EXPECT_TRUE(ink(p, c, r, onBand));
          if (!inDisc(c, r)) EXPECT_FALSE(ink(p, c, r, onBand));
        }
      }
    }
  }
}

// The sunlit part is the light colour: white ink on the band, the paper on
// the large clock's page.
TEST(MoonGlyph, TheSunlitPartIsLightOnBothBackgrounds) {
  for (int r = 0; r < SIZE; ++r) {
    for (int c = 0; c < SIZE; ++c) {
      if (!inDisc(c, r) || onRim(c, r)) continue;
      EXPECT_FALSE(ink(NEW, c, r, true));    // band: a rim
      EXPECT_TRUE(ink(FULL, c, r, true));    // band: a white disc
      EXPECT_TRUE(ink(NEW, c, r, false));    // page: a black disc
      EXPECT_FALSE(ink(FULL, c, r, false));  // page: a rim
    }
  }
}

TEST(MoonBesideDate, DrawnAfterTheDateWhichKeepsItsPlace) {
  const char* date = "24 November 2026";
  for (const bool onBand : {true, false}) {
    const int glyphLeft = cover_date::left(date) + cover_date::width(date) + GAP;
    bool any = false;
    for (int y = 0; y < CLOCK_DATE_TEXT_ROWS; ++y) {
      uint8_t plain[CLOCK_LCD_ROW_BYTES], withMoon[CLOCK_LCD_ROW_BYTES];
      cover_date::line(date, y, onBand, plain);
      cover_date::line(date, y, onBand, withMoon);
      besideDate(FULL, date, y, onBand, withMoon);
      for (int x = 0; x < cover_date::WIDTH; ++x) {
        const bool inGlyph = x >= glyphLeft && x < glyphLeft + SIZE && y >= TOP && y < TOP + SIZE;
        if (!inGlyph) {
          EXPECT_EQ(white(withMoon, x), white(plain, x)) << x << "," << y;
        } else if (white(withMoon, x) == onBand) {
          any = true;
        }
      }
    }
    EXPECT_TRUE(any);
  }
}

TEST(MoonBesideDate, NothingWithNoPhaseOrNoDate) {
  for (const bool onBand : {true, false}) {
    for (int y = 0; y < CLOCK_DATE_TEXT_ROWS; ++y) {
      uint8_t plain[CLOCK_LCD_ROW_BYTES], out[CLOCK_LCD_ROW_BYTES];
      cover_date::line("6 November 2026", y, onBand, plain);
      memcpy(out, plain, sizeof(out));
      besideDate(NONE, "6 November 2026", y, onBand, out);
      EXPECT_EQ(memcmp(out, plain, sizeof(out)), 0);
      cover_date::line("", y, onBand, plain);
      memcpy(out, plain, sizeof(out));
      besideDate(FULL, "", y, onBand, out);
      EXPECT_EQ(memcmp(out, plain, sizeof(out)), 0);
    }
  }
}

TEST(MoonBesideDate, TheLongestDatesMoonStaysOverTheLargeClocksDigits) {
  const char* longest = "30 September 2026";
  const int right = cover_date::left(longest) + cover_date::width(longest) + GAP + SIZE;
  EXPECT_LE(right, (CLOCK_LARGE_LEFT + 2 * CLOCK_LARGE_DIGIT_BYTES) * 8);
}

TEST(MoonBesideDate, CentredOnTheDatesDigits) {
  // The digits' ink rows, from the font's '0'.
  const auto* g = cover_date_font::find('0');
  ASSERT_NE(g, nullptr);
  int top = -1, bottom = -1;
  for (int y = 0; y < cover_date_font::ROWS; ++y) {
    for (int b = 0; b < g->rowBytes; ++b) {
      if (g->bits[y * g->rowBytes + b] == 0) continue;
      if (top < 0) top = y;
      bottom = y;
    }
  }
  ASSERT_GE(top, 0);
  EXPECT_EQ(2 * TOP + SIZE - 1, top + bottom);
}
