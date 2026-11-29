// Absent codepoints: a face's bounded memory of the codepoints it lacks.
#include <gtest/gtest.h>

#include "lib/EpdFont/AbsentCodepoints.h"

TEST(AbsentCodepoints, RemembersWhatWasAdded) {
  AbsentCodepoints<4> absent;
  EXPECT_FALSE(absent.contains(0x201C));
  absent.add(0x201C);
  absent.add(0x201D);
  EXPECT_TRUE(absent.contains(0x201C));
  EXPECT_TRUE(absent.contains(0x201D));
  EXPECT_FALSE(absent.contains(0x2019));
}

TEST(AbsentCodepoints, CodepointZeroIsNotAbsentUntilAdded) {
  // Empty slots hold zero; only entries in use count.
  AbsentCodepoints<4> absent;
  EXPECT_FALSE(absent.contains(0));
  absent.add(0x2026);
  EXPECT_FALSE(absent.contains(0));
}

TEST(AbsentCodepoints, FullItForgetsTheOldest) {
  AbsentCodepoints<3> absent;
  absent.add(1);
  absent.add(2);
  absent.add(3);
  absent.add(4);  // replaces 1
  EXPECT_FALSE(absent.contains(1));
  EXPECT_TRUE(absent.contains(2));
  EXPECT_TRUE(absent.contains(3));
  EXPECT_TRUE(absent.contains(4));
  absent.add(5);  // replaces 2
  EXPECT_FALSE(absent.contains(2));
  EXPECT_TRUE(absent.contains(5));
}

TEST(AbsentCodepoints, ClearForgetsEverything) {
  AbsentCodepoints<3> absent;
  absent.add(7);
  absent.add(8);
  absent.clear();
  EXPECT_FALSE(absent.contains(7));
  EXPECT_FALSE(absent.contains(8));
  absent.add(9);
  EXPECT_TRUE(absent.contains(9));
}
