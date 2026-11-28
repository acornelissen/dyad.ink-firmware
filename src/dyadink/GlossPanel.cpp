#include "GlossPanel.h"

#if FREEINK_DEVICE_DYADINK

#include <I18n.h>
#include <Logging.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <cstring>

#include "CrossPointSettings.h"
#include "fontIds.h"
#include "util/HtmlToPlainText.h"

namespace gloss_panel {

namespace {

// Where dictionaries live (docs/dictionary.md), the hidden folder second.
constexpr const char* LIST_PATHS[] = {"/dictionaries/common-words.txt", "/.dictionaries/common-words.txt"};
constexpr size_t LIST_CHUNK_BYTES = 32 * 1024;  // one step's read: about 15 ms of the card

const char* messageFor(const Status status) {
  switch (status) {
    case Status::Working:
      return tr(STR_WORD_NOTES_LOOKING_UP);
    case Status::NoList:
      return tr(STR_WORD_NOTES_NO_LIST);
    case Status::BadList:
      return tr(STR_WORD_NOTES_BAD_LIST);
    case Status::NoDictionary:
      return tr(STR_WORD_NOTES_NO_DICTIONARY);
    case Status::DictionaryFailed:
      return tr(STR_WORD_NOTES_DICTIONARY_FAILED);
    case Status::Indexing:
      return tr(STR_WORD_NOTES_INDEXING);
    case Status::LowMemory:
      return tr(STR_WORD_NOTES_LOW_MEMORY);
    case Status::Notes:
      break;
  }
  return nullptr;
}

void indexYield(void*) { vTaskDelay(1); }

}  // namespace

void draw(GfxRenderer& r, const Status status, const gloss::PageNotes* notes) {
  // The companion's layout (drawCompanion): heading, then the list in the UI font.
  constexpr int SIDE = 36;
  constexpr int GAP = 14;  // between notes
  const int width = r.getScreenWidth();
  const int textWidth = width - 2 * SIDE;
  int y = 48;
  r.drawText(UI_12_FONT_ID, SIDE, y, tr(STR_WORD_NOTES), true, EpdFontFamily::BOLD);
  y += 48;
  const int lineHeight = r.getLineHeight(UI_10_FONT_ID);
  const int room = r.getScreenHeight() - 40 - y;
  const char* message = messageFor(status);
  if (status == Status::Notes && (!notes || notes->count == 0)) message = tr(STR_WORD_NOTES_NONE);
  if (message) {
    for (const auto& line : r.wrappedText(UI_10_FONT_ID, message, textWidth, std::max(1, room / lineHeight))) {
      r.drawText(UI_10_FONT_ID, SIDE, y, line.c_str());
      y += lineHeight;
    }
    return;
  }
  // Each definition in up to two lines; as many whole notes as fit.
  std::vector<std::string> lines[gloss::MAX_WORDS];
  uint8_t lineCounts[gloss::MAX_WORDS] = {};
  const size_t count = std::min<size_t>(notes->count, gloss::MAX_WORDS);
  for (size_t i = 0; i < count; ++i) {
    lines[i] = r.wrappedText(UI_10_FONT_ID, notes->notes[i].definition, textWidth, 2);
    lineCounts[i] = static_cast<uint8_t>(lines[i].size());
  }
  const size_t shown = gloss::notesThatFit(lineCounts, count, lineHeight, GAP, room);
  for (size_t i = 0; i < shown; ++i) {
    r.drawText(UI_10_FONT_ID, SIDE, y,
               r.truncatedText(UI_10_FONT_ID, notes->notes[i].word, textWidth, EpdFontFamily::BOLD).c_str(), true,
               EpdFontFamily::BOLD);
    y += lineHeight;
    for (const auto& line : lines[i]) {
      r.drawText(UI_10_FONT_ID, SIDE, y, line.c_str());
      y += lineHeight;
    }
    y += GAP;
  }
}

bool Session::loadListStep() {
  if (listState == ListState::Unloaded) {
    const char* path = nullptr;
    for (const char* candidate : LIST_PATHS) {
      if (Storage.exists(candidate)) {
        path = candidate;
        break;
      }
    }
    if (!path || !Storage.openFileForRead("GLOS", path, listFile)) {
      listState = ListState::Missing;
      return true;
    }
    listSize = listFile.fileSize();
    if (listSize == 0 || listSize > common_words::MAX_FILE_BYTES) {
      LOG_ERR("GLOS", "%s: %u bytes is not a common words list", path, static_cast<unsigned>(listSize));
      listFile.close();
      listState = ListState::Bad;
      return true;
    }
    // One more byte for a last newline the file may lack.
    listData = HalMemory::allocatePsram(listSize + 1);
    if (!listData) {
      LOG_ERR("GLOS", "OOM: common words list (%u bytes of PSRAM)", static_cast<unsigned>(listSize + 1));
      listFile.close();
      listState = ListState::LowMemory;
      return true;
    }
    listRead = 0;
    listState = ListState::Loading;
    return true;
  }
  if (listState != ListState::Loading) return false;
  const size_t want = std::min(LIST_CHUNK_BYTES, listSize - listRead);
  const int got = listFile.read(listData.get() + listRead, want);
  if (got <= 0) {
    LOG_ERR("GLOS", "Common words list: read failed at %u", static_cast<unsigned>(listRead));
    listFile.close();
    listData.reset();
    listState = ListState::Bad;
    return true;
  }
  listRead += static_cast<size_t>(got);
  if (listRead < listSize) return true;
  listFile.close();
  char* const text = reinterpret_cast<char*>(listData.get());
  size_t size = common_words::dropCarriageReturns(text, listSize);
  if (size == 0 || text[size - 1] != '\n') text[size++] = '\n';
  const auto parsed = common_words::parse(text, size, list);
  if (parsed != common_words::Parsed::Ok) {
    LOG_ERR("GLOS", "Common words list refused (%s)",
            parsed == common_words::Parsed::NotAList ? "not a list" : "damaged");
    listData.reset();
    listState = ListState::Bad;
    return true;
  }
  LOG_INF("GLOS", "Common words list: %u words, %u bytes of PSRAM", static_cast<unsigned>(list.count),
          static_cast<unsigned>(listSize + 1));
  listState = ListState::Ready;
  return true;
}

void Session::retryMissingList() {
  if (listState == ListState::Missing) listState = ListState::Unloaded;
}

bool Session::isCommon(const void* session, const std::string_view word) {
  return common_words::contains(static_cast<const Session*>(session)->list, word);
}

bool Session::openDictionaryStep() {
  if (dictName != SETTINGS.dictionaryName) {
    // Settings chose another: its definitions differ, so the pages are redone.
    dictName = SETTINGS.dictionaryName;
    dictionary = DictState::Closed;
    cache.clear();
    job.active = false;
  }
  if (dictionary != DictState::Closed || dictName.empty()) return false;
  if (!dict.open(dictName.c_str())) {
    dictionary = DictState::Failed;
    return true;
  }
  dictionary = dict.needsIndex() ? DictState::NeedsIndex : DictState::Ready;
  return true;
}

bool Session::buildIndex(Dictionary::IndexResult& result) {
  result = Dictionary::IndexResult::Ok;
  const auto t0 = millis();
  const bool built = dict.buildIndex(&indexYield, nullptr, &result);
  LOG_INF("GLOS", "Dictionary index %s in %lums", built ? "built" : "failed", millis() - t0);
  return built;
}

void Session::indexBuilt(const bool built, const Dictionary::IndexResult result) {
  if (built) {
    dictionary = DictState::Ready;
    return;
  }
  LOG_ERR("GLOS", "Dictionary index failed (%d)", static_cast<int>(result));
  dictionary = result == Dictionary::IndexResult::LowMemory ? DictState::LowMemory : DictState::Failed;
}

Status Session::wanted(const gloss::PageKey& key) const {
  switch (listState) {
    case ListState::Unloaded:
    case ListState::Loading:
      return Status::Working;
    case ListState::Missing:
      return Status::NoList;
    case ListState::Bad:
      return Status::BadList;
    case ListState::LowMemory:
      return Status::LowMemory;
    case ListState::Ready:
      break;
  }
  if (SETTINGS.dictionaryName[0] == '\0') return Status::NoDictionary;
  if (dictName != SETTINGS.dictionaryName) return Status::Working;
  switch (dictionary) {
    case DictState::Closed:
      return Status::Working;
    case DictState::NeedsIndex:
      return Status::Indexing;
    case DictState::Failed:
      return Status::DictionaryFailed;
    case DictState::LowMemory:
      return Status::LowMemory;
    case DictState::Ready:
      break;
  }
  return cache.find(key) ? Status::Notes : Status::Working;
}

bool Session::showsAlready(const gloss::PageKey& key, const Status status) const {
  if (!shown.valid || shown.status != status) return false;
  return status != Status::Notes || shown.key == key;
}

void Session::startPage(const gloss::PageKey& key, const std::string_view text, const bool startsSentence) {
  job.key = key;
  job.active = true;
  job.words = gloss::uncommonWords(text, startsSentence, &Session::isCommon, this);
  job.next = 0;
  job.notes.key = key;  // reset in place: the notes are 2 KB, too big for a stack temporary
  job.notes.count = 0;
  for (auto& headword : job.headwords) headword.clear();
  job.startedMs = millis();
}

bool Session::lookupStep() {
  if (!job.active) return false;
  if (job.next < job.words.size() && job.notes.count < gloss::MAX_WORDS) {
    const std::string& word = job.words[job.next++];
    std::string definition;
    std::string headword;
    auto result = Dictionary::LookupResult::NotFound;
    if (dict.lookup(word.c_str(), definition, headword, &result)) {
      // As the definition screen reads it: NULs split fields; HTML to text.
      std::replace(definition.begin(), definition.end(), '\0', '\n');
      if (dict.definitionsAreHtml()) {
        definition = htmlToPlainText(std::move(definition), DICTIONARY_PLAIN_HEADWORD_MARKER);
      }
      const std::string text = gloss::shortDefinition(definition, headword, DICTIONARY_PLAIN_HEADWORD_MARKER);
      const std::string* const end = job.headwords + job.notes.count;
      // A word met twice in two forms ("harpooneer", "harpooneers") is noted once.
      if (!text.empty() && std::find(static_cast<const std::string*>(job.headwords), end, headword) == end) {
        auto& note = job.notes.notes[job.notes.count];
        gloss::copyInto(note.word, sizeof(note.word), word);
        gloss::copyInto(note.definition, sizeof(note.definition), text);
        job.headwords[job.notes.count] = std::move(headword);
        ++job.notes.count;
      }
    } else if (result != Dictionary::LookupResult::NotFound) {
      LOG_ERR("GLOS", "Lookup of '%s' failed (%d)", word.c_str(), static_cast<int>(result));
    }
    if (job.next < job.words.size() && job.notes.count < gloss::MAX_WORDS) return false;
  }
  cache.put(job.notes);
  job.active = false;
  LOG_DBG("GLOS", "Page %d: %u of %u words noted in %lums", job.key.page, static_cast<unsigned>(job.notes.count),
          static_cast<unsigned>(job.next), millis() - job.startedMs);
  return true;
}

void SessionDeleter::operator()(Session* const session) const { delete session; }

}  // namespace gloss_panel

#endif
