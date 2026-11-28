// dip-q1f.27: the loupe's regions (comic panels, else a grid), their scaling
// onto panel B and the steps through them across pages.
#include <gtest/gtest.h>

#include <cstdint>
#include <random>
#include <vector>

#include "dyadink/Loupe.h"

using loupe::Rect;
using loupe::Regions;
using loupe::Spot;

namespace {

constexpr int W = 480;
constexpr int H = 800;

// A synthetic page: white unless drawn on.
struct Page {
  int width;
  int height;
  std::vector<uint8_t> px;
  explicit Page(const int w = W, const int h = H, const uint8_t fill = 255)
      : width(w), height(h), px(static_cast<size_t>(w) * h, fill) {}
  void fill(const Rect& r, const uint8_t v) {
    for (int y = r.y; y < r.bottom(); ++y)
      for (int x = r.x; x < r.right(); ++x) px[static_cast<size_t>(y) * width + x] = v;
  }
  // A drawn panel: a black border `t` thick round some art (grey shapes).
  void panel(const Rect& r, const int t = 2) {
    fill(r, 0);
    fill(Rect{r.x + t, r.y + t, r.w - 2 * t, r.h - 2 * t}, 255);
    fill(Rect{r.x + r.w / 4, r.y + r.h / 3, r.w / 3, r.h / 4}, 85);
  }
  loupe::Grey grey() const { return loupe::Grey{px.data(), width, height}; }
};

// Panels a margin in from the edges, `gutter` apart, `cols` by `rows`.
std::vector<Rect> gridOf(const int cols, const int rows, const int gutter, const int margin = 20) {
  std::vector<Rect> out;
  const int cw = (W - 2 * margin - (cols - 1) * gutter) / cols;
  const int ch = (H - 2 * margin - (rows - 1) * gutter) / rows;
  for (int r = 0; r < rows; ++r)
    for (int c = 0; c < cols; ++c) out.push_back(Rect{margin + c * (cw + gutter), margin + r * (ch + gutter), cw, ch});
  return out;
}

// A found panel matches a drawn one to within a pixel or two at each edge.
void expectNear(const Rect& got, const Rect& want, const int tolerance = 2) {
  EXPECT_NEAR(got.x, want.x, tolerance);
  EXPECT_NEAR(got.y, want.y, tolerance);
  EXPECT_NEAR(got.right(), want.right(), tolerance);
  EXPECT_NEAR(got.bottom(), want.bottom(), tolerance);
}

}  // namespace

TEST(LoupePanels, AGridReadsRowByRowLeftToRight) {
  Page page;
  const auto drawn = gridOf(2, 3, 12);
  for (const auto& r : drawn) page.panel(r);
  const Regions found = loupe::findPanels(page.grey(), false);
  ASSERT_EQ(found.count, 6);
  EXPECT_TRUE(found.panels);
  for (int i = 0; i < 6; ++i) expectNear(found.rect[i], drawn[i]);
}

TEST(LoupePanels, MangaReadsEachRowRightToLeft) {
  Page page;
  const auto drawn = gridOf(2, 3, 12);
  for (const auto& r : drawn) page.panel(r);
  const Regions found = loupe::findPanels(page.grey(), true);
  ASSERT_EQ(found.count, 6);
  const int order[6] = {1, 0, 3, 2, 5, 4};
  for (int i = 0; i < 6; ++i) expectNear(found.rect[i], drawn[order[i]]);
}

TEST(LoupePanels, UnevenRowsKeepTheirOwnColumns) {
  Page page;
  // One wide panel, then a third and two thirds, then three across.
  const std::vector<Rect> drawn = {
      {20, 20, 440, 200},  {20, 232, 140, 260},  {172, 232, 288, 260},
      {20, 504, 140, 276}, {172, 504, 140, 276}, {324, 504, 136, 276},
  };
  for (const auto& r : drawn) page.panel(r);
  const Regions found = loupe::findPanels(page.grey(), false);
  ASSERT_EQ(found.count, 6);
  for (int i = 0; i < 6; ++i) expectNear(found.rect[i], drawn[i]);
}

