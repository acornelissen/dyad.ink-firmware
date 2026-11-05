#pragma once

#include <string>

#include "CrossPointSettings.h"

// dip-7cg.55.4: where the last book was left, for Dyadell's Open book home:
// its chapter, page in the chapter, minutes left in it, and the last sentence
// before the place. One record, the last book closed, saved as the reader
// closes in /.crosspoint/home_place.txt.
namespace home_place {

struct Place {
  std::string path;
  std::string chapter;
  int page = 0;          // 1-based, in the chapter
  int pages = 0;         // in the chapter, estimated while it is still laid out
  int minutesLeft = -1;  // in the chapter; -1 unknown
  std::string line;      // the last sentence before the place
};

void save(const Place& place);
// The record for `path`, or false when the last book closed was another.
bool load(const std::string& path, Place& out);

// The Open book home shows today's reading, so the log is kept for it too.
inline bool readingLogKept() { return SETTINGS.coverShowGoal || SETTINGS.uiTheme == CrossPointSettings::DYADELL; }

}  // namespace home_place
