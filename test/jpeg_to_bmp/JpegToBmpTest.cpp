// JPEG covers and thumbnails as BMPs: JPEGDEC's reduced-size decode for an output much smaller than the
// picture gives the same picture as a full-size decode scaled down.
#include <BmpStreamWriter.h>
#include <HalDisplay.h>
#include <HalStorage.h>
#include <JPEGDEC.h>
#include <JpegToBmpConverter.h>
#include <Print.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace {

// cover420.jpg and cover420p.jpg: a 320x480 colour picture (scripted wash, rings and grey steps),
// `cjpeg -quality 75 -sample 2x2`, the second with `-progressive`.
std::string fixture(const char* name) { return std::string(JPEG_FIXTURES) + "/" + name; }

class Output final : public Print {
 public:
  std::vector<uint8_t> bytes;
  size_t write(uint8_t value) override { return write(&value, 1); }
  size_t write(const uint8_t* data, size_t count) override {
    bytes.insert(bytes.end(), data, data + count);
    return count;
  }
};

int32_t le32(const std::vector<uint8_t>& b, size_t at) {
  return static_cast<int32_t>(uint32_t{b[at]} | uint32_t{b[at + 1]} << 8 | uint32_t{b[at + 2]} << 16 |
                              uint32_t{b[at + 3]} << 24);
}

// A BMP the converter wrote, read back as grey levels.
struct Picture {
  int width = 0;
  int height = 0;
  std::vector<uint8_t> gray;
};

Picture readBmp(const std::vector<uint8_t>& b) {
  Picture p;
  p.width = le32(b, 18);
  p.height = -le32(b, 22);  // top-down
  const int bits = b[28];
  const int rowBytes = (p.width * bits + 31) / 32 * 4;
  const int offset = le32(b, 10);
  p.gray.resize(static_cast<size_t>(p.width) * p.height);
  for (int y = 0; y < p.height; y++) {
    for (int x = 0; x < p.width; x++) {
      const uint8_t byte = b[offset + y * rowBytes + x * bits / 8];
      const int shift = 8 - bits - (x * bits) % 8;
      const int level = (byte >> shift) & ((1 << bits) - 1);
      p.gray[y * p.width + x] = static_cast<uint8_t>(level * 255 / ((1 << bits) - 1));
    }
  }
  return p;
}

// The whole picture as 8-bit grey at full size.
struct Decoded {
  int width = 0;
  int height = 0;
  std::vector<uint8_t> gray;
};

int collectBlock(JPEGDRAW* draw) {
  auto* d = static_cast<Decoded*>(draw->pUser);
  const auto* pixels = reinterpret_cast<const uint8_t*>(draw->pPixels);
  for (int r = 0; r < draw->iHeight && draw->y + r < d->height; r++) {
    const int w = std::min(draw->iWidthUsed, d->width - draw->x);
    std::copy_n(pixels + r * draw->iWidth, w, d->gray.begin() + (draw->y + r) * d->width + draw->x);
  }
  return 1;
}

Decoded decodeFull(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  const auto jpeg = std::make_unique<JPEGDEC>();
  Decoded d;
  if (!jpeg->openRAM(bytes.data(), static_cast<int>(bytes.size()), collectBlock)) return d;
  d.width = jpeg->getWidth();
  d.height = jpeg->getHeight();
  d.gray.assign(static_cast<size_t>(d.width) * d.height, 0);
  jpeg->setPixelType(EIGHT_BIT_GRAYSCALE);
  jpeg->setUserPointer(&d);
  if (jpeg->decode(0, 0, 0) != 1) d.width = 0;
  jpeg->close();
  return d;
}

// What the converter wrote before it decoded at reduced size: the full-size picture box-filtered to the
// output size, then dithered.
std::vector<uint8_t> referenceBmp(const Decoded& d, const int width, const int height, const bool oneBit) {
  Output out;
  BmpStreamWriter writer;
  GrayRowScaler scaler;
  if (!writer.begin(out, width, height, oneBit) || !scaler.begin(d.width, d.height, writer)) return {};
  for (int y = 0; y < d.height; y++) {
    if (!scaler.writeRow(d.gray.data() + static_cast<size_t>(y) * d.width, y)) return {};
  }
  return out.bytes;
}

// Dithering moves single dots, so two pictures are compared by the mean grey of blocks of `size` dots.
struct BlockDifference {
  double mean = 0;
  int max = 0;
};

BlockDifference compareBlocks(const Picture& a, const Picture& b, const int size) {
  BlockDifference diff;
  int blocks = 0;
  for (int by = 0; by + size <= a.height; by += size) {
    for (int bx = 0; bx + size <= a.width; bx += size) {
      int sumA = 0;
      int sumB = 0;
      for (int y = by; y < by + size; y++) {
        for (int x = bx; x < bx + size; x++) {
          sumA += a.gray[y * a.width + x];
          sumB += b.gray[y * b.width + x];
        }
      }
      const int d = std::abs(sumA - sumB) / (size * size);
      diff.mean += d;
      diff.max = std::max(diff.max, d);
      blocks++;
    }
  }
  if (blocks > 0) diff.mean /= blocks;
  return diff;
}

