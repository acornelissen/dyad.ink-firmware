#include <gtest/gtest.h>

#include <map>
#include <set>
#include <string>
#include <vector>

#include "util/RemoveTree.h"

namespace {

using removetree::Result;

// A card: each folder and the names in it, a trailing '/' marking a subfolder.
struct FakeFs {
  std::map<std::string, std::set<std::string>> dirs;
  std::set<std::string> protectedPaths;
  std::set<std::string> failRemove;
  std::set<std::string> failList;
  std::vector<std::string> removedFiles;
  std::vector<std::string> removedDirs;
  int ticks = 0;

  template <typename F>
  bool forEachChild(const std::string& dir, F onChild) {
    if (failList.count(dir)) return false;
    // A snapshot: removing a file while the real directory is being read is allowed.
    const std::set<std::string> names = dirs[dir];
    for (std::string name : names) {
      const bool isDir = name.back() == '/';
      if (isDir) name.pop_back();
      if (!onChild(name.c_str(), isDir)) return true;
    }
    return true;
  }
  bool isProtected(const std::string& path, const char*) const { return protectedPaths.count(path) != 0; }
  bool removeFile(const std::string& path) {
    if (failRemove.count(path)) return false;
    removedFiles.push_back(path);
    const auto slash = path.rfind('/');
    dirs[path.substr(0, slash)].erase(path.substr(slash + 1));
    return true;
  }
  bool removeDir(const std::string& path) {
    if (failRemove.count(path)) return false;
    removedDirs.push_back(path);
    return true;
  }
  void tick() { ticks++; }
};

FakeFs library() {
  FakeFs fs;
  fs.dirs["/Books"] = {"a.epub", ".hidden", "SF/"};
  fs.dirs["/Books/SF"] = {"b.epub", "Old/"};
  fs.dirs["/Books/SF/Old"] = {"c.epub"};
  return fs;
}

TEST(RemoveTree, RemovesEveryFileAndFolderChildrenFirst) {
  FakeFs fs = library();
  EXPECT_EQ(removetree::removeTree(fs, "/Books"), Result::Removed);
  EXPECT_EQ(fs.removedFiles.size(), 4u);
  const std::vector<std::string> expected = {"/Books/SF/Old", "/Books/SF", "/Books"};
  EXPECT_EQ(fs.removedDirs, expected);
  EXPECT_EQ(fs.ticks, 4);
}

TEST(RemoveTree, AnEmptyFolderIsJustRemoved) {
  FakeFs fs;
  fs.dirs["/Empty"] = {};
  EXPECT_EQ(removetree::removeTree(fs, "/Empty"), Result::Removed);
  EXPECT_EQ(fs.removedDirs, std::vector<std::string>{"/Empty"});
}

TEST(RemoveTree, AProtectedItemAnywhereLeavesTheWholeTreeAlone) {
  FakeFs fs = library();
  fs.protectedPaths.insert("/Books/SF/Old/c.epub");
  EXPECT_EQ(removetree::removeTree(fs, "/Books"), Result::Protected);
  EXPECT_TRUE(fs.removedFiles.empty());
  EXPECT_TRUE(fs.removedDirs.empty());
}

TEST(RemoveTree, TooManyFoldersLeavesTheWholeTreeAlone) {
  FakeFs fs;
  for (size_t i = 0; i < removetree::MAX_DIRS; i++) {
    fs.dirs["/Big"].insert("d" + std::to_string(i) + "/");
  }
  EXPECT_EQ(removetree::removeTree(fs, "/Big"), Result::TooManyFolders);
  EXPECT_TRUE(fs.removedDirs.empty());
}

TEST(RemoveTree, AFolderThatCannotBeReadLeavesTheWholeTreeAlone) {
  FakeFs fs = library();
  fs.failList.insert("/Books/SF/Old");
  EXPECT_EQ(removetree::removeTree(fs, "/Books"), Result::Failed);
  EXPECT_TRUE(fs.removedFiles.empty());
}

TEST(RemoveTree, AFileThatWillNotDeleteKeepsItsParents) {
  FakeFs fs = library();
  fs.failRemove.insert("/Books/SF/b.epub");
  EXPECT_EQ(removetree::removeTree(fs, "/Books"), Result::Failed);
  EXPECT_EQ(fs.removedDirs, std::vector<std::string>{"/Books/SF/Old"});
}

}  // namespace
