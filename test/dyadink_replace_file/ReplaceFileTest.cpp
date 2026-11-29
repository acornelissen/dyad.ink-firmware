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
  EXPECT_TRUE(replace_file::write("TEST", PATH, "new"));
  EXPECT_EQ(card.files[PATH], "new");
  EXPECT_EQ(card.files.count(PART), 0u);
}

TEST_F(ReplaceFile, AFailedCloseIsNotRenamedIn) {
  card.files[PATH] = "old";
  card.closeFails = true;
  EXPECT_FALSE(replace_file::write("TEST", PATH, "new"));
  EXPECT_EQ(card.files.count(PATH), 0u);  // none, not a file the load reads short
  EXPECT_EQ(card.files.count(PART), 0u);
}

TEST_F(ReplaceFile, AShortWriteIsNotRenamedIn) {
  card.files[PATH] = "old";
  card.writeBudget = 1;
  EXPECT_FALSE(replace_file::write("TEST", PATH, "new"));
  EXPECT_EQ(card.files.count(PATH), 0u);
  EXPECT_EQ(card.files.count(PART), 0u);
}
