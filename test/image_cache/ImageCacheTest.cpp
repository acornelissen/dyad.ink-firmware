// dip-7cg.56: a cached cover BMP cut short by a reset mid-write (a zero-byte
// thumb_226.bmp on the card) was taken as generated, so it was never redrawn
// and every screen showed the placeholder.
#include <gtest/gtest.h>

#include <cstdint>
#include <string>

#include "HalStorage.h"
#include "ImageCache.h"

namespace {

// A BMP's 14-byte file header and 40-byte info header, then `pixels` bytes.
std::string bmp(const uint32_t pixels, const uint32_t declared = 0) {
  const uint32_t total = declared ? declared : 54 + pixels;
  std::string out = "BM";
  for (int i = 0; i < 4; ++i) out += static_cast<char>((total >> (8 * i)) & 0xFF);
  out.resize(54 + pixels, '\0');
  return out;
}

class ImageCache : public ::testing::Test {
 protected:
  void SetUp() override {
    card.files.clear();
    card.writeBudget = -1;
  }
};

TEST_F(ImageCache, AMissingFileIsNotReady) { EXPECT_FALSE(image_cache::bmpReady("/c/thumb_226.bmp")); }

TEST_F(ImageCache, AnEmptyFileIsNotReadyAndIsRemoved) {
  card.files["/c/thumb_226.bmp"] = "";
  EXPECT_FALSE(image_cache::bmpReady("/c/thumb_226.bmp"));
  EXPECT_EQ(card.files.count("/c/thumb_226.bmp"), 0u);
}

TEST_F(ImageCache, AFileShorterThanItsHeadersIsNotReady) {
  card.files["/c/thumb.bmp"] = bmp(0).substr(0, 20);
  EXPECT_FALSE(image_cache::bmpReady("/c/thumb.bmp"));
  EXPECT_EQ(card.files.count("/c/thumb.bmp"), 0u);
}

TEST_F(ImageCache, ABmpCutShortOfItsDeclaredSizeIsNotReady) {
  card.files["/c/thumb.bmp"] = bmp(100, 54 + 4000);
  EXPECT_FALSE(image_cache::bmpReady("/c/thumb.bmp"));
  EXPECT_EQ(card.files.count("/c/thumb.bmp"), 0u);
}

TEST_F(ImageCache, AFileThatIsNotABmpIsNotReady) {
  card.files["/c/thumb.bmp"] = std::string(200, 'x');
  EXPECT_FALSE(image_cache::bmpReady("/c/thumb.bmp"));
}

TEST_F(ImageCache, AWholeBmpIsReadyAndKept) {
  card.files["/c/thumb.bmp"] = bmp(4508);
  EXPECT_TRUE(image_cache::bmpReady("/c/thumb.bmp"));
  EXPECT_EQ(card.files.count("/c/thumb.bmp"), 1u);
}

TEST_F(ImageCache, AWriteLandsOnlyWhenCommitted) {
  const std::string path = "/c/cover.bmp";
  HalFile out;
  ASSERT_TRUE(Storage.openFileForWrite("T", image_cache::partPath(path), out));
  const std::string data = bmp(10);
  out.write(reinterpret_cast<const uint8_t*>(data.data()), data.size());
  out.close();
  EXPECT_FALSE(image_cache::bmpReady(path));  // a reset here leaves no cover
  ASSERT_TRUE(image_cache::commit(path));
  EXPECT_TRUE(image_cache::bmpReady(path));
  EXPECT_EQ(card.files.count(image_cache::partPath(path)), 0u);
}

TEST_F(ImageCache, ACommitReplacesAnOlderFile) {
  const std::string path = "/c/cover.bmp";
  card.files[path] = "old";
  card.files[image_cache::partPath(path)] = bmp(10);
  ASSERT_TRUE(image_cache::commit(path));
  EXPECT_EQ(card.files[path], bmp(10));
}

TEST_F(ImageCache, AnUnavailableCoverIsRememberedApartFromTheImage) {
  const std::string path = "/c/thumb_226.bmp";
  EXPECT_FALSE(image_cache::unavailable(path));
  image_cache::markUnavailable(path);
  EXPECT_TRUE(image_cache::unavailable(path));
  EXPECT_EQ(card.files.count(path), 0u);  // no empty BMP to mistake for a cut-short one
}

}  // namespace