TEST(LoupePanels, ATallPanelBesideTwoReadsLeftColumnFirst) {
  Page page;
  const Rect tall{20, 20, 200, 760};
  const Rect top{232, 20, 228, 374};
  const Rect bottom{232, 406, 228, 374};
  page.panel(tall);
  page.panel(top);
  page.panel(bottom);
  Regions found = loupe::findPanels(page.grey(), false);
  ASSERT_EQ(found.count, 3);
  expectNear(found.rect[0], tall);
  expectNear(found.rect[1], top);
  expectNear(found.rect[2], bottom);
  found = loupe::findPanels(page.grey(), true);
  ASSERT_EQ(found.count, 3);
  expectNear(found.rect[0], top);
  expectNear(found.rect[1], bottom);
  expectNear(found.rect[2], tall);
}

TEST(LoupePanels, BlackGuttersWork) {
  Page page(W, H, 0);
  const auto drawn = gridOf(2, 2, 14);
  for (const auto& r : drawn) {
    page.fill(r, 255);
    page.fill(Rect{r.x + 30, r.y + 40, 60, 50}, 0);  // art inside
  }
  const Regions found = loupe::findPanels(page.grey(), false);
  ASSERT_EQ(found.count, 4);
  // A panel is trimmed to the art differing from the background: here, all of it.
  for (int i = 0; i < 4; ++i) expectNear(found.rect[i], drawn[i]);
}

TEST(LoupePanels, ANoisyScanStillSplits) {
  Page page;
  const auto drawn = gridOf(2, 3, 10);
  for (const auto& r : drawn) page.panel(r);
  std::mt19937 rng(7);
  std::uniform_int_distribution<int> any(0, W * H - 1);
  std::uniform_int_distribution<int> light(180, 255);
  // Paper grain everywhere, and lone specks at 0.5% of the page.
  for (auto& v : page.px) {
    if (v == 255) v = static_cast<uint8_t>(light(rng));
  }
  for (int i = 0; i < W * H / 200; ++i) page.px[any(rng)] = 0;
  const Regions found = loupe::findPanels(page.grey(), false);
  ASSERT_EQ(found.count, 6);
  for (int i = 0; i < 6; ++i) expectNear(found.rect[i], drawn[i], 3);
}

TEST(LoupePanels, ACaptionBetweenRowsIsNoRegion) {
  Page page;
  page.panel(Rect{20, 20, 440, 340});
  page.fill(Rect{60, 372, 300, 14}, 0);  // a caption line, thinner than a panel
  page.panel(Rect{20, 400, 440, 380});
  const Regions found = loupe::findPanels(page.grey(), false);
  ASSERT_EQ(found.count, 2);
  expectNear(found.rect[0], Rect{20, 20, 440, 340});
  expectNear(found.rect[1], Rect{20, 400, 440, 380});
}

TEST(LoupePanels, ACaptionAcrossAColumnGutterDoesNotCloseIt) {
  Page page;
  const auto drawn = gridOf(2, 2, 40);
  for (const auto& r : drawn) page.panel(r);
  page.fill(Rect{100, drawn[0].bottom() + 14, 280, 12}, 0);  // spans the column gutter
  const Regions found = loupe::findPanels(page.grey(), false);
  ASSERT_EQ(found.count, 4);
  for (int i = 0; i < 4; ++i) expectNear(found.rect[i], drawn[i]);
}

TEST(LoupePanels, ASplashPageHasNone) {
  Page page;
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; ++x) page.px[static_cast<size_t>(y) * W + x] = static_cast<uint8_t>((x * 7 + y * 3) % 256);
  EXPECT_EQ(loupe::findPanels(page.grey(), false).count, 0);
}

TEST(LoupePanels, PanelsWithNoGuttersAreNone) {
  Page page;
  // Borders touch: one shape, no gutter to cut.
  for (const auto& r : gridOf(2, 3, 0)) page.panel(r);
  EXPECT_EQ(loupe::findPanels(page.grey(), false).count, 0);
}

TEST(LoupePanels, TooManyPanelsAreNone) {
  Page page;
  for (const auto& r : gridOf(4, 4, 10)) page.panel(r);
  EXPECT_EQ(loupe::findPanels(page.grey(), false).count, 0);
}

TEST(LoupePanels, ABlankPageHasNone) {
  Page page;
  EXPECT_EQ(loupe::findPanels(page.grey(), false).count, 0);
  EXPECT_EQ(loupe::findPanels(loupe::Grey{}, false).count, 0);
}

