#pragma once

#include <cstddef>
#include <string>
#include <vector>

// Removes a folder and everything in it, without recursion: a pre-scan refuses
// the whole tree before anything is deleted if an item in it is protected.
//
// Fs provides:
//   bool forEachChild(const std::string& dir, F onChild); false if unreadable.
//     onChild(const char* name, bool isDir) returns false to stop.
//   bool isProtected(const std::string& path, const char* name) const;
//   bool removeFile(const std::string& path);
//   bool removeDir(const std::string& path);
//   void tick();  called after each file, for long deletes to feed a watchdog
namespace removetree {

// Each folder costs one path on the heap for the length of the delete, so the
// list is bounded: 256 paths is well under 64 KB even at FAT's longest names.
constexpr size_t MAX_DIRS = 256;

enum class Result { Removed, Protected, TooManyFolders, Failed };

inline std::string childPath(const std::string& dir, const char* name) {
  std::string path = dir;
  if (path.empty() || path.back() != '/') path += '/';
  path += name;
  return path;
}

template <typename Fs>
Result removeTree(Fs& fs, const std::string& root) {
  // Parents before children, so the reverse walk below empties a folder first.
  std::vector<std::string> dirs;
  dirs.push_back(root);
  for (size_t i = 0; i < dirs.size(); i++) {
    const std::string dir = dirs[i];  // a copy: push_back may reallocate the list
    Result refused = Result::Removed;
    const bool read = fs.forEachChild(dir, [&](const char* name, const bool isDir) {
      std::string child = childPath(dir, name);
      if (fs.isProtected(child, name)) {
        refused = Result::Protected;
        return false;
      }
      if (isDir) {
        if (dirs.size() >= MAX_DIRS) {
          refused = Result::TooManyFolders;
          return false;
        }
        dirs.push_back(std::move(child));
      }
      return true;
    });
    if (refused != Result::Removed) return refused;
    if (!read) return Result::Failed;
  }

  for (auto dir = dirs.rbegin(); dir != dirs.rend(); ++dir) {
    bool failed = false;
    const bool read = fs.forEachChild(*dir, [&](const char* name, const bool isDir) {
      if (isDir) return true;
      if (!fs.removeFile(childPath(*dir, name))) {
        failed = true;
        return false;
      }
      fs.tick();
      return true;
    });
    if (!read || failed || !fs.removeDir(*dir)) return Result::Failed;
  }
  return Result::Removed;
}

}  // namespace removetree
