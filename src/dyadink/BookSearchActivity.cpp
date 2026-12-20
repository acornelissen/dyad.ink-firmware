#include "BookSearchActivity.h"

#if FREEINK_DEVICE_DYADINK

#include <Epub/PhraseMatcher.h>
#include <Epub/VisibleTextScanner.h>
#include <HalGPIO.h>
#include <HalMemory.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>

#include "BookSearch.h"
#include "DualPanel.h"
#include "I18nKeys.h"
#include "MappedInputManager.h"
#include "activities/RenderLock.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "util/TaskWatchdog.h"

namespace fui = freeink::ui;

namespace {
// One hit. Its text is in the session's arena, NUL-terminated.
struct Result {
  uint32_t offset;  // visible-text offset in the chapter
  uint32_t text;    // where its snippet starts in the arena
  uint16_t spine;
  uint16_t labelStart;  // where the row's label starts in the snippet
  uint16_t matchStart;  // where the phrase sits in the snippet, in bytes
  uint16_t matchLength;
};

// The snippets of every hit of one search, in PSRAM. A snippet is at most 276
// codepoints (PhraseMatcher's context), three bytes each in Chinese or
// Japanese text; a search that fills the arena sooner ends there.
constexpr size_t ARENA_BYTES = book_search::MAX_HITS * 840;

// The last search, kept while the board is awake so opening Search again in
// the same book shows it. Pinned: the arena (67 KB of PSRAM), and in internal
// RAM the hits (16 bytes each, 1.3 KB) and one title per chapter with a hit.
struct Session {
  std::string bookPath;
  std::string phrase;
  HalMemory::PsramBuffer arena;
  size_t arenaUsed = 0;
  std::vector<Result> results;
  std::vector<std::pair<uint16_t, std::string>> chapters;  // titles, by spine
  book_search::Cursor cursor;
  int focus = 0;
  int failedChapters = 0;  // could not be read: not searched
  bool arenaFull = false;

  bool finished() const { return cursor.done() || arenaFull || results.size() >= book_search::MAX_HITS; }
  book_search::Notice notice() const { return book_search::notice(results.size(), arenaFull, failedChapters); }
};
Session session;

const char* snippetOf(const Result& result) { return reinterpret_cast<const char*>(session.arena.get()) + result.text; }

const char* chapterOf(const Result& result) {
  for (const auto& chapter : session.chapters) {
    if (chapter.first == result.spine) return chapter.second.c_str();
  }
  return "";
}

// The chapter's title for the hits' second line, kept once per chapter.
void keepChapterTitle(const Epub& epub, const int spine) {
  for (const auto& chapter : session.chapters) {
    if (chapter.first == spine) return;
  }
  const int toc = epub.getTocIndexForSpineIndex(spine);
  session.chapters.emplace_back(static_cast<uint16_t>(spine), toc >= 0 ? epub.getTocItem(toc).title : std::string());
}

bool anyKeyDown(const MappedInputManager& input) {
  using Button = MappedInputManager::Button;
  return input.isPressed(Button::Back) || input.isPressed(Button::Confirm) || input.isPressed(Button::Left) ||
         input.isPressed(Button::Right) || input.isPressed(Button::Up) || input.isPressed(Button::Down);
}

// Passes the chapter's text to the matcher and ends the scan on a key. The
// main loop does not run during a chapter, so the keys are sampled here, on
// each chunk of the chapter; two samples in a row debounce a press.
class KeyStopSink final : public VisibleTextSink {
 public:
  KeyStopSink(textsearch::PhraseMatcher& matcher, const MappedInputManager& input) : matcher(matcher), input(input) {}
  void onVisibleText(const char* utf8, const size_t len, const uint32_t firstOffset) override {
    matcher.onVisibleText(utf8, len, firstOffset);
  }
  void onBlockBreak() override { matcher.onBlockBreak(); }
  bool wantsStop() const override {
    resetTaskWatchdogIfSubscribed();  // a chapter can be a whole text file
    if (!keyDown) {
      input.update(true);
      keyDown = anyKeyDown(input);
    }
    return keyDown || matcher.wantsStop();
  }
  bool stoppedByKey() const { return keyDown; }