enum class Kind { Cover, Thumb };

struct Case {
  const char* name;
  std::string path;
  Kind kind;
  int width;  // the panel's size for a cover, the thumbnail's target size for a thumb
  int height;
  int expectWidth;  // the BMP's size, as before reduced-size decoding
  int expectHeight;
};

std::vector<uint8_t> convert(const Case& c) {
  HalFile file;
  if (!file.open(c.path.c_str(), "rb")) return {};
  Output out;
  bool ok;
  if (c.kind == Kind::Cover) {
    display.width = c.width;
    display.height = c.height;
    ok = JpegToBmpConverter::jpegFileToBmpStream(file, out, false);
  } else {
    ok = JpegToBmpConverter::jpegFileTo1BitBmpStreamWithSize(file, out, c.width, c.height);
  }
  return ok ? out.bytes : std::vector<uint8_t>{};
}

// The bounds are grey levels out of 255 (one 2-bit step is 85): on these pictures the reduced decodes
// differ from the full one by 3 at most on average, and by 27 in the worst block.
void expectLikeFullDecode(const Case& c, const double maxMean, const int maxBlock) {
  SCOPED_TRACE(c.name);
  const std::vector<uint8_t> bmp = convert(c);
  ASSERT_FALSE(bmp.empty());
  const Picture got = readBmp(bmp);
  EXPECT_EQ(got.width, c.expectWidth);
  EXPECT_EQ(got.height, c.expectHeight);

  const Decoded full = decodeFull(c.path);
  ASSERT_GT(full.width, 0);
  const std::vector<uint8_t> ref = referenceBmp(full, got.width, got.height, c.kind == Kind::Thumb);
  ASSERT_EQ(ref.size(), bmp.size());
  const Picture want = readBmp(ref);
  // 8x8 blocks for 2-bit grey, 16x16 for 1-bit black and white, where one dot moves the mean more.
  const BlockDifference diff = compareBlocks(got, want, c.kind == Kind::Thumb ? 16 : 8);
  EXPECT_LE(diff.mean, maxMean);
  EXPECT_LE(diff.max, maxBlock);
}

// A caller's stop check: counts the times it is asked, and says stop from question `stopFrom` on (0: never).
int stopAsked = 0;
int stopFrom = 0;
bool stopCheck() {
  stopAsked++;
  return stopFrom > 0 && stopAsked >= stopFrom;
}

struct Stopped {
  bool ok = false;
  std::vector<uint8_t> bytes;
};

Stopped convertWithStop(const Case& c, const int from) {
  stopAsked = 0;
  stopFrom = from;
  Stopped result;
  HalFile file;
  if (!file.open(c.path.c_str(), "rb")) return result;
  Output out;
  if (c.kind == Kind::Cover) {
    display.width = c.width;
    display.height = c.height;
    result.ok = JpegToBmpConverter::jpegFileToBmpStream(file, out, false, false, stopCheck);
  } else {
    result.ok = JpegToBmpConverter::jpegFileTo1BitBmpStreamWithSize(file, out, c.width, c.height, stopCheck);
  }
  result.bytes = std::move(out.bytes);
  return result;
}

// cover420.jpg as a cover at half size and as a thumbnail at a quarter: 30 rows of 16-row MCUs.
const Case STOP_CASES[] = {{"cover", fixture("cover420.jpg"), Kind::Cover, 240, 150, 150, 225},
                           {"thumb", fixture("cover420.jpg"), Kind::Thumb, 80, 120, 80, 120}};
constexpr int MCU_ROWS = 480 / 16;

}  // namespace

TEST(JpegToBmp, AStopCheckThatNeverSaysStopChangesNothing) {
  for (const Case& c : STOP_CASES) {
    SCOPED_TRACE(c.name);
    const std::vector<uint8_t> plain = convert(c);
    ASSERT_FALSE(plain.empty());
    const Stopped checked = convertWithStop(c, 0);
    EXPECT_TRUE(checked.ok);
    EXPECT_EQ(checked.bytes, plain);
    // Asked at least once a row of MCUs, so a stop waits for one row at most.
    EXPECT_GE(stopAsked, MCU_ROWS);
  }
}

TEST(JpegToBmp, AStopCheckThatSaysStopFailsTheConversionAtOnce) {
  for (const Case& c : STOP_CASES) {
    SCOPED_TRACE(c.name);
    const size_t whole = convert(c).size();
    const Stopped stopped = convertWithStop(c, 1);
    EXPECT_FALSE(stopped.ok);
    EXPECT_EQ(stopAsked, 1);  // not asked again once it said stop
    EXPECT_LT(stopped.bytes.size(), whole);
  }
}

TEST(JpegToBmp, AStopPartWayEndsTheConversionAtTheNextBlock) {
  for (const Case& c : STOP_CASES) {
    SCOPED_TRACE(c.name);
    const size_t whole = convert(c).size();
    const Stopped stopped = convertWithStop(c, MCU_ROWS / 2);
    EXPECT_FALSE(stopped.ok);
    EXPECT_EQ(stopAsked, MCU_ROWS / 2);
    EXPECT_LT(stopped.bytes.size(), whole);
  }
}

