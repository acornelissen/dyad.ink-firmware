#pragma once
#include <optional>
#include <string>

// What Sync on sleep reads from the book: it loads, and has a title and an author.
class Epub {
 public:
  struct SyncMetadata {
    std::string isbn, asin, series;
    std::optional<float> seriesIndex;
  };
  Epub(const std::string&, const char*) {}
  void setupCacheDir() const {}
  bool load(bool, bool) { return true; }
  const std::string& getTitle() const { return title; }
  const std::string& getAuthor() const { return author; }
  bool loadSyncMetadata(SyncMetadata&) { return false; }

 private:
  std::string title = "Title";
  std::string author = "Author";
};