 private:
  textsearch::PhraseMatcher& matcher;
  const MappedInputManager& input;
  mutable bool keyDown = false;
};
}  // namespace

BookSearchActivity::BookSearchActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                       std::shared_ptr<Epub> epub, const int spineIndex,
                                       const uint32_t visibleTextOffset)
    : UiListActivity("BookSearch", renderer, mappedInput),
      epub(std::move(epub)),
      startSpine(spineIndex),
      startOffset(visibleTextOffset) {}

void BookSearchActivity::onEnter() {
  UiListActivity::onEnter();
  RenderLock lock;
  if (epub && session.bookPath == epub->getPath() && !session.phrase.empty()) {
    // The last search in this book, at the hit last looked at.
    state = session.finished() ? State::Done : State::Paused;
    rebuildRows();
    nav.selected = std::clamp(session.focus, 0, std::max(0, listCount() - 1));
  } else {
    state = State::Asking;
    rebuildRows();
  }
}

const char* BookSearchActivity::headerTitle() const {
  if (state == State::Asking) return tr(STR_SEARCH);
  switch (session.notice()) {
    case book_search::Notice::None:
      return tr(STR_SEARCH);
    case book_search::Notice::Limit:
      return tr(STR_SEARCH_LIMIT);
    case book_search::Notice::Skipped:
      return tr(STR_SEARCH_SKIPPED);
    case book_search::Notice::LimitAndSkipped:
      return tr(STR_SEARCH_LIMIT_SKIPPED);
  }
  return tr(STR_SEARCH);
}

BookSearchActivity::Row BookSearchActivity::rowAt(const int index) const {
  const int hits = static_cast<int>(session.results.size());
  if (index < hits) return Row::Hit;
  if (index == hits && state == State::Scanning) return Row::Searching;
  if (index == hits && state == State::Paused) return Row::FindMore;
  return Row::NewSearch;
}

void BookSearchActivity::rebuildRows() {
  rowItems.clear();
  if (state == State::Asking) return;
  rowItems.reserve(session.results.size() + 2);
  for (const Result& result : session.results) {
    fui::ListItem item;
    item.label = snippetOf(result) + result.labelStart;
    item.subtitle = chapterOf(result);
    item.actionValue = static_cast<int16_t>(rowItems.size());
    rowItems.push_back(item);
  }
  if (state == State::Scanning || state == State::Paused) {
    fui::ListItem item;
    if (state == State::Scanning) {
      char text[64];
      snprintf(text, sizeof(text), tr(STR_SEARCH_SEARCHING), book_search::chapterNumberShown(session.cursor),
               std::max(1, session.cursor.spineCount));
      searchingLabel = text;
      item.label = searchingLabel.c_str();
    } else {
      item.label = tr(STR_SEARCH_FIND_MORE);
    }
    item.actionValue = static_cast<int16_t>(rowItems.size());
    rowItems.push_back(item);
  }
  fui::ListItem again;
  again.label = tr(STR_SEARCH_NEW);
  again.actionValue = static_cast<int16_t>(rowItems.size());
  rowItems.push_back(again);
  nav.selected = std::clamp(nav.selected.load(), 0, listCount() - 1);
}

void BookSearchActivity::cancel() {
  ActivityResult result;
  result.isCancelled = true;
  setResult(std::move(result));
  finish();
}

void BookSearchActivity::onBackButton() {
  session.focus = nav.selected;
  cancel();
}

void BookSearchActivity::askPhrase() {
  const std::string last = epub && session.bookPath == epub->getPath() ? session.phrase : std::string();
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_SEARCH), last,
                                                           textsearch::PhraseMatcher::MAX_PHRASE, InputType::Text);
  if (!keyboard) {
    LOG_ERR("SRCH", "OOM: search keyboard");
    cancel();
    return;
  }
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (!result.isCancelled) {
      startSearch(std::get<KeyboardResult>(result.data).text);
      return;
    }
    // Back from the keyboard: to the list, if there is one to go back to.
    if (state == State::Asking) {
      cancel();
    } else {
      requestUpdate();
    }
  });
}