TEST(JpegToBmp, DecodeScaleIsTheLargestThatStillCoversTheOutput) {
  // A 1200x1800 cover: fitted to a 480x800 panel (480x720) at 1/2, a 400 px thumb (266x400) at 1/4,
  // a 200 px thumb (133x200) at 1/8.
  EXPECT_EQ(JpegToBmpConverter::decodeScale(1200, 1800, 480, 720, false), 2);
  EXPECT_EQ(JpegToBmpConverter::decodeScale(1200, 1800, 266, 400, false), 4);
  EXPECT_EQ(JpegToBmpConverter::decodeScale(1200, 1800, 133, 200, false), 8);
  // Exactly half, and one dot more than half.
  EXPECT_EQ(JpegToBmpConverter::decodeScale(1200, 1800, 600, 900, false), 2);
  EXPECT_EQ(JpegToBmpConverter::decodeScale(1200, 1800, 601, 900, false), 1);
  // Both sides must allow it: a wide output of a tall picture.
  EXPECT_EQ(JpegToBmpConverter::decodeScale(1200, 1800, 300, 1000, false), 1);
  // Native size, and an upscale.
  EXPECT_EQ(JpegToBmpConverter::decodeScale(600, 900, 600, 900, false), 1);
  EXPECT_EQ(JpegToBmpConverter::decodeScale(300, 450, 480, 720, false), 1);
  // Progressive: always 1/8, even for an output larger than that.
  EXPECT_EQ(JpegToBmpConverter::decodeScale(1200, 1800, 480, 720, true), 8);
}

TEST(JpegToBmp, CoverAtHalfSizeLooksLikeFullDecode) {
  // An 800x480 panel: a 480x800 portrait target, 1200x1500 fits to 480x600, decoded at 600x750.
  expectLikeFullDecode({"half", JPEG_COVER, Kind::Cover, 800, 480, 480, 600}, 4.0, 40);
}

TEST(JpegToBmp, SmallCoverAtEighthSizeLooksLikeFullDecode) {
  // 1200x1500 into 150x240 fits to 150x187, decoded at 150x188.
  expectLikeFullDecode({"eighth", JPEG_COVER, Kind::Cover, 240, 150, 150, 187}, 4.0, 40);
}

TEST(JpegToBmp, ThumbnailsAtReducedSizeLookLikeFullDecode) {
  // Thumbnails fill their box: 240x400 takes 320x400 (half), 120x200 takes 160x200 (quarter).
  expectLikeFullDecode({"thumb_half", JPEG_COVER, Kind::Thumb, 240, 400, 320, 400}, 3.0, 24);
  expectLikeFullDecode({"thumb_quarter", JPEG_COVER, Kind::Thumb, 120, 200, 160, 200}, 3.0, 24);
}

TEST(JpegToBmp, ColourCoverWithSixteenRowMcusLooksLikeFullDecode) {
  const std::string colour = fixture("cover420.jpg");
  // 320x480 into 150x240 fits to 150x225 (half); thumbnails at 1/4 and 1/8 exactly.
  expectLikeFullDecode({"colour_half", colour, Kind::Cover, 240, 150, 150, 225}, 4.0, 40);
  expectLikeFullDecode({"colour_quarter", colour, Kind::Thumb, 80, 120, 80, 120}, 3.0, 24);
  expectLikeFullDecode({"colour_eighth", colour, Kind::Thumb, 40, 60, 40, 60}, 3.0, 24);
}

TEST(JpegToBmp, OutputUnderTwiceTheSizeIsTheFullDecode) {
  // 320x480 into 213x319: more than half the picture's size, so decoded in full, as before.
  const Case c{"full", fixture("cover420.jpg"), Kind::Cover, 320, 213, 213, 319};
  const std::vector<uint8_t> bmp = convert(c);
  ASSERT_FALSE(bmp.empty());
  const Decoded full = decodeFull(c.path);
  const Picture got = readBmp(bmp);
  EXPECT_EQ(got.width, c.expectWidth);
  EXPECT_EQ(got.height, c.expectHeight);
  EXPECT_EQ(bmp, referenceBmp(full, got.width, got.height, false));
}

TEST(JpegToBmp, ProgressiveCoverKeepsItsSize) {
  // JPEGDEC decodes a progressive JPEG at 1/8 whatever is asked; the output size is the same.
  for (const Case& c : {Case{"progressive", fixture("cover420p.jpg"), Kind::Cover, 240, 150, 150, 225},
                        Case{"progressive_thumb", fixture("cover420p.jpg"), Kind::Thumb, 40, 60, 40, 60}}) {
    SCOPED_TRACE(c.name);
    const std::vector<uint8_t> bmp = convert(c);
    ASSERT_FALSE(bmp.empty());
    const Picture got = readBmp(bmp);
    EXPECT_EQ(got.width, c.expectWidth);
    EXPECT_EQ(got.height, c.expectHeight);
  }
}
