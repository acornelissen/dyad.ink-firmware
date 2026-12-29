// The firmware update paths (Wi-Fi and SD) install an image only when its
// board tag allows it. dyad.ink installs only dyad.ink builds.
#include <gtest/gtest.h>

#include <string>

#include "FirmwareBoardTag.h"

namespace {
board_tag::Scanner scan(const std::string& image, const size_t chunk = 4096) {
  board_tag::Scanner s;
  for (size_t at = 0; at < image.size(); at += chunk) {
    const size_t n = std::min(chunk, image.size() - at);
    s.feed(reinterpret_cast<const uint8_t*>(image.data() + at), n);
  }
  return s;
}

const std::string FILLER(3000, '\x5a');

#if FREEINK_DYADINK_REV_B
const std::string OWN = "dyadink-b", OTHER_REVISION = "dyadink";
#else
const std::string OWN = "dyadink", OTHER_REVISION = "dyadink-b";
#endif
std::string tagged(const std::string& board) { return FILLER + "CROSSPOINT-BOARD-V1:" + board + ";" + FILLER; }
}  // namespace

TEST(FirmwareBoardTag, ThisBuildIsDyadinkAndRequiresItsTag) {
  EXPECT_EQ(std::string(board_tag::boardName(), board_tag::boardNameLen()), OWN);
  EXPECT_TRUE(board_tag::REQUIRE_OWN_TAG);
}

TEST(FirmwareBoardTag, ThisRevisionsImageInstalls) {
  const auto s = scan(tagged(OWN));
  EXPECT_FALSE(s.mismatch());
  EXPECT_FALSE(s.rejected());
}

TEST(FirmwareBoardTag, TheOtherRevisionsImageIsRefused) {
  for (const size_t chunk : {1u, 7u, 4096u}) {
    const auto s = scan(tagged(OTHER_REVISION), chunk);
    EXPECT_TRUE(s.mismatch()) << chunk;
    EXPECT_TRUE(s.rejected()) << chunk;
    EXPECT_EQ(s.foundName(), OTHER_REVISION) << chunk;
  }
}

TEST(FirmwareBoardTag, AnotherBoardsImageIsRefused) {
  const auto s = scan(FILLER + "CROSSPOINT-BOARD-V1:x4pro;" + FILLER);
  EXPECT_TRUE(s.mismatch());
  EXPECT_TRUE(s.rejected());
  EXPECT_STREQ(s.foundName(), "x4pro");
}

TEST(FirmwareBoardTag, AnUntaggedImageIsRefused) {
  const auto s = scan(FILLER + FILLER);  // upstream CrossPoint, another fork
  EXPECT_FALSE(s.mismatch());
  EXPECT_TRUE(s.rejected());
}

TEST(FirmwareBoardTag, ATagSplitAcrossChunksStillCounts) {
  const std::string image = tagged(OWN);
  for (const size_t chunk : {1u, 7u, 3010u}) EXPECT_FALSE(scan(image, chunk).rejected()) << chunk;
}

TEST(FirmwareBoardTag, AnUnterminatedTagIsNotOneOfOurs) {
  const auto s = scan(FILLER + "CROSSPOINT-BOARD-V1:" + OWN + std::string(40, 'a'));
  EXPECT_TRUE(s.rejected());
}

TEST(FirmwareBoardTag, BoardsThatDoNotRequireATagStillTakeUntaggedImages) {
  board_tag::Scanner s(false);
  s.feed(reinterpret_cast<const uint8_t*>(FILLER.data()), FILLER.size());
  EXPECT_FALSE(s.rejected());
}
