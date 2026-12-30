// dip-12m: the highlight and the last line are written beside the file and
// renamed over it; a write that does not close whole must not be renamed in,
// where the next load reads it short and shows nothing.
#include <HalStorage.h>
#include <gtest/gtest.h>

#include "ReplaceFile.h"

namespace {
constexpr char PATH[] = "/.crosspoint/last_line.txt";
constexpr char PART[] = "/.crosspoint/last_line.txt.part";

class ReplaceFile : public ::testing::Test {
 protected:
  void SetUp() override { card = FakeCard{}; }
};
}  // namespace

TEST_F(ReplaceFile, AWholeWriteReplacesTheFile) {
  card.files[PATH] = "old";
  EXPECT_TRUE(replace_file::write("TEST", PATH, replace_file::OnFailure::DropOld, "new"));
  EXPECT_EQ(card.files[PATH], "new");
  EXPECT_EQ(card.files.count(PART), 0u);
}

// dip-7cg.26: the cover's logo is the first file written to a fresh card.
TEST_F(ReplaceFile, AFreshCardGetsItsFolder) {
  card.hasFolder = false;
  EXPECT_TRUE(replace_file::write("TEST", PATH, replace_file::OnFailure::KeepOld, "new"));
  EXPECT_EQ(card.files[PATH], "new");
}

TEST_F(ReplaceFile, AFailedCloseIsNotRenamedIn) {
  card.files[PATH] = "old";
  card.closeFails = true;
  EXPECT_FALSE(replace_file::write("TEST", PATH, replace_file::OnFailure::DropOld, "new"));
  EXPECT_EQ(card.files.count(PATH), 0u);  // none, not a file the load reads short
  EXPECT_EQ(card.files.count(PART), 0u);
}

TEST_F(ReplaceFile, AShortWriteIsNotRenamedIn) {
  card.files[PATH] = "old";
  card.writeBudget = 1;
  EXPECT_FALSE(replace_file::write("TEST", PATH, replace_file::OnFailure::DropOld, "new"));
  EXPECT_EQ(card.files.count(PATH), 0u);
  EXPECT_EQ(card.files.count(PART), 0u);
}

TEST_F(ReplaceFile, StoppingAfterARowKeepsThePriorFrame) {
  card.files[PATH] = "old";
  const auto cancel = [](HalFile& out) {
    const uint8_t row[] = {0x00, 0xff};
    EXPECT_EQ(out.write(row, sizeof(row)), sizeof(row));
    return false;
  };
  EXPECT_FALSE(replace_file::writeWith("TEST", PATH, replace_file::OnFailure::KeepOld, cancel,
                                       [](const char*) { ADD_FAILURE() << "Discarded the old bar"; }));
  EXPECT_EQ(card.files[PATH], "old");
  EXPECT_EQ(card.files.count(PART), 0u);
}

TEST_F(ReplaceFile, AFailedCloseKeepsThePriorFrameAndItsBar) {
  card.files[PATH] = "old";
  card.closeFails = true;
  EXPECT_FALSE(replace_file::writeWith(
      "TEST", PATH, replace_file::OnFailure::KeepOld, [](HalFile&) { return true; },
      [](const char*) { ADD_FAILURE() << "Discarded the old bar"; }));
  EXPECT_EQ(card.files[PATH], "old");
  EXPECT_EQ(card.files.count(PART), 0u);
}

TEST_F(ReplaceFile, ACompleteFrameDropsItsOldBarBeforeReplacement) {
  card.files[PATH] = "old";
  static int calls;
  calls = 0;
  const auto forgetBar = [](const char* path) {
    ++calls;
    EXPECT_EQ(card.files[path], "old");
    EXPECT_EQ(card.files[PART], "abc");
  };
  EXPECT_TRUE(replace_file::writeWith(
      "TEST", PATH, replace_file::OnFailure::KeepOld,
      [](HalFile& out) { return out.write(reinterpret_cast<const uint8_t*>("abc"), 3) == 3; }, forgetBar));
  EXPECT_EQ(calls, 1);
  EXPECT_EQ(card.files[PATH], "abc");
  EXPECT_EQ(card.files.count(PART), 0u);
}
