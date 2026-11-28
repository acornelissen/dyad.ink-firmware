// dip-q1f.26: a page drawn at full size into a panel-layout frame, made small
// for the contact sheet: each 5 x 5 block to one pixel, its ink darkened and
// dithered, the right way up in both portrait orientations.
#include <gtest/gtest.h>

#include <vector>

#include "dyadink/ContactSheet.h"
#include "dyadink/Thumbnail.h"

using thumbnail::Frame;

namespace {
// The panel's own layout: 800 x 480, as GfxRenderer's framebuffer.
constexpr int PANEL_W = 800;
constexpr int PANEL_H = 480;
constexpr int WIDTH_BYTES = PANEL_W / 8;
constexpr int W = contact_sheet::THUMB_W;
constexpr int H = contact_sheet::THUMB_H;

struct Page {
  std::vector<uint8_t> bits = std::vector<uint8_t>(WIDTH_BYTES * PANEL_H, 0xFF);  // white
  bool inverted = false;

  // GfxRenderer::drawPixel's portrait mappings.
  void ink(const int x, const int y) {
    const int px = inverted ? PANEL_W - 1 - y : y;
    const int py = inverted ? x : PANEL_H - 1 - x;
    bits[py * WIDTH_BYTES + px / 8] &= static_cast<uint8_t>(~(0x80 >> (px % 8)));
  }
  void fill(const int x0, const int y0, const int w, const int h) {
    for (int y = y0; y < y0 + h; ++y) {
      for (int x = x0; x < x0 + w; ++x) ink(x, y);
    }
  }
  Frame frame() const { return Frame{bits.data(), WIDTH_BYTES, PANEL_W, PANEL_H, inverted}; }
};

std::vector<uint8_t> shrink(const Page& page) {
  std::vector<uint8_t> out(contact_sheet::THUMB_BYTES, 0xAA);
  thumbnail::downsample(page.frame(), contact_sheet::PAGE_W, contact_sheet::PAGE_H, contact_sheet::SCALE, out.data());
  return out;
}

int inkIn(const std::vector<uint8_t>& t, const int x0, const int y0, const int w, const int h) {
  int n = 0;
  for (int y = y0; y < y0 + h; ++y) {
    for (int x = x0; x < x0 + w; ++x) n += thumbnail::thumbInk(t.data(), W, x, y);
  }
  return n;
}
}  // namespace

TEST(Thumbnail, ReadsThePortraitPageFromThePanelLayout) {
  for (const bool inverted : {false, true}) {
    Page p;
    p.inverted = inverted;
    p.ink(0, 0);
    p.ink(479, 799);
    EXPECT_TRUE(thumbnail::inkAt(p.frame(), 0, 0)) << inverted;
    EXPECT_TRUE(thumbnail::inkAt(p.frame(), 479, 799)) << inverted;
    EXPECT_FALSE(thumbnail::inkAt(p.frame(), 479, 0)) << inverted;
    EXPECT_FALSE(thumbnail::inkAt(p.frame(), 0, 799)) << inverted;
  }
}

TEST(Thumbnail, AWhitePageIsWhite) {
  const auto t = shrink(Page{});
  EXPECT_EQ(inkIn(t, 0, 0, W, H), 0);
}

TEST(Thumbnail, ABlackPageIsBlack) {
  Page p;
  p.fill(0, 0, 480, 800);
  EXPECT_EQ(inkIn(shrink(p), 0, 0, W, H), W * H);
}

TEST(Thumbnail, ABlockLandsAtAFifthOfItsPlaceBothWaysUp) {
  for (const bool inverted : {false, true}) {
    Page p;
    p.inverted = inverted;
    p.fill(100, 200, 50, 100);  // pixels 20..29 across, 40..59 down
    const auto t = shrink(p);
    EXPECT_EQ(inkIn(t, 20, 40, 10, 20), 200) << inverted;
    EXPECT_EQ(inkIn(t, 0, 0, W, H), 200) << inverted;
  }
}

TEST(Thumbnail, TheTopLeftCornerStaysTopLeft) {
  // An upside-down page drawn upside down still shows its corner where it was.
  for (const bool inverted : {false, true}) {
    Page p;
    p.inverted = inverted;
    p.fill(0, 0, 10, 10);
    const auto t = shrink(p);
    EXPECT_EQ(inkIn(t, 0, 0, 2, 2), 4) << inverted;
    EXPECT_EQ(inkIn(t, W - 2, H - 2, 2, 2), 0) << inverted;
  }
}

TEST(Thumbnail, ATextLineReadsAsAGreyBar) {
  // Every other row inked over 5 rows (3 of 5) and a third of the columns:
  // 6 of 25, doubled to about half grey.
  Page p;
  for (int y = 0; y < 5; y += 2) {
    for (int x = 0; x < 480; x += 3) p.ink(x, 400 + y);
  }
  const auto t = shrink(p);
  const int line = inkIn(t, 0, 80, W, 1);
  EXPECT_GT(line, W / 4);
  EXPECT_LT(line, W * 3 / 4);
  EXPECT_EQ(inkIn(t, 0, 79, W, 1) + inkIn(t, 0, 81, W, 1), 0);  // white above and below
}

TEST(Thumbnail, DarkerBlocksShowMoreBlack) {
  int last = -1;
  for (int ink = 0; ink <= 25; ++ink) {
    int black = 0;
    for (int y = 0; y < 4; ++y) {
      for (int x = 0; x < 4; ++x) black += thumbnail::dark(ink, 25, x, y);
    }
    EXPECT_GE(black, last) << ink;
    last = black;
  }
  EXPECT_EQ(last, 16);
  int none = 0;
  for (int y = 0; y < 4; ++y) {
    for (int x = 0; x < 4; ++x) none += thumbnail::dark(0, 25, x, y);
  }
  EXPECT_EQ(none, 0);
}

TEST(Thumbnail, HalfTheBlockInkedIsAlreadyFullBlack) {
  // GAIN 2: 13 of 25 doubles past the whole block.
  for (int y = 0; y < 4; ++y) {
    for (int x = 0; x < 4; ++x) EXPECT_TRUE(thumbnail::dark(13, 25, x, y));
  }
}

TEST(Thumbnail, OnePixelInABlockShowsAtMostOneInSixteen) {
  int black = 0;
  for (int y = 0; y < 4; ++y) {
    for (int x = 0; x < 4; ++x) black += thumbnail::dark(1, 25, x, y);
  }
  EXPECT_EQ(black, 1);
}
