// Panel B's book card reads a book's progress once a screen visit.
#include <gtest/gtest.h>

#include <map>
#include <string>

#include "dyadink/ProgressCache.h"

namespace {

using progress_cache::Cache;
using progress_cache::SIZE;

struct Loader {
  std::map<std::string, int> saved;
  int loads = 0;
  int operator()(const std::string& path) {
    ++loads;
    const auto found = saved.find(path);
    return found == saved.end() ? -1 : found->second;
  }
};

TEST(ProgressCache, ABookIsReadOnceAVisit) {
  Cache cache;
  Loader loader{{{"/a.epub", 40}}};
  cache.startVisit(1);
  bool hit = true;
  EXPECT_EQ(cache.get("/a.epub", loader, &hit), 40);
  EXPECT_FALSE(hit);
  EXPECT_EQ(cache.get("/a.epub", loader, &hit), 40);
  EXPECT_TRUE(hit);
  EXPECT_EQ(loader.loads, 1);
}

TEST(ProgressCache, ABookWithNoProgressIsKeptToo) {
  Cache cache;
  Loader loader;
  cache.startVisit(1);
  EXPECT_EQ(cache.get("/new.epub", loader), -1);
  EXPECT_EQ(cache.get("/new.epub", loader), -1);
  EXPECT_EQ(loader.loads, 1);
}

TEST(ProgressCache, MovingBackAndForthReadsEachBookOnce) {
  Cache cache;
  Loader loader{{{"/a.epub", 10}, {"/b.epub", 20}, {"/c.epub", 30}}};
  cache.startVisit(1);
  for (int pass = 0; pass < 3; ++pass) {
    EXPECT_EQ(cache.get("/a.epub", loader), 10);
    EXPECT_EQ(cache.get("/b.epub", loader), 20);
    EXPECT_EQ(cache.get("/c.epub", loader), 30);
    EXPECT_EQ(cache.get("/b.epub", loader), 20);
  }
  EXPECT_EQ(loader.loads, 3);
}

TEST(ProgressCache, ANewVisitReadsAgain) {
  Cache cache;
  Loader loader{{{"/a.epub", 40}}};
  cache.startVisit(1);
  cache.get("/a.epub", loader);
  cache.startVisit(1);  // another render of the same screen
  EXPECT_EQ(cache.get("/a.epub", loader), 40);
  EXPECT_EQ(loader.loads, 1);

  loader.saved["/a.epub"] = 55;  // read further in the book, then back
  cache.startVisit(2);
  EXPECT_EQ(cache.get("/a.epub", loader), 55);
  EXPECT_EQ(loader.loads, 2);
}

TEST(ProgressCache, HoldsOnlyTheLastFewBooks) {
  Cache cache;
  Loader loader;
  cache.startVisit(1);
  for (size_t i = 0; i <= SIZE; ++i) cache.get("/" + std::to_string(i), loader);
  EXPECT_EQ(loader.loads, static_cast<int>(SIZE + 1));
  bool hit = false;
  cache.get("/" + std::to_string(SIZE), loader, &hit);  // the newest is kept
  EXPECT_TRUE(hit);
  cache.get("/1", loader, &hit);
  EXPECT_TRUE(hit);
  cache.get("/0", loader, &hit);  // the oldest made room
  EXPECT_FALSE(hit);
}

}  // namespace
