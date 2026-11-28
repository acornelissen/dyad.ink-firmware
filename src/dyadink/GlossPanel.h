#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <GfxRenderer.h>
#include <HalMemory.h>
#include <HalStorage.h>

#include <string>
#include <string_view>
#include <vector>

#include "CommonWords.h"
#include "Gloss.h"
#include "GlossSession.h"
#include "util/Dictionary.h"

// dip-q1f.25: Word notes, the third thing panel B can hold beside the
// companion. What it keeps while it is on (the common words list, the
// dictionary, the pages worked out) and how panel B draws it. The reader
// decides when the work is done: one bounded step at a time, after the page
// shows (EpubReaderActivity::glossTick()).
namespace gloss_panel {

// What panel B says.
enum class Status : uint8_t {
  Notes,             // the page's notes (none: no uncommon words)
  Working,           // still looking them up
  NoList,            // no common words list on the card
  BadList,           // a list this firmware cannot read
  NoDictionary,      // none chosen in Settings
  DictionaryFailed,  // the chosen one would not open
  Indexing,          // the dictionary is being indexed
  LowMemory,
};

// Draws panel B's Word notes with `r` (panel A's renderer before a copy
// across, or panel B's own) on a cleared screen. `notes` for Notes.
void draw(GfxRenderer& r, Status status, const gloss::PageNotes* notes);

// Everything Word notes keep while they are on; freed when they go off.
class Session {
 public:
  // One piece of the list's loading, a chunk of the file a step. True while
  // it did work; false once the list is loaded or known to be missing.
  bool loadListStep();
  // Looks for the list again (it may have been copied since) when it was missing.
  void retryMissingList();

  // Opens the chosen dictionary, again if Settings chose another since.
  // True when it did something (opened, or found it needs indexing).
  bool openDictionaryStep();
  bool dictionaryNeedsIndex() const { return dictionary == DictState::NeedsIndex; }
  // Blocks while the .qidx sidecar is built, once per dictionary, without
  // the render lock: it changes nothing the render reads. indexBuilt(), under
  // the lock, takes its result.
  bool buildIndex(Dictionary::IndexResult& result);
  void indexBuilt(bool built, Dictionary::IndexResult result);

  // What panel B should say for `key` now.
  Status wanted(const gloss::PageKey& key) const;

  // Starts looking up `key`'s words: `text` is the page (joined words),
  // `startsSentence` whether it opens a paragraph.
  void startPage(const gloss::PageKey& key, std::string_view text, bool startsSentence);
  bool working(const gloss::PageKey& key) const { return job.key == key && job.active; }
  // Looks up one word. True when the page is done and its notes are cached.
  bool lookupStep();

  const gloss::PageNotes* notesFor(const gloss::PageKey& key) const { return cache.find(key); }

  // What panel B last showed, so it is drawn only when that changes.
  struct Shown {
    gloss::PageKey key;
    Status status = Status::Working;
    bool valid = false;
  };
  Shown shown;
  // `key` with `status` is on panel B now.
  void showing(const gloss::PageKey& key, Status status) {
    shown = Shown{key, status, true};
    cache.touch(key);
  }
  bool showsAlready(const gloss::PageKey& key, Status status) const;

 private:
  enum class ListState : uint8_t { Unloaded, Loading, Ready, Missing, Bad, LowMemory };
  enum class DictState : uint8_t { Closed, NeedsIndex, Ready, Failed, LowMemory };
  static bool isCommon(const void* session, std::string_view word);

  ListState listState = ListState::Unloaded;
  HalFile listFile;
  HalMemory::PsramBuffer listData;
  size_t listSize = 0;
  size_t listRead = 0;
  common_words::List list;

  DictState dictionary = DictState::Closed;
  Dictionary dict;
  std::string dictName;  // what `dict` holds, as SETTINGS.dictionaryName was

  struct Job {
    gloss::PageKey key;
    bool active = false;
    std::vector<std::string> words;
    size_t next = 0;
    gloss::PageNotes notes;
    std::string headwords[gloss::MAX_WORDS];  // to show a headword once
    unsigned long startedMs = 0;
  };
  Job job;
  gloss::PageCache cache;
};

}  // namespace gloss_panel

#endif
