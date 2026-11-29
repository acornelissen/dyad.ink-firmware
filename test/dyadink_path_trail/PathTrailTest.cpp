#include <gtest/gtest.h>

#include "dyadink/PathTrail.h"

TEST(PathTrail, TopLevelIsTheCardAlone) { EXPECT_EQ(path_trail::make("Card", "/"), "Card"); }

TEST(PathTrail, FoldersFollowTheCardWithSlashes) {
  EXPECT_EQ(path_trail::make("Card", "/books"), "Card / books");
  EXPECT_EQ(path_trail::make("Card", "/books/Connolly"), "Card / books / Connolly");
}

TEST(PathTrail, EmptyAndRepeatedSlashesAddNoBlankFolders) {
  EXPECT_EQ(path_trail::make("Card", ""), "Card");
  EXPECT_EQ(path_trail::make("Card", "//books//Connolly/"), "Card / books / Connolly");
}

TEST(PathTrail, FolderNamesKeepTheirSpacesAndDots) {
  EXPECT_EQ(path_trail::make("Card", "/My Books/v1.2"), "Card / My Books / v1.2");
}
