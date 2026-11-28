// dip-q1f.29: the cover that wears in (CoverReveal.h).
#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <vector>

#include "dyadink/CoverReveal.h"
#include "dyadink/FrameOverlays.h"

namespace {
constexpr int W = cover_reveal::WIDTH;
constexpr int H = cover_reveal::HEIGHT;
constexpr int ROW_BYTES = cover_reveal::ROW_BYTES;
using Frame = std::vector<uint8_t>;

Frame black() { return Frame(static_cast<size_t>(H) * ROW_BYTES, 0x00); }

bool white(const Frame& f, const int x, const int y) { return (f[y * ROW_BYTES + x / 8] >> (7 - x % 8)) & 1; }

Frame revealed(Frame f, const cover_reveal::Overlay& o) {
  for (int y = 0; y < H; ++y) cover_reveal::applyRow(o, y, &f[y * ROW_BYTES]);
  return f;
}

// Share of the pixels inside the rule left black.
double inkShare(const Frame& f) {
  int ink = 0, all = 0;
  for (int y = 8; y < H - 8; ++y) {
    for (int x = 8; x < W - 8; ++x) {
      ink += !white(f, x, y);
      ++all;
    }
  }
  return static_cast<double>(ink) / all;
}

constexpr uint32_t SEED = 0x1234ABCD;
}  // namespace

TEST(CoverReveal, KeptShareStartsAtTheFloorAndReachesTheWholeCover) {
  EXPECT_EQ(cover_reveal::kept(0), cover_reveal::FLOOR);
  EXPECT_EQ(cover_reveal::kept(100), cover_reveal::FULL);
  EXPECT_EQ(cover_reveal::kept(-5), cover_reveal::kept(0));
  EXPECT_EQ(cover_reveal::kept(250), cover_reveal::FULL);
  for (int p = 1; p <= 100; ++p) EXPECT_GE(cover_reveal::kept(p), cover_reveal::kept(p - 1)) << p;
  // The ease-out: more than half the ink back by a quarter of the book.
  EXPECT_GT(cover_reveal::kept(25), cover_reveal::FULL / 2 - 10);
  EXPECT_LT(cover_reveal::kept(25), cover_reveal::FULL / 2 + 10);
}

TEST(CoverReveal, ThresholdsAreSpreadEvenly) {
  int counts[16] = {};
  for (int y = 0; y < H; ++y) {
    for (int x = 0; x < W; ++x) ++counts[cover_reveal::threshold(x, y, SEED) >> 4];
  }
  const int expected = W * H / 16;
  for (const int c : counts) {
    EXPECT_GT(c, expected * 9 / 10);
    EXPECT_LT(c, expected * 11 / 10);
  }
}

TEST(CoverReveal, KeepsAboutTheKeptShareOfTheInk) {
  for (const int p : {0, 10, 25, 50, 75, 99}) {
    const double share = inkShare(revealed(black(), {p, SEED}));
    const double want = static_cast<double>(cover_reveal::kept(p)) / cover_reveal::FULL;
    EXPECT_NEAR(share, want, 0.02) << p;
  }
}

TEST(CoverReveal, FinishedBookOrUnknownProgressDrawsNothing) {
  Frame f = black();
  f[100] = 0x5A;
  EXPECT_EQ(revealed(f, {100, SEED}), f);
  EXPECT_EQ(revealed(f, {-1, SEED}), f);
  EXPECT_EQ(cover_reveal::key({100, SEED}), 0u);
  EXPECT_EQ(cover_reveal::key({-1, SEED}), 0u);
}

TEST(CoverReveal, NeverAddsInkButTheRule) {
  const Frame page(static_cast<size_t>(H) * ROW_BYTES, 0xFF);  // white
  const Frame out = revealed(page, {0, SEED});
  for (int y = 0; y < H; ++y) {
    for (int x = 0; x < W; ++x) EXPECT_EQ(white(out, x, y), !cover_reveal::onRule(x, y)) << x << "," << y;
  }
}

