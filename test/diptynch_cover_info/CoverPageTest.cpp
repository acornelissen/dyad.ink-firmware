// Diptynch cover display pages drawn with GfxRenderer (FW-04 Book info): the
// Portrait strip read back as Sharp rows.
#include <gtest/gtest.h>

#include <vector>

#include "diptynch/CoverPage.h"

namespace {
constexpr int PANEL_WIDTH = 800, PANEL_HEIGHT = 480, ROW_BYTES = PANEL_WIDTH / 8;

// GfxRenderer::drawPixel in Portrait, into a strip from stripFirstRow().
void drawPixel(std::vector<uint8_t>& strip, const int x, const int y, const bool black) {
  const int phyX = y, phyY = PANEL_HEIGHT - 1 - x;
  const int row = phyY - cover_page::stripFirstRow(PANEL_HEIGHT);
  ASSERT_GE(row, 0);
  ASSERT_LT(row, cover_page::STRIP_ROWS);
  uint8_t& b = strip[row * ROW_BYTES + phyX / 8];
  const uint8_t bit = static_cast<uint8_t>(1 << (7 - phyX % 8));
  b = black ? (b & ~bit) : (b | bit);
}

bool white(const uint8_t* row, const int x) { return (row[x / 8] >> (7 - x % 8)) & 1; }
}  // namespace

TEST(CoverPage, StripCoversThePageColumns) {
  EXPECT_EQ(cover_page::stripFirstRow(PANEL_HEIGHT), PANEL_HEIGHT - cover_frame::WIDTH);
  EXPECT_LE(cover_frame::HEIGHT, PANEL_WIDTH);  // page rows are panel columns
}

TEST(CoverPage, PixelsLandWhereTheyWereDrawn) {
  std::vector<uint8_t> strip(cover_page::STRIP_ROWS * ROW_BYTES, 0xFF);
  const int points[][2] = {{0, 0}, {335, 0}, {0, 535}, {335, 535}, {17, 200}, {168, 9}};
  for (const auto& p : points) drawPixel(strip, p[0], p[1], true);
  uint8_t row[cover_frame::ROW_BYTES];
  for (int y = 0; y < cover_frame::HEIGHT; ++y) {
    cover_page::rowFromStrip(strip.data(), ROW_BYTES, y, row);
    for (int x = 0; x < cover_frame::WIDTH; ++x) {
      bool drawn = false;
      for (const auto& p : points) drawn |= p[0] == x && p[1] == y;
      ASSERT_EQ(white(row, x), !drawn) << "x " << x << " y " << y;
    }
  }
}
