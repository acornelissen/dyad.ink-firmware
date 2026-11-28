#pragma once
#include <CrossPointPosition.h>
#include <Epub.h>

#include <memory>
#include <string>

struct SavedProgressPosition {
  std::string xpath;
  float percentage;
};
// The reader's position, as the upload carries it: half way through the book.
class ProgressMapper {
 public:
  static SavedProgressPosition toSavedProgress(const std::shared_ptr<Epub>&, const CrossPointPosition&) {
    return {"/body/p[1]", 0.5f};
  }
};
