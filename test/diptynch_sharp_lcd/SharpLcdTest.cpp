// Sharp LS032B7DD02 command encoding (LD-29205C figures 6-7 and 6-8, table 6-5).
#include <gtest/gtest.h>

#include <vector>

#include "diptynch/SharpLcd.h"

TEST(SharpLcd, LineHeaderCarriesTheModeOnlyOnTheFirstLine) {
  uint8_t h[2];
  sharp_lcd::lineHeader(1, true, h);  // M0=1 M1=0 M2=0, 3 dummy, then AG0=1
  EXPECT_EQ(h[0], 0x82);
  EXPECT_EQ(h[1], 0x00);
  sharp_lcd::lineHeader(1, false, h);  // later lines: 6 dummy, then the address
  EXPECT_EQ(h[0], 0x02);
  EXPECT_EQ(h[1], 0x00);
}

TEST(SharpLcd, AddressGoesOutLeastSignificantBitFirst) {
  uint8_t h[2];
  sharp_lcd::lineHeader(81, false, h);   // 81 = AG0 + AG4 + AG6
  EXPECT_EQ(h[0], 0x02);                 // AG0 in bit 1, AG1 in bit 0
  EXPECT_EQ(h[1], 0x28);                 // AG2..AG9 in bits 7..0
  sharp_lcd::lineHeader(536, false, h);  // 536 = AG3 + AG4 + AG9
  EXPECT_EQ(h[0], 0x00);
  EXPECT_EQ(h[1], 0x61);
  sharp_lcd::lineHeader(2, false, h);  // AG1
  EXPECT_EQ(h[0], 0x01);
}

TEST(SharpLcd, BurstIsLinesThenTwoDummyBytes) {
  std::vector<uint8_t> rows(3 * sharp_lcd::ROW_BYTES, 0xA5);
  std::vector<uint8_t> out(sharp_lcd::burstBytes(3));
  ASSERT_EQ(out.size(), 3u * 44 + 2);
  sharp_lcd::encodeBurst(10, 3, rows.data(), out.data());
  EXPECT_EQ(out[0] & 0xFC, 0x80);   // first line: update mode
  EXPECT_EQ(out[44] & 0xFC, 0x00);  // second line: dummy bits only
  EXPECT_EQ(out[2], 0xA5);
  EXPECT_EQ(out[43], 0xA5);
  uint8_t h[2];
  sharp_lcd::lineHeader(13, false, h);  // rows 10, 11, 12 are gate lines 11, 12, 13
  EXPECT_EQ(out[88], h[0]);
  EXPECT_EQ(out[89], h[1]);
  EXPECT_EQ(out[132], 0x00);
  EXPECT_EQ(out[133], 0x00);
}

TEST(SharpLcd, AllClearIsM2ThenDummy) {
  EXPECT_EQ(sharp_lcd::ALL_CLEAR[0], 0x20);
  EXPECT_EQ(sharp_lcd::ALL_CLEAR[1], 0x00);
}

// LovyanGFX builds the same header LSB-first and bit-reverses each byte
// (Panel_SharpLCD.inl, prefix_bytes == 2, LS032B7DD02 branch).
namespace {
uint8_t bitrev8(uint8_t b) {
  uint8_t r = 0;
  for (int i = 0; i < 8; ++i) r |= static_cast<uint8_t>(((b >> i) & 1) << (7 - i));
  return r;
}
}  // namespace

TEST(SharpLcd, MatchesLovyanGfxForEveryLine) {
  constexpr uint8_t CMD_UPDATE = 0x01;  // M0, the first bit on the wire
  for (int line = 1; line <= 536; ++line) {
    for (const bool first : {true, false}) {
      const uint8_t lgfx1 = bitrev8(static_cast<uint8_t>((line >> 2) & 0xFF));
      uint8_t lgfx0 = static_cast<uint8_t>((line & 0x03) << 6);
      lgfx0 = bitrev8(first ? static_cast<uint8_t>(lgfx0 | CMD_UPDATE) : lgfx0);
      uint8_t ours[2];
      sharp_lcd::lineHeader(line, first, ours);
      ASSERT_EQ(ours[0], lgfx0) << "line " << line;
      ASSERT_EQ(ours[1], lgfx1) << "line " << line;
    }
  }
}
