#include <EpdFont.h>
#include <EpdFontFamily.h>
#include <FontDecompressor.h>
#include <Utf8.h>
#include <gtest/gtest.h>
#include <zlib.h>

#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

// The vendored uzlib ships without its checksum sources; one-shot raw inflate never calls them.
extern "C" uint32_t uzlib_adler32(const void*, unsigned int, uint32_t) { std::abort(); }
extern "C" uint32_t uzlib_crc32(const void*, unsigned int, uint32_t) { std::abort(); }

namespace {

// Byte-aligned 2-bit rows, as fontconvert stores them before DEFLATE. Each glyph
// is 5x1, so a row spans two bytes and getBitmap must repack it.
constexpr uint8_t kAligned[] = {0x11, 0x40, 0x22, 0x80, 0x33, 0xC0};

std::vector<uint8_t> rawDeflate(const uint8_t* data, size_t size) {
  z_stream zs{};
  EXPECT_EQ(deflateInit2(&zs, 9, Z_DEFLATED, -15, 9, Z_DEFAULT_STRATEGY), Z_OK);
  std::vector<uint8_t> out(deflateBound(&zs, size));
  zs.next_in = const_cast<uint8_t*>(data);
  zs.avail_in = size;
  zs.next_out = out.data();
  zs.avail_out = out.size();
  EXPECT_EQ(deflate(&zs, Z_FINISH), Z_STREAM_END);
  out.resize(zs.total_out);
  deflateEnd(&zs);
  return out;
}

constexpr uint32_t FIRST = 0x100;

std::vector<uint8_t> deflateRaw(const std::vector<uint8_t>& in) {
  z_stream zs{};
  EXPECT_EQ(deflateInit2(&zs, 9, Z_DEFLATED, -15, 9, Z_DEFAULT_STRATEGY), Z_OK);
  std::vector<uint8_t> out(deflateBound(&zs, in.size()));
  zs.next_in = const_cast<uint8_t*>(in.data());
  zs.avail_in = static_cast<uInt>(in.size());
  zs.next_out = out.data();
  zs.avail_out = static_cast<uInt>(out.size());
  EXPECT_EQ(deflate(&zs, Z_FINISH), Z_STREAM_END);
  out.resize(zs.total_out);
  deflateEnd(&zs);
  return out;
}

// A compressed font of `glyphCount` square 2-bit glyphs for U+0100 onwards, in
// contiguous groups of `groupSize`. `side` is a multiple of 4, so a glyph's
// byte-aligned and packed forms match. Each glyph's bytes all hold pattern().
struct TestFont {
  std::vector<EpdGlyph> glyphs;
  std::vector<EpdFontGroup> groups;
  std::vector<uint8_t> compressed;
  EpdUnicodeInterval interval{};
  EpdFontData data{};
  uint8_t seed = 0;

  uint8_t pattern(const uint32_t glyphIndex) const { return static_cast<uint8_t>((glyphIndex + seed) % 251 + 1); }
};

std::unique_ptr<TestFont> makeFont(const uint32_t glyphCount, const uint8_t side, const uint16_t groupSize,
                                   const uint8_t seed = 0) {
  auto font = std::make_unique<TestFont>();
  font->seed = seed;
  const uint16_t bytes = side * side / 4;
  for (uint32_t first = 0; first < glyphCount; first += groupSize) {
    const uint32_t count = std::min<uint32_t>(groupSize, glyphCount - first);
    std::vector<uint8_t> raw;
    for (uint32_t i = first; i < first + count; ++i) {
      EpdGlyph glyph{};
      glyph.width = side;
      glyph.height = side;
      glyph.advanceX = side << 4;
      glyph.top = side;
      glyph.dataLength = bytes;
      glyph.dataOffset = static_cast<uint32_t>(raw.size());
      font->glyphs.push_back(glyph);
      raw.insert(raw.end(), bytes, font->pattern(i));
    }
    const auto packed = deflateRaw(raw);
    font->groups.push_back(EpdFontGroup{static_cast<uint32_t>(font->compressed.size()),
                                        static_cast<uint32_t>(packed.size()), static_cast<uint32_t>(raw.size()),
                                        static_cast<uint16_t>(count), first});
    font->compressed.insert(font->compressed.end(), packed.begin(), packed.end());
  }
  font->interval = EpdUnicodeInterval{FIRST, FIRST + glyphCount - 1, 0};
  font->data.bitmap = font->compressed.data();
  font->data.glyph = font->glyphs.data();
  font->data.intervals = &font->interval;
  font->data.intervalCount = 1;
  font->data.is2Bit = true;
  font->data.groups = font->groups.data();
  font->data.groupCount = static_cast<uint16_t>(font->groups.size());
  return font;
}

// UTF-8 for glyphs [first, first + count).
std::string text(const uint32_t first, const uint32_t count) {
  std::string out;
  for (uint32_t i = first; i < first + count; ++i) utf8AppendCodepoint(FIRST + i, out);
  return out;
}

// Every glyph in [first, first + count) comes from a prewarmed slot, with the right bytes.
void expectResident(FontDecompressor& decompressor, const TestFont& font, const uint32_t first, const uint32_t count) {
  decompressor.resetStats();
  for (uint32_t i = first; i < first + count; ++i) {
    const uint8_t* bitmap = decompressor.getBitmap(&font.data, &font.glyphs[i], i);
    ASSERT_NE(nullptr, bitmap) << i;
    for (uint16_t b = 0; b < font.glyphs[i].dataLength; ++b) ASSERT_EQ(font.pattern(i), bitmap[b]) << i;
  }
  EXPECT_EQ(0U, decompressor.getStats().cacheMisses) << "a glyph fell back to the hot group";
  EXPECT_EQ(0U, decompressor.getStats().groupInflates);
}

bool isResident(FontDecompressor& decompressor, const TestFont& font, const uint32_t glyphIndex) {
  decompressor.resetStats();
  decompressor.getBitmap(&font.data, &font.glyphs[glyphIndex], glyphIndex);
  return decompressor.getStats().cacheMisses == 0;
}

uint32_t inflatesFor(FontDecompressor& decompressor, const TestFont& font, const std::string& utf8, const bool merge) {
  decompressor.resetStats();
  EXPECT_EQ(0, decompressor.prewarmCache(&font.data, utf8.c_str(), merge));
  return decompressor.getStats().groupInflates;
}

}  // namespace

