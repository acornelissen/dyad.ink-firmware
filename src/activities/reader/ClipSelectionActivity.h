#pragma once

#include <Epub/Page.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "clippings/SelectionHandles.h"
#include "components/OptionPopup.h"
#include "components/themes/BaseTheme.h"
#include "util/WordSelectionInput.h"

class ClipSelectionActivity final : public Activity {
 public:
  enum class Mode : uint8_t { Clip, Lookup, DefinitionLookup };

  struct Selection {
    uint16_t firstPage = 0;
    uint16_t lastPage = 0;
    uint16_t firstWord = 0;
    uint16_t lastWord = 0;
    bool valid = false;
  };

  ClipSelectionActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                        std::vector<std::unique_ptr<Page>> pages, int marginLeft, int marginTop, int initialX = -1,
                        int initialY = -1, Mode mode = Mode::Clip);

  // The definition viewer retains these pages until this child exits.
  ClipSelectionActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                        std::span<const std::unique_ptr<Page>> borrowedPages, int marginLeft, int marginTop,
                        Selection selection, int initialX = -1, int initialY = -1);

  // Select across all supplied pages, starting on the reading page.
  void setLookupWindow(const uint8_t readingPage) {
    currentPageOffset = readingPage;
    wholeWindow = true;
  }

  // Restore a previous selection relative to the reading page on enter.
  void setInitialSelection(const Selection& selection) { initialSelection = selection; }

  // Two-handle selection on button input, in Clip mode only: these keys move
  // the first and the last selected word, Confirm saves and Back cancels. It
  // opens on the first word. Call before onEnter.
  struct HandleKeys {
    MappedInputManager::Button startPrevious;
    MappedInputManager::Button startNext;
    MappedInputManager::Button endPrevious;
    MappedInputManager::Button endNext;
  };
  void setHandleKeys(const HandleKeys& keys) {
    handleKeys = keys;
    handlesBound = true;
  }

  // Preview the selection on change and on return from another screen.
  // The text is cut at the clipping limit when it does not fit.
  using SelectionPreview = void (*)(const std::string& text, bool fits);
  void setSelectionPreview(const SelectionPreview preview) { selectionPreview = preview; }

  // Follows a one-cursor selection made with buttons (not the two-handle or
  // touch selection) while this screen is open; the screen owns it.
  class SelectionWatcher {
   public:
    virtual ~SelectionWatcher() = default;
    // shown() and resting() come from loop() with the render lock held, once
    // the frame showing the current selection has been drawn and no key
    // waits, so work done in them never holds up a step still being drawn.
    // The frame's refresh has ended by then, unless presentFrame() took it:
    // that refresh is the watcher's, and they may come before it ends.
    // A new selection is on screen: the text Confirm would act on, and
    // whether it fits the clipping limit (cut at the limit when it does not).
    virtual void shown(const std::string& text, bool fits) = 0;
    // Each later pass while that selection stays, with its text again.
    virtual void resting(const std::string& text) = 0;
    // Each frame, from the render task, once it is drawn in the renderer and
    // before it is shown, with the page (offset from the first) it shows. True
    // when the watcher has shown it itself, on another display; the refresh
    // it started is then its own to track.
    virtual bool presentFrame(uint8_t /*pageOffset*/) { return false; }
    // How soon resting() has work to do, as Activity::msUntilTimedChange().
    virtual uint32_t msUntilTimedChange() const { return Activity::NOTHING_TIMED; }
  };
  void setSelectionWatcher(std::unique_ptr<SelectionWatcher> watcher) { selectionWatcher = std::move(watcher); }

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool isReaderActivity() const override { return true; }
  bool handleHomeGesture() override;
  uint32_t msUntilTimedChange() const override;

 private:
  struct WordBox {
    int16_t x = 0;
    int16_t y = 0;
    int16_t width = 0;
    int16_t height = 0;
    uint16_t row = 0;
    uint8_t pageOffset = 0;
    uint16_t pageWordIndex = 0;
    uint32_t startOffset = UINT32_MAX;
    uint32_t endOffset = UINT32_MAX;
    const char* text = nullptr;
    bool paragraphStart = false;
    bool isRtl = false;
    bool discretionaryHyphen = false;
  };

  static constexpr size_t MAX_SELECTABLE_WORDS = 240;

  bool extractWords();
  size_t pageCount() const { return borrowedPages.empty() ? pages.size() : borrowedPages.size(); }
  const Page& pageAt(size_t index) const { return *(borrowedPages.empty() ? pages[index] : borrowedPages[index]); }
  bool isLookup() const { return mode != Mode::Clip; }
  int firstAction() const { return lookupAvailable ? 0 : 1; }
  int actionCount() const { return mode == Mode::DefinitionLookup ? 1 : 3 - firstAction(); }
  int actionAt(int x, int y) const;
  void placeCursor();
  int closestInRow(uint16_t row, int centerX) const;
  int wordAt(int x, int y) const;
  int dragWordAt(int x, int y) const;
  bool selectionContains(int x, int y) const;
  int nextPageStartIndexForTouchDrag() const;
  bool isWithinCurrentPageEndDwellSlop(int x, int y) const;
  void moveVertical(int direction);
  void selectIndex(int index);
  void moveToPage(int pageOffset);
  void confirmSelection(ClippingResult::Action action = ClippingResult::Action::Clip);
  void watchSelection();
  void loopButtons();
  bool handleButtons(uint8_t buttons);
  bool usesHandles() const { return handlesBound && mode == Mode::Clip && !mappedInput.hasTouch(); }
  void loopHandles();
  int lineTarget(int index, int direction) const;
  const char* handleLabel(MappedInputManager::Button button) const;
  void showFrame();
  Rect handleRect(int index, bool start) const;
  Rect actionRect() const;
  int selectionTop() const;
  int selectionBottom() const;
  int textOffset() const;
  int textXOffset() const;
  void cancel();
  bool buildSelectedText(int first, int last, std::string& text, size_t maxBytes) const;
  // The text Confirm acts on for words first..last, into `text` (its buffer reused).
  enum class RangeText : uint8_t { Fits, TooLong, NoRoom };
  RangeText textForRange(int first, int last, std::string& text) const;
  void drawSelection() const;
  bool renderIncremental();
  void ditherGapBetween(const WordBox& a, const WordBox& b, int offsetX, int offset) const;

  std::vector<std::unique_ptr<Page>> pages;
  std::span<const std::unique_ptr<Page>> borrowedPages;
  Selection initialSelection;
  const int marginLeft;
  const int marginTop;
  const int initialX;
  const int initialY;
  const Mode mode;
  bool lookupAvailable = false;
  bool wholeWindow = false;
  OptionPopup actionPopup;
  // ponytail: retain 16 button frames during refresh; increase only if overflow is observed.
  std::array<uint8_t, 16> pendingButtons{};
  size_t pendingButtonCount = 0;
  WordSelectionInput selectionInput;
  int fontId = 0;
  int lineHeight = 0;
  std::unique_ptr<WordBox[]> words;
  size_t wordCount = 0;
  int selected = 0;
  int rangeStart = -1;
  uint8_t currentPageOffset = 0;
  uint16_t rowCount = 0;
  bool touchDragSelecting = false;
  bool ignoreInitialTouch = false;
  int dragOffsetX = 0;
  int dragOffsetY = 0;
  bool touchDragHasMoved = false;
  int touchDragStartX = 0;
  int touchDragStartY = 0;
  int touchDragPageEndIndex = -1;
  unsigned long touchDragPageEndHeldSince = 0;
  uint32_t lastRenderedVisit = 0;
  int lastRenderedSelected = -1;
  int lastRenderedRangeStart = -1;
  int lastRenderedPageOffset = -1;
  int lastRenderedTextOffset = 0;
  int lastRenderedTextXOffset = 0;
  HandleKeys handleKeys{};
  bool handlesBound = false;
  // startPrevious, startNext, endPrevious, endNext, as in handleKeys.
  std::array<selectionHandles::KeyRepeat, 4> handleRepeats{};
  selectionHandles::StepQueue pendingSteps;
  // Confirm and Back act on their release, only after a press on this screen.
  bool confirmArmed = false;
  bool backArmed = false;
  bool confirmPending = false;
  bool backPending = false;
  SelectionPreview selectionPreview = nullptr;
  // The selection last passed to selectionPreview, and its text, kept for the
  // activity's life so each step reuses the buffer.
  int previewFirst = -1;
  int previewLast = -1;
  std::string previewText;
  std::unique_ptr<SelectionWatcher> selectionWatcher;
  // The selection last passed to the watcher, and its text, kept for the
  // activity's life so each new selection reuses the buffer.
  int watchedFirst = -1;
  int watchedLast = -1;
  std::string watchedText;
};
