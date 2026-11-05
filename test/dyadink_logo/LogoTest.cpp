// dip-7cg.26/27: the dyad.ink mark, two panels either side of a thin hinge.
#include <gtest/gtest.h>

#include "dyadink/DyadLogo.h"
#include "dyadink/LogoWordmark.h"

using dyad_logo::Rect;

namespace {
int right(const Rect& r) { return r.x + r.w; }
}  // namespace

class MarkSizes : public ::testing::TestWithParam<int> {};

TEST_P(MarkSizes, PanelsMirrorAboutTheHinge) {
  const int size = GetParam();
  const auto m = dyad_logo::mark(size);
  const Rect& leftOuter = m.rects[2];   // panel A's left bar
  const Rect& rightOuter = m.rects[7];  // panel B's right bar
  const Rect& hinge = m.rects[8];
  EXPECT_EQ(leftOuter.x, size - right(rightOuter)) << size;      // mirrored in the box
  EXPECT_LE(std::abs(2 * hinge.x + hinge.w - size), 1) << size;  // the hinge on the centre line
  EXPECT_EQ(m.rects[0].w, m.rects[4].w);                         // both panels the same width
  EXPECT_EQ(m.rects[2].h, m.rects[6].h);
}

TEST_P(MarkSizes, TheHingeStandsClearOfBothPanels) {
  const auto m = dyad_logo::mark(GetParam());
  const Rect& hinge = m.rects[8];
  EXPECT_GT(hinge.x, right(m.rects[3]));  // panel A's right bar
  EXPECT_LT(right(hinge), m.rects[6].x);  // panel B's left bar
  EXPECT_EQ(hinge.y, m.inkTop);
  EXPECT_EQ(hinge.y + hinge.h, m.inkBottom);
}

TEST_P(MarkSizes, TheMarkFitsItsBox) {
  const int size = GetParam();
  for (const Rect& r : dyad_logo::mark(size).rects) {
    EXPECT_GE(r.x, 0);
    EXPECT_GE(r.y, 0);
    EXPECT_LE(right(r), size);
    EXPECT_LE(r.y + r.h, size);
    EXPECT_GT(r.w, 0);
    EXPECT_GT(r.h, 0);
  }
}

INSTANTIATE_TEST_SUITE_P(Sizes, MarkSizes, ::testing::Values(100, 120, 140, 160, 200));

TEST(Wordmark, IsTheGeneratedSize) {
  EXPECT_EQ(sizeof(dyad_logo::WORDMARK),
            static_cast<size_t>(dyad_logo::WORDMARK_ROW_BYTES * dyad_logo::WORDMARK_HEIGHT));
  EXPECT_EQ(dyad_logo::WORDMARK_ROW_BYTES, (dyad_logo::WORDMARK_WIDTH + 7) / 8);
}

// dip-7cg.49: the splash's halves read as one image across the hinge only if
// they sit on the same row, the mark's ink and the wordmark centred together.
TEST(Splash, MarkAndWordmarkShareACentreRow) {
  const auto m = dyad_logo::mark(dyad_logo::SPLASH_MARK);
  for (const int pageHeight : {480, 800}) {
    const int markCentre2 = 2 * dyad_logo::splashMarkTop(pageHeight) + (m.inkBottom - m.inkTop);
    const int wordCentre2 = 2 * dyad_logo::splashWordmarkTop(pageHeight) + dyad_logo::WORDMARK_HEIGHT;
    EXPECT_LE(std::abs(markCentre2 - wordCentre2), 2) << pageHeight;
    EXPECT_LE(std::abs(markCentre2 - pageHeight), 2) << pageHeight;
  }
}