TEST(FontDecompressorTest, PrewarmsWithoutMergeInflateEveryTime) {
  const auto font = makeFont(64, 8, 16);
  FontDecompressor decompressor;
  const auto page = text(0, 40);  // groups 0-2
  EXPECT_EQ(3U, inflatesFor(decompressor, *font, page, false));
  EXPECT_EQ(3U, inflatesFor(decompressor, *font, page, false));
  decompressor.clearCache();
  EXPECT_EQ(3U, inflatesFor(decompressor, *font, page, false));
  expectResident(decompressor, *font, 0, 40);
}

TEST(FontDecompressorTest, MergedRepeatTextInflatesNothing) {
  const auto font = makeFont(64, 8, 16);
  FontDecompressor decompressor;
  const auto page = text(0, 40);
  EXPECT_EQ(3U, inflatesFor(decompressor, *font, page, true));
  EXPECT_EQ(0U, inflatesFor(decompressor, *font, page, true));
  EXPECT_EQ(0U, inflatesFor(decompressor, *font, text(5, 10), true));
  expectResident(decompressor, *font, 0, 40);
}

TEST(FontDecompressorTest, MergedNewTextInflatesOnlyTheGroupsOfItsNewGlyphs) {
  const auto font = makeFont(128, 8, 32);
  FontDecompressor decompressor;
  EXPECT_EQ(2U, inflatesFor(decompressor, *font, text(0, 40), true));  // groups 0 and 1
  // Glyphs 20-39 are resident; 40-79 are new and lie in groups 1 and 2.
  EXPECT_EQ(2U, inflatesFor(decompressor, *font, text(20, 60), true));
  expectResident(decompressor, *font, 0, 80);
}

TEST(FontDecompressorTest, MergedPastTheGlyphCapRebuildsForTheLatestText) {
  const auto font = makeFont(700, 8, 64);
  FontDecompressor decompressor;
  inflatesFor(decompressor, *font, text(0, 400), true);
  inflatesFor(decompressor, *font, text(400, 250), true);  // 650 glyphs would pass the cap
  expectResident(decompressor, *font, 400, 250);
  EXPECT_FALSE(isResident(decompressor, *font, 0));
}

TEST(FontDecompressorTest, MergedPastTheByteCapRebuildsForTheLatestText) {
  const auto font = makeFont(400, 32, 50);  // 256 bytes a glyph
  FontDecompressor decompressor;
  inflatesFor(decompressor, *font, text(0, 200), true);
  inflatesFor(decompressor, *font, text(200, 50), true);  // 64000 bytes: within the cap
  expectResident(decompressor, *font, 0, 250);
  inflatesFor(decompressor, *font, text(250, 50), true);  // 76800 bytes: past it
  expectResident(decompressor, *font, 250, 50);
  EXPECT_FALSE(isResident(decompressor, *font, 0));
}