void BookSearchActivity::startSearch(const std::string& phrase) {
  std::vector<textsearch::Hit> none;
  if (!epub || !textsearch::PhraseMatcher(phrase, none, 1).valid()) {
    if (state == State::Asking) cancel();
    return;
  }
  RenderLock lock;  // the render task reads the rows and the hits
  rowItems.clear();
  if (!session.arena) session.arena = HalMemory::allocatePsram(ARENA_BYTES);
  if (!session.arena) {
    LOG_ERR("SRCH", "OOM: search results (%u bytes of PSRAM)", static_cast<unsigned>(ARENA_BYTES));
    session = Session{};
    lock.unlock();
    cancel();
    return;
  }
  session.bookPath = epub->getPath();
  session.phrase = phrase;
  session.arenaUsed = 0;
  session.results.clear();
  session.results.reserve(book_search::MAX_HITS);
  session.chapters.clear();
  session.cursor = book_search::Cursor{epub->getSpineItemsCount(), startSpine, startOffset};
  session.focus = 0;
  session.failedChapters = 0;
  session.arenaFull = false;
  nav.selected = 0;
  beginPage();
}

// beginPage(), stopScan() and rebuildRows() run with the render lock held.
void BookSearchActivity::beginPage() {
  pageLimit = std::min(session.results.size() + book_search::PAGE_HITS, book_search::MAX_HITS);
  state = State::Scanning;
  armed = false;
  lastDrawMs = millis();
  rebuildRows();
  requestUpdate();
}

void BookSearchActivity::stopScan() {
  state = session.finished() ? State::Done : State::Paused;
  rebuildRows();
  requestUpdate();
}

// One chapter of the scan: a blocking read of its text from the EPUB, ended
// early by the hit limit or a key.
void BookSearchActivity::scanChapter() {
  book_search::Cursor& cursor = session.cursor;
  if (cursor.done() || session.results.size() >= pageLimit) {
    RenderLock lock;
    stopScan();
    return;
  }
  const int spine = cursor.spine();
  std::vector<textsearch::Hit> found;
  textsearch::PhraseMatcher matcher(session.phrase, found, pageLimit - session.results.size());
  matcher.beginChapter(cursor.minOffset(), cursor.endOffset());
  KeyStopSink sink(matcher, mappedInput);
  bool read = false;
  {
    VisibleTextScanner scanner(sink);
    // An early stop (the hit limit, a key) ends the read of the chapter too.
    read = epub->readItemContentsToStream(epub->getSpineItem(spine).href, scanner, 8192, /*allowEarlyStop=*/true);
    read = scanner.finish() && read;
  }
  matcher.endChapter();
  if (!read) LOG_ERR("SRCH", "Chapter %d could not be read to its end", spine);  // its hits so far still count

  RenderLock lock;   // the render task reads the rows and the hits
  rowItems.clear();  // they point at the chapter titles, which may move
  if (!read) session.failedChapters++;
  const size_t firstNew = session.results.size();
  if (!found.empty()) keepChapterTitle(*epub, spine);
  uint32_t lastTaken = 0;
  bool arenaFull = false;
  for (const textsearch::Hit& hit : found) {
    const size_t bytes = hit.snippet.size() + 1;
    if (session.arenaUsed + bytes > ARENA_BYTES) {
      arenaFull = true;
      break;
    }
    memcpy(session.arena.get() + session.arenaUsed, hit.snippet.c_str(), bytes);
    session.results.push_back({hit.offset, static_cast<uint32_t>(session.arenaUsed), static_cast<uint16_t>(spine),
                               static_cast<uint16_t>(book_search::rowLabelStart(hit.snippet, hit.matchStart)),
                               hit.matchStart, hit.matchLength});
    session.arenaUsed += bytes;
    lastTaken = hit.offset;
  }
  const bool taken = session.results.size() > firstNew;
  const bool full = session.results.size() >= pageLimit;
  if (arenaFull) {
    session.arenaFull = true;
  } else if (sink.stoppedByKey()) {
    // The chapter was cut short: the rest of it is still to do.
    if (taken) cursor.advance(true, lastTaken);
    swallowKeys = true;
  } else {
    cursor.advance(full, lastTaken);
  }

  if (arenaFull || sink.stoppedByKey() || full || cursor.done()) {
    // A page that began with "Find more" opens on its first new hit.
    if (taken && nav.selected >= static_cast<int>(firstNew)) nav.selected = static_cast<int>(firstNew);
    stopScan();
    return;
  }
  // Still scanning: show new hits at once, the chapter count now and then.
  rebuildRows();
  if (taken || millis() - lastDrawMs > 2000) {
    lastDrawMs = millis();
    requestUpdate();
  }
}

