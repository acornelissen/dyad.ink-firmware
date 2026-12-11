#include <CacheMigration.h>
#include <gtest/gtest.h>

#include <functional>
#include <string>

using cache_migration::childPath;
using cache_migration::isLegacyName;
using cache_migration::legacyName;

TEST(CacheMigration, OnlyTheOldEpubNameIsLegacy) {
  EXPECT_TRUE(isLegacyName("epub_1234567890"));
  EXPECT_TRUE(isLegacyName("epub_0"));
  // The new name: path hash, size and modified time.
  EXPECT_FALSE(isLegacyName("epub_1234567890_2048_1700000000"));
  // Other caches kept their names.
  EXPECT_FALSE(isLegacyName("txt_1234"));
  EXPECT_FALSE(isLegacyName("xtc_1234"));
  EXPECT_FALSE(isLegacyName("epub_"));
  EXPECT_FALSE(isLegacyName("epub_12a"));
  EXPECT_FALSE(isLegacyName("settings.json"));
}

TEST(CacheMigration, LegacyNameIsThePathHashEpubUsedBefore) {
  const std::string path = "/Books/Moby Dick.epub";
  EXPECT_EQ(legacyName(path), "epub_" + std::to_string(std::hash<std::string>{}(path)));
  EXPECT_TRUE(isLegacyName(legacyName(path).c_str()));
  EXPECT_NE(legacyName(path), legacyName("/Books/Moby Dick 2.epub"));
}

TEST(CacheMigration, ChildPathsMatchTheFileBrowsers) {
  EXPECT_EQ(childPath("/", "book.epub"), "/book.epub");
  EXPECT_EQ(childPath("/Books", "book.epub"), "/Books/book.epub");
  EXPECT_EQ(childPath("/Books/Sea", "book.epub"), "/Books/Sea/book.epub");
}