TEST(LoupePanels, ArtOnTooLittleOfThePageIsNone) {
  Page page;
  // Two small figures far apart: panels in name only.
  page.panel(Rect{20, 20, 60, 90});
  page.panel(Rect{400, 690, 60, 90});
  EXPECT_EQ(loupe::findPanels(page.grey(), false).count, 0);
}

TEST(LoupeRegions, TheFallbackIsTheArtInQuarters) {
  Page page;
  page.fill(Rect{40, 40, 400, 720}, 60);  // a splash: no gutters
  const Regions r = loupe::regionsFor(page.grey(), false);
  ASSERT_EQ(r.count, 4);
  EXPECT_FALSE(r.panels);
  EXPECT_EQ(r.rect[0], (Rect{40, 40, 200, 360}));
  EXPECT_EQ(r.rect[1], (Rect{240, 40, 200, 360}));
  EXPECT_EQ(r.rect[3], (Rect{240, 400, 200, 360}));
}

TEST(LoupeRegions, TheFallbackCoversABlankPageAndMirrorsForManga) {
  Page page;
  const Regions r = loupe::regionsFor(page.grey(), true);
  ASSERT_EQ(r.count, 4);
  EXPECT_EQ(r.rect[0], (Rect{240, 0, 240, 400}));  // right column first: a quarter fills panel B
  EXPECT_EQ(r.rect[1], (Rect{0, 0, 240, 400}));
}

TEST(LoupeRegions, ALandscapeAreaIsInQuartersToo) {
  const Regions r = loupe::grid(Rect{0, 0, 300, 200}, false);
  ASSERT_EQ(r.count, 4);
  EXPECT_EQ(r.rect[0], (Rect{0, 0, 150, 100}));
  EXPECT_EQ(r.rect[1], (Rect{150, 0, 150, 100}));
  EXPECT_EQ(r.rect[2], (Rect{0, 100, 150, 100}));
}

TEST(LoupeRegions, FoundPanelsWinOverTheGrid) {
  Page page;
  for (const auto& r : gridOf(2, 2, 12)) page.panel(r);
  const Regions r = loupe::regionsFor(page.grey(), false);
  EXPECT_EQ(r.count, 4);
  EXPECT_TRUE(r.panels);
}

TEST(LoupeScale, FitKeepsTheAspectAndCentres) {
  const Rect box{0, 0, 480, 760};
  EXPECT_EQ(loupe::fit(240, 266, box), (Rect{0, 114, 480, 532}));  // width-bound: 2x
  EXPECT_EQ(loupe::fit(200, 760, box), (Rect{140, 0, 200, 760}));  // height-bound: 1x
  EXPECT_EQ(loupe::fit(480, 100, box), (Rect{0, 330, 480, 100}));
  EXPECT_EQ(loupe::fit(100, 100, Rect{10, 20, 50, 80}), (Rect{10, 35, 50, 50}));
  EXPECT_TRUE(loupe::fit(0, 10, box).empty());
}

TEST(LoupeScale, LevelsRunBlackToWhite) {
  EXPECT_EQ(loupe::level(0), 0);
  EXPECT_EQ(loupe::level(85), 1);
  EXPECT_EQ(loupe::level(170), 2);
  EXPECT_EQ(loupe::level(255), 3);
  EXPECT_EQ(loupe::level(40), 0);
  EXPECT_EQ(loupe::level(50), 1);
}

TEST(LoupeScale, ARegionIsEnlargedIntoItsPlaceAndTheRestIsWhite) {
  // 4x4 source: the left half black, the right half white.
  Page src(4, 4, 255);
  src.fill(Rect{0, 0, 2, 4}, 0);
  std::vector<uint8_t> out(10 * 10, 0);
  const Rect dst{1, 1, 8, 8};
  loupe::scale(src.grey(), Rect{0, 0, 4, 4}, dst, out.data(), 10, 10);
  for (int x = 0; x < 10; ++x) {
    EXPECT_EQ(out[x], 3) << "top margin white";
    EXPECT_EQ(out[9 * 10 + x], 3) << "bottom margin white";
  }
  // Rows are uniform; far left black, far right white, a grey step between.
  for (int y = 1; y < 9; ++y) {
    EXPECT_EQ(out[y * 10 + 0], 3);
    EXPECT_EQ(out[y * 10 + 1], 0);
    EXPECT_EQ(out[y * 10 + 3], 0);
    EXPECT_EQ(out[y * 10 + 6], 3);
    EXPECT_EQ(out[y * 10 + 8], 3);
    EXPECT_EQ(out[y * 10 + 9], 3);
    EXPECT_GT(out[y * 10 + 5], out[y * 10 + 4]);  // the edge goes through grey
  }
}

