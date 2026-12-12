#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>

// CrossPoint #4766 names a book's cache /.crosspoint/epub_<hash>_<size>_<mtime>
// (path, file size, modified time) where it was epub_<hash> (path alone). An
// update would leave every book's old cache behind, and with it the reading
// position and what dyad.ink kept there (cover art, and a colophon record not
// yet moved out of it). Once, at boot, each old cache is renamed to its book's
// new name instead, and the colophon moved out.
namespace cache_migration {

// The legacy name epub_<hash>: "epub_" and decimal digits only. The new name
// has two more "_" fields, and txt_ and xtc_ caches never changed.
inline bool isLegacyName(const char* name) {
  if (std::strncmp(name, "epub_", 5) != 0 || name[5] == '\0') return false;
  for (const char* c = name + 5; *c; ++c) {
    if (*c < '0' || *c > '9') return false;
  }
  return true;
}

// The legacy cache name for a book path, as Epub named it before #4766.
inline std::string legacyName(const std::string& bookPath) {
  return "epub_" + std::to_string(std::hash<std::string>{}(bookPath));
}

// Path of `name` inside directory `dir` ("/" is the card's root), as the file
// browser builds book paths.
inline std::string childPath(const std::string& dir, const char* name) {
  return (dir == "/" ? std::string("/") : dir + "/") + name;
}

#if FREEINK_DEVICE_DYADINK
// Renames every legacy epub_<hash> cache whose book is still on the card to the
// book's current cache name, and repoints the recent books' cover thumbs that
// lived in it; then leaves a marker so later boots skip the work. The open and
// recent books are matched first, then the card is walked for up to 8 s. After
// a crash (`afterPanic`) the walk waits for the next boot. Caches of books not
// found stay as they are; Clear Reading Cache removes them. Call after the
// settings, state and recent books load, before anything opens a book.
void run(bool afterPanic);
#else
inline void run(bool) {}
#endif

}  // namespace cache_migration