TEST(FontDecompressorTest, AFullSlotTableEvictsTheLeastRecentlyUsedFont) {
  std::vector<std::unique_ptr<TestFont>> fonts;
  for (uint8_t i = 0; i <= FontDecompressor::MAX_PAGE_SLOTS; ++i) fonts.push_back(makeFont(16, 8, 16, i));
  FontDecompressor decompressor;
  const auto page = text(0, 10);
  for (uint8_t i = 0; i < FontDecompressor::MAX_PAGE_SLOTS; ++i) {
    EXPECT_EQ(1U, inflatesFor(decompressor, *fonts[i], page, true));
  }
  EXPECT_EQ(0U, inflatesFor(decompressor, *fonts[0], page, true));  // font 0 is now the most recent
  EXPECT_EQ(1U, inflatesFor(decompressor, *fonts.back(), page, true));
  EXPECT_EQ(0U, inflatesFor(decompressor, *fonts[0], page, true));
  EXPECT_EQ(1U, inflatesFor(decompressor, *fonts[1], page, true));  // evicted for the ninth font
  for (const auto& font : fonts) {
    if (font != fonts[2]) expectResident(decompressor, *font, 0, 10);  // font 2 made room for font 1
  }
}

TEST(FontDecompressorTest, EachFontKeepsItsOwnGlyphs) {
  // A font or size switch: same codepoints, other bitmaps.
  const auto small = makeFont(32, 8, 16, 0);
  const auto large = makeFont(32, 12, 16, 100);
  FontDecompressor decompressor;
  inflatesFor(decompressor, *small, text(0, 20), true);
  inflatesFor(decompressor, *large, text(0, 20), true);
  expectResident(decompressor, *small, 0, 20);
  expectResident(decompressor, *large, 0, 20);
}

TEST(FontDecompressorTest, ClearCacheDropsMergedGlyphs) {
  const auto font = makeFont(64, 8, 16);
  FontDecompressor decompressor;
  const auto page = text(0, 40);
  inflatesFor(decompressor, *font, page, true);
  decompressor.clearCache();
  EXPECT_FALSE(isResident(decompressor, *font, 0));
  EXPECT_EQ(3U, inflatesFor(decompressor, *font, page, true));
}

// Compact records decode into caller scratch, so getBitmap cannot recover the glyph
// index from the pointer. The index must come from the lookup that found the glyph,
// including when the glyph is served by a family's fallback font.
TEST(FontDecompressor, CompactCompressedGlyphsUseTheLookupIndex) {
  const auto compressed = rawDeflate(kAligned, sizeof(kAligned));
  const EpdBuiltinGlyph glyphs[] = {{5, 1, 80, 0, 1, 0}, {5, 1, 80, 0, 1, 2}, {5, 1, 80, 0, 1, 4}};
  const EpdUnicodeInterval intervals[] = {{'A', 'C', 0}};
  const EpdFontGroup groups[] = {{0, static_cast<uint32_t>(compressed.size()), sizeof(kAligned), 3, 0}};
  EpdFontData builtinData{};
  builtinData.bitmap = compressed.data();
  builtinData.builtinGlyphs = glyphs;
  builtinData.intervals = intervals;
  builtinData.intervalCount = 1;
  builtinData.is2Bit = true;
  builtinData.groups = groups;
  builtinData.groupCount = 1;
  const EpdFont builtinFont(&builtinData);
  const EpdFontFamily builtin(12, &builtinFont);

  // The primary face only covers 'A', so 'B' and 'C' come from the built-in fallback.
  const EpdGlyph customGlyphs[] = {{5, 1, 80, 0, 1, 2, 0}};
  const EpdUnicodeInterval customIntervals[] = {{'A', 'A', 0}};
  const uint8_t customBitmap[] = {0xFF, 0xC0};
  EpdFontData customData{};
  customData.bitmap = customBitmap;
  customData.glyph = customGlyphs;
  customData.intervals = customIntervals;
  customData.intervalCount = 1;
  customData.is2Bit = true;
  const EpdFont customFont(&customData);
  EpdFontFamily family(12, &customFont);
  family.setGlyphFallback(&builtin);

  FontDecompressor fd;
  ASSERT_TRUE(fd.init());
  const uint8_t expected[][2] = {{0x22, 0x80}, {0x33, 0xC0}};
  for (int pass = 0; pass < 2; pass++) {
    // Pass 0 decompresses through the hot group; pass 1 reads the page buffer.
    if (pass == 1) ASSERT_EQ(fd.prewarmCache(&builtinData, "BC"), 0);
    for (uint32_t i = 0; i < 2; i++) {
      EpdGlyph scratch;
      GlyphBitmapSource source;
      const EpdGlyph* glyph = family.getGlyph('B' + i, scratch, EpdFontFamily::REGULAR, &source);
      ASSERT_EQ(glyph, &scratch);
      ASSERT_EQ(source.font, &builtinData);
      EXPECT_EQ(source.index, i + 1);
      EXPECT_EQ(glyph->dataLength, 2);
      const uint8_t* bitmap = fd.getBitmap(source.font, glyph, source.index);
      ASSERT_NE(bitmap, nullptr);
      EXPECT_EQ(bitmap[0], expected[i][0]) << "pass " << pass << " glyph " << i;
      EXPECT_EQ(bitmap[1], expected[i][1]) << "pass " << pass << " glyph " << i;
    }
  }
}