TEST(LoupeScale, OnlyTheRegionIsDrawn) {
  // A black square at (2,2)-(4,4) of an 8x8 page; the region is exactly it.
  Page src(8, 8, 255);
  src.fill(Rect{2, 2, 2, 2}, 0);
  std::vector<uint8_t> out(6 * 6, 0);
  loupe::scale(src.grey(), Rect{2, 2, 2, 2}, Rect{0, 0, 6, 6}, out.data(), 6, 6);
  for (const uint8_t v : out) EXPECT_EQ(v, 0);
}

TEST(LoupeSteps, NextWalksTheRegionsThenTheNextPage) {
  EXPECT_EQ(loupe::next(Spot{3, 0}, 6, 10), (Spot{3, 1}));
  EXPECT_EQ(loupe::next(Spot{3, 5}, 6, 10), (Spot{4, 0}));
  EXPECT_EQ(loupe::next(Spot{9, 5}, 6, 10), (Spot{9, 5}));  // the book's last region stays
  EXPECT_EQ(loupe::next(Spot{3, loupe::LAST}, 4, 10), (Spot{4, 0}));
}

TEST(LoupeSteps, PrevWalksBackToThePreviousPagesLastRegion) {
  EXPECT_EQ(loupe::prev(Spot{3, 2}, 6), (Spot{3, 1}));
  EXPECT_EQ(loupe::prev(Spot{3, 0}, 6), (Spot{2, loupe::LAST}));
  EXPECT_EQ(loupe::prev(Spot{0, 0}, 6), (Spot{0, 0}));
  // LAST resolves once the page's regions are known.
  EXPECT_EQ(loupe::resolve(loupe::LAST, 4), 3);
  EXPECT_EQ(loupe::resolve(9, 4), 3);
  EXPECT_EQ(loupe::resolve(-5, 4), 0);
  EXPECT_EQ(loupe::resolve(loupe::LAST, 0), 0);
  EXPECT_EQ(loupe::prev(Spot{2, loupe::LAST}, 4), (Spot{2, 2}));
}

TEST(LoupeSteps, PageKeysTurnWholePagesToTheirFirstRegion) {
  EXPECT_EQ(loupe::nextPage(Spot{3, 4}, 10), (Spot{4, 0}));
  EXPECT_EQ(loupe::nextPage(Spot{9, 4}, 10), (Spot{9, 4}));
  EXPECT_EQ(loupe::prevPage(Spot{3, 4}), (Spot{2, 0}));
  EXPECT_EQ(loupe::prevPage(Spot{0, 4}), (Spot{0, 4}));
}

TEST(LoupeFrame, SitsOutsideTheRegionAndInsideThePage) {
  const Rect page{0, 0, 480, 800};
  EXPECT_EQ(loupe::frameAround(Rect{100, 100, 50, 60}, 0, 0, 3, page), (Rect{97, 97, 56, 66}));
  EXPECT_EQ(loupe::frameAround(Rect{0, 0, 480, 800}, 0, 0, 3, page), page);
  EXPECT_EQ(loupe::frameAround(Rect{10, 10, 20, 20}, 40, 50, 0, page), (Rect{50, 60, 20, 20}));
}

TEST(LoupePanels, APageNumberUnderThePanelsIsLeftOut) {
  Page page;
  const auto drawn = gridOf(2, 2, 12, 20);
  for (const auto& r : drawn) page.panel(r);
  page.fill(Rect{232, 788, 16, 8}, 0);  // "12" in the bottom margin
  const Regions found = loupe::findPanels(page.grey(), false);
  ASSERT_EQ(found.count, 4);
  expectNear(found.rect[0], drawn[0]);
  expectNear(found.rect[1], drawn[1]);
}

TEST(LoupePanels, APageOfTextIsNone) {
  Page page;
  // Thirty lines of "text": each thinner than a panel, so they join up.
  for (int line = 0; line < 30; ++line) page.fill(Rect{30, 30 + line * 24, 420, 12}, 0);
  EXPECT_EQ(loupe::findPanels(page.grey(), false).count, 0);
  EXPECT_EQ(loupe::regionsFor(page.grey(), false).count, 4);  // the grid, over the text
}