bool BookSearchActivity::handleCustomInput() {
  if (state == State::Asking) {
    if (!asked) {
      asked = true;
      askPhrase();
    }
    return true;
  }
  const bool keyActive = anyKeyDown(mappedInput) || gpio.wasAnyPressed() || gpio.wasAnyReleased();
  if (swallowKeys) {
    // The key that stopped the scan does nothing else.
    if (keyActive) return true;
    swallowKeys = false;
  }
  if (state != State::Scanning) return false;
  if (!armed) {
    // Wait out the key that started the scan.
    if (keyActive) return true;
    armed = true;
  }
  if (keyActive) {
    // A key between two chapters.
    RenderLock lock;
    swallowKeys = true;
    stopScan();
    return true;
  }
  scanChapter();
  return true;
}

void BookSearchActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  nav.selected = index;
  switch (rowAt(index)) {
    case Row::Hit: {
      ProgressChangeResult result{};
      result.spineIndex = session.results[index].spine;
      result.hasVisibleTextOffset = true;
      result.visibleTextOffset = session.results[index].offset;
      session.focus = index;
      setResult(std::move(result));
      finish();
      break;
    }
    case Row::Searching:
      break;  // any key has already stopped it
    case Row::FindMore: {
      RenderLock lock;
      beginPage();
      break;
    }
    case Row::NewSearch:
      askPhrase();
      break;
  }
}

void BookSearchActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  if (rowItems.empty()) return;  // the keyboard is about to open
  fui::ListProps props;
  props.items = rowItems.data();
  props.count = static_cast<uint16_t>(rowItems.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  syncListViewport(screen, props);
  screen.list(props);
}

void BookSearchActivity::render(RenderLock&& lock) {
  UiListActivity::render(std::move(lock));
  if (state == State::Asking || rowItems.empty()) return;
  const int focused = std::clamp(nav.selected.load(), 0, listCount() - 1);
  switch (rowAt(focused)) {
    case Row::Hit: {
      const Result& hit = session.results[focused];
      char position[32];
      snprintf(position, sizeof(position), tr(STR_SEARCH_RESULT_N), focused + 1);
      dual_panel::showPassage(chapterOf(hit), position, snippetOf(hit), hit.matchStart, hit.matchLength);
      break;
    }
    case Row::Searching:
      dual_panel::showSettingContext(tr(STR_SEARCH), session.phrase, tr(STR_HELP_SEARCH_STOP));
      break;
    case Row::FindMore:
      dual_panel::showSettingContext(tr(STR_SEARCH_FIND_MORE), session.phrase, tr(STR_HELP_SEARCH_FIND_MORE));
      break;
    case Row::NewSearch: {
      const bool ended = state == State::Done;
      const bool nothing = ended && session.results.empty() && session.notice() == book_search::Notice::None;
      const char* help = ended && session.failedChapters > 0 ? tr(STR_HELP_SEARCH_FAILED)
                         : nothing                           ? tr(STR_HELP_SEARCH_NOTHING)
                                                             : tr(STR_HELP_SEARCH_NEW);
      dual_panel::showSettingContext(nothing ? tr(STR_SEARCH_NOTHING) : tr(STR_SEARCH_NEW), session.phrase, help);
      break;
    }
  }
}

#endif
