#include "CacheMigration.h"

#if FREEINK_DEVICE_DYADINK

#include <Arduino.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <vector>

#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "PaceStore.h"
#include "RecentBooksStore.h"
#include "util/TaskWatchdog.h"

namespace cache_migration {
namespace {

constexpr char CACHE_DIR[] = "/.crosspoint";
constexpr char MARKER[] = "/.crosspoint/cache_names_v2";
// Books sit a few folders deep at most; a deeper tree is not walked.
constexpr int MAX_DEPTH = 8;
// The card walk holds up the first boot with nothing on screen: past this it
// stops, and books it did not reach start their caches afresh.
constexpr unsigned long WALK_BUDGET_MS = 8000;
// As FileBrowserActivity reads names: a long name in UTF-8 can pass 255 bytes.
// One buffer for the whole walk; each name is copied into a path at once, so
// recursion holds no buffer of its own.
char nameBuf[500];

struct Walk {
  std::vector<std::string> pending;  // legacy cache names not yet matched to a book
  unsigned long deadline = 0;
  bool showHidden = false;
  bool outOfTime = false;
};

std::vector<std::string> legacyCaches() {
  std::vector<std::string> names;
  auto dir = Storage.open(CACHE_DIR);
  if (!dir || !dir.isDirectory()) return names;
  for (auto entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
    nameBuf[0] = '\0';
    entry.getName(nameBuf, sizeof(nameBuf));
    const bool isDir = entry.isDirectory();
    entry.close();
    if (isDir && isLegacyName(nameBuf)) names.emplace_back(nameBuf);
  }
  return names;
}

// Renames `bookPath`'s legacy cache, if one is pending, and repoints the
// recent-books entry whose cover thumb lives in it.
void adopt(const std::string& bookPath, Walk& walk) {
  const auto it = std::find(walk.pending.begin(), walk.pending.end(), legacyName(bookPath));
  if (it == walk.pending.end()) return;
  const std::string from = std::string(CACHE_DIR) + "/" + *it;
  walk.pending.erase(it);
  if (!Storage.exists(bookPath.c_str())) return;
  const std::string to = Epub::makeCachePath(bookPath, CACHE_DIR, bookPath);
  // A cache already made under the new name is the newer one: keep it.
  if (Storage.exists(to.c_str())) {
    LOG_INF("CMIG", "Kept %s: %s already exists", from.c_str(), to.c_str());
    return;
  }
  if (!Storage.rename(from.c_str(), to.c_str())) {
    LOG_ERR("CMIG", "Could not rename %s to %s", from.c_str(), to.c_str());
    return;
  }
  LOG_INF("CMIG", "%s -> %s", from.c_str(), to.c_str());
  RECENT_BOOKS.updatePath(bookPath, bookPath, from, to);
  pace_store::moveColophonOutOfCache(bookPath, to);  // so Clear Reading Cache cannot take it
}

void walkDir(const std::string& dirPath, const int depth, Walk& walk) {
  auto dir = Storage.open(dirPath.c_str());
  if (!dir || !dir.isDirectory()) return;
  for (auto entry = dir.openNextFile(); entry && !walk.pending.empty(); entry = dir.openNextFile()) {
    resetTaskWatchdogIfSubscribed();
    if (millis() > walk.deadline) {
      walk.outOfTime = true;
      return;
    }
    nameBuf[0] = '\0';
    entry.getName(nameBuf, sizeof(nameBuf));
    const bool isDir = entry.isDirectory();
    entry.close();
    if (nameBuf[0] == '\0') continue;
    // Hidden entries only where the file browser shows them; never the caches.
    if (nameBuf[0] == '.' && (!walk.showHidden || (depth == 0 && strcmp(nameBuf, ".crosspoint") == 0))) continue;
    const std::string path = childPath(dirPath, nameBuf);
    if (isDir) {
      if (depth < MAX_DEPTH) walkDir(path, depth + 1, walk);
      if (walk.outOfTime) return;
    } else if (FsHelpers::hasReflowableBookExtension(path)) {
      adopt(path, walk);
    }
  }
}

}  // namespace

void run(const bool afterPanic) {
  if (Storage.exists(MARKER)) return;
  Walk walk;
  walk.pending = legacyCaches();
  if (!walk.pending.empty()) {
    const unsigned long started = millis();
    LOG_INF("CMIG", "%u book caches to rename", static_cast<unsigned>(walk.pending.size()));
    // The paths the old names were made from: the open book and the recent ones.
    std::vector<std::string> known;
    if (!APP_STATE.openEpubPath.empty()) known.push_back(APP_STATE.openEpubPath);
    for (const auto& book : RECENT_BOOKS.getBooks()) known.push_back(book.path);
    for (const auto& path : known) {
      if (FsHelpers::hasReflowableBookExtension(path)) adopt(path, walk);
    }
    // A boot after a crash skips the walk, in case the walk was the crash.
    if (!walk.pending.empty() && afterPanic) {
      LOG_ERR("CMIG", "After a crash: card walk left for the next boot");
      return;
    }
    if (!walk.pending.empty()) {
      walk.deadline = started + WALK_BUDGET_MS;
      walk.showHidden = SETTINGS.showHiddenFiles != 0;
      walkDir("/", 0, walk);
    }
    if (walk.outOfTime) LOG_ERR("CMIG", "Card walk stopped after %lu ms", WALK_BUDGET_MS);
    if (!walk.pending.empty()) {
      LOG_INF("CMIG", "%u old caches left as they are", static_cast<unsigned>(walk.pending.size()));
    }
    LOG_INF("CMIG", "Done in %lu ms", millis() - started);
  }
  if (!Storage.writeFile(MARKER, "")) LOG_ERR("CMIG", "Could not write %s", MARKER);
}

}  // namespace cache_migration

#endif  // FREEINK_DEVICE_DYADINK
