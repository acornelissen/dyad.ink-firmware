#pragma once

#include <string>

// dip-7cg.57: the stores write a temp file (path.tmp or path.part) in full,
// remove `path`, then rename the temp over it. A reset between the remove and
// the rename leaves only the complete temp, which read as "no file": settings
// back to defaults, a book back at its start. This finishes that rename.
namespace safe_write {

// When `path` is missing and its .tmp or .part is there, moves it into place.
// True when a file was recovered. Call only where nothing is writing `path`
// at the time (at boot, or in the store's own single writer), since a temp
// being written for the first time has no `path` either.
bool recoverInterrupted(const std::string& path);

}  // namespace safe_write