TEST(CoverReveal, RuleOutlinesTheCoverInsideTheEdge) {
  EXPECT_TRUE(cover_reveal::onRule(cover_reveal::INSET, H / 2));
  EXPECT_TRUE(cover_reveal::onRule(W - 1 - cover_reveal::INSET, H / 2));
  EXPECT_TRUE(cover_reveal::onRule(W / 2, cover_reveal::INSET));
  EXPECT_TRUE(cover_reveal::onRule(W / 2, H - 1 - cover_reveal::INSET));
  EXPECT_FALSE(cover_reveal::onRule(0, H / 2));
  EXPECT_FALSE(cover_reveal::onRule(W / 2, H / 2));
  EXPECT_FALSE(cover_reveal::onRule(cover_reveal::INSET + cover_reveal::RULE, H / 2));
}

TEST(CoverReveal, MoreProgressKeepsEveryPixelKeptBefore) {
  // The grain fills in: ink shown at one sleep stays at the next.
  const Frame low = revealed(black(), {20, SEED});
  const Frame high = revealed(black(), {60, SEED});
  for (int y = 0; y < H; ++y) {
    for (int x = 0; x < W; ++x) {
      if (!white(low, x, y)) EXPECT_FALSE(white(high, x, y)) << x << "," << y;
    }
  }
}

TEST(CoverReveal, SameInputsDrawTheSameRowsInAnyOrder) {
  // The hourly rewrite and the pet's kept rows must match the first draw.
  const cover_reveal::Overlay o{37, SEED};
  const Frame forward = revealed(black(), o);
  Frame backward = black();
  for (int y = H - 1; y >= 0; --y) cover_reveal::applyRow(o, y, &backward[y * ROW_BYTES]);
  EXPECT_EQ(forward, backward);
  EXPECT_EQ(cover_reveal::key(o), cover_reveal::key({37, SEED}));
}

TEST(CoverReveal, BooksDifferAndProgressChangesTheKey) {
  const uint32_t a = cover_reveal::seedFor("/.crosspoint/epub_1/cover_lcd_fill.bin");
  const uint32_t b = cover_reveal::seedFor("/.crosspoint/epub_2/cover_lcd_fill.bin");
  EXPECT_NE(a, b);
  EXPECT_EQ(a, cover_reveal::seedFor("/.crosspoint/epub_1/cover_lcd_fill.bin"));
  EXPECT_NE(revealed(black(), {30, a}), revealed(black(), {30, b}));
  EXPECT_NE(cover_reveal::key({30, a}), cover_reveal::key({31, a}));
  EXPECT_NE(cover_reveal::key({30, a}), cover_reveal::key({30, b}));
  EXPECT_EQ(cover_reveal::key({30, a}) & 1u, 1u);
}

TEST(CoverReveal, RowsOffTheDisplayAreLeftAlone) {
  uint8_t row[ROW_BYTES];
  memset(row, 0, sizeof(row));
  cover_reveal::applyRow({0, SEED}, -1, row);
  cover_reveal::applyRow({0, SEED}, H, row);
  for (const uint8_t b : row) EXPECT_EQ(b, 0);
}

TEST(CoverReveal, GoesUnderTheOtherOverlaysAndKeepsTheirKeys) {
  // With the reveal off, the overlays' key is what it was without it.
  frame_overlays::Overlays o;
  o.dust.level = 5;
  o.dust.seed = 7;
  const uint32_t dustOnly = frame_overlays::key(o);
  EXPECT_EQ(dustOnly, cover_dust::key(o.dust));
  o.reveal = {40, SEED};
  EXPECT_NE(frame_overlays::key(o), dustOnly);
  // Applied first: dust drawn after it stays whole.
  uint8_t withAll[ROW_BYTES];
  uint8_t dustAlone[ROW_BYTES];
  for (int y = 0; y < H; ++y) {
    memset(withAll, 0xFF, sizeof(withAll));
    memset(dustAlone, 0xFF, sizeof(dustAlone));
    frame_overlays::applyRow(o, y, withAll);
    cover_dust::applyRow(o.dust, y, dustAlone);
    for (int b = 0; b < ROW_BYTES; ++b) EXPECT_EQ(withAll[b] & ~dustAlone[b] & 0xFF, 0) << y;
  }
}
