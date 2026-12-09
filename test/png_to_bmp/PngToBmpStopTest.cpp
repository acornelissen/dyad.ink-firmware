// PNG covers and thumbnails as BMPs: a caller's stop check ends a conversion part way.
#include <HalDisplay.h>
#include <HalStorage.h>
#include <PngToBmpConverter.h>
#include <Print.h>
#include <gtest/gtest.h>

#include <vector>

namespace {

constexpr int PICTURE_ROWS = 500;  // gradient_test.png: 400x500, 8-bit grey

class Output final : public Print {
 public:
  std::vector<uint8_t> bytes;
  size_t write(uint8_t value) override { return write(&value, 1); }
  size_t write(const uint8_t* data, size_t count) override {
    bytes.insert(bytes.end(), data, data + count);
    return count;
  }
};

enum class Kind { Cover, Thumb };

// A caller's stop check: counts the times it is asked, and says stop from question `stopFrom` on (0: never).
int stopAsked = 0;
int stopFrom = 0;
bool stopCheck() {
  stopAsked++;
  return stopFrom > 0 && stopAsked >= stopFrom;
}

struct Converted {
  bool ok = false;
  std::vector<uint8_t> bytes;
};

// A cover for a 240x150 panel, or a 1-bit 80x120 thumbnail; with the stop check unless `from` < 0.
Converted convert(const Kind kind, const int from) {
  stopAsked = 0;
  stopFrom = from;
  bool (*check)() = from < 0 ? nullptr : stopCheck;
  Converted result;
  HalFile file;
  if (!file.open(PNG_PICTURE, "rb")) return result;
  Output out;
  if (kind == Kind::Cover) {
    display.width = 240;
    display.height = 150;
    result.ok = PngToBmpConverter::pngFileToBmpStream(file, out, false, false, check);
  } else {
    result.ok = PngToBmpConverter::pngFileTo1BitBmpStreamWithSize(file, out, 80, 120, check);
  }
  result.bytes = std::move(out.bytes);
  return result;
}

const char* name(const Kind kind) { return kind == Kind::Cover ? "cover" : "thumb"; }

}  // namespace

TEST(PngToBmp, AStopCheckThatNeverSaysStopChangesNothing) {
  for (const Kind kind : {Kind::Cover, Kind::Thumb}) {
    SCOPED_TRACE(name(kind));
    const Converted plain = convert(kind, -1);
    ASSERT_TRUE(plain.ok);
    const Converted checked = convert(kind, 0);
    EXPECT_TRUE(checked.ok);
    EXPECT_EQ(checked.bytes, plain.bytes);
    // Asked before every row, so a stop waits for one row at most.
    EXPECT_EQ(stopAsked, PICTURE_ROWS);
  }
}

TEST(PngToBmp, AStopCheckThatSaysStopFailsTheConversionAtOnce) {
  for (const Kind kind : {Kind::Cover, Kind::Thumb}) {
    SCOPED_TRACE(name(kind));
    const size_t whole = convert(kind, -1).bytes.size();
    const Converted stopped = convert(kind, 1);
    EXPECT_FALSE(stopped.ok);
    EXPECT_EQ(stopAsked, 1);  // not asked again once it said stop
    EXPECT_LT(stopped.bytes.size(), whole);
  }
}

TEST(PngToBmp, AStopPartWayEndsTheConversionAtTheNextRow) {
  for (const Kind kind : {Kind::Cover, Kind::Thumb}) {
    SCOPED_TRACE(name(kind));
    const size_t whole = convert(kind, -1).bytes.size();
    const Converted stopped = convert(kind, PICTURE_ROWS / 2);
    EXPECT_FALSE(stopped.ok);
    EXPECT_EQ(stopAsked, PICTURE_ROWS / 2);
    EXPECT_LT(stopped.bytes.size(), whole);
  }
}
