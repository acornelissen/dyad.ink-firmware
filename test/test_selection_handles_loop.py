"""Run with python3 test/test_selection_handles_loop.py (requires a host C++ compiler).

Compiles ClipSelectionActivity's two-handle input loop, its frame presenter and
its incremental redraw against stubs: steps taken while a frame refreshes are
applied together, the start never passes the end, a held key moves by line,
Confirm saves the final range, Back cancels, and the preview returns after an overlay.
"""

from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / "src/activities/reader/ClipSelectionActivity.cpp").read_text()
header = (ROOT / "src/activities/reader/ClipSelectionActivity.h").read_text()


def method(name, next_name):
    signature = source.index(name)
    start = source.rfind("\n", 0, signature) + 1
    return source[start:source.index(next_name, signature)].rstrip() + "\n"


def header_line(fragment):
    return next(line for line in header.splitlines() if fragment in line) + "\n"


handle_keys = "  struct HandleKeys {" + header.split("  struct HandleKeys {", 1)[1].split("  };", 1)[0] + "  };\n"
closest = method("int ClipSelectionActivity::closestInRow", "int ClipSelectionActivity::wordAt")
loop_handles = method("void ClipSelectionActivity::loopHandles", "Rect ClipSelectionActivity::handleRect")
show_frame = method("void ClipSelectionActivity::showFrame", "void ClipSelectionActivity::ditherGapBetween")
incremental = method("bool ClipSelectionActivity::renderIncremental", "void ClipSelectionActivity::drawSelection")
text_for_range = method("ClipSelectionActivity::RangeText ClipSelectionActivity::textForRange",
                        "void ClipSelectionActivity::confirmSelection")
watcher_class = "  class SelectionWatcher {" + header.split("  class SelectionWatcher {", 1)[1].split("\n  };\n", 1)[0] + "\n  };\n"

harness = r"""
#include <algorithm>
#include <array>
#include <cassert>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>
#include "clippings/SelectionHandles.h"
struct {
  uint32_t current = 0;
  uint32_t visit() const { return current; }
} activityManager;
uint32_t clockMs = 0;
uint32_t millis() { return clockMs; }
int queueFull = 0;
#define LOG_ERR(...) (++queueFull)
#define tr(id) #id
constexpr size_t CLIPPING_TEXT_MAX = 4096;
size_t heapFree = 1 << 20;
struct HalMemory {
  struct Heap { size_t freeBytes, largestBlockBytes; };
  static Heap getDefaultHeap() { return {heapFree, heapFree}; }
};
struct HalDisplay { enum RefreshMode { FAST_REFRESH, HALF_REFRESH, FULL_REFRESH }; };
struct Rect { int x = 0, y = 0, width = 0, height = 0; };
struct PrewarmScope { void endScanAndPrewarm() {} };
struct FontCacheManager { PrewarmScope createPrewarmScope() { return {}; } } fontCache;
struct Renderer {
  int displays = 0;
  HalDisplay::RefreshMode mode = HalDisplay::FULL_REFRESH;
  std::vector<std::array<int, 4>> clips;  // every setClipRect, in order
  void displayBuffer(HalDisplay::RefreshMode m) { ++displays; mode = m; }
  std::array<int, 4> getClipRect() const { return {0, 0, 1000, 1000}; }
  void setClipRect(int x, int y, int w, int h) { clips.push_back({x, y, w, h}); }
  void fillRect(int, int, int, int, bool) {}
  FontCacheManager* getFontCacheManager() { return &fontCache; }
};
struct UITheme {
  static UITheme& getInstance() { static UITheme theme; return theme; }
  Rect getScreenSafeArea(const Renderer&, bool, bool) const { return {0, 0, 1000, 1000}; }
};
struct Page {
  int renders = 0;
  bool hasImages() const { return false; }
  void render(Renderer&, int, int, int) const { ++const_cast<Page*>(this)->renders; }
};
struct Gui {
  std::string hints[4];
  void drawButtonHints(Renderer&, const char* a, const char* b, const char* c, const char* d) {
    hints[0] = a; hints[1] = b; hints[2] = c; hints[3] = d;
  }
} GUI;
struct RenderLock {
  enum class Mode { Try };
  static inline bool busy = false;
  explicit RenderLock(Mode) {}
  bool ownsLock() const { return !busy; }
};
struct MappedInputManager {
  enum class Button { Back, Confirm, Left, Right, Up, Down };
  struct Labels { const char* btn1; const char* btn2; const char* btn3; const char* btn4; };
  unsigned pressed = 0, released = 0, held = 0;
  bool swapped = false;
  static unsigned bit(Button b) { return 1u << static_cast<int>(b); }
  bool wasPressed(Button b) const { return pressed & bit(b); }
  bool wasReleased(Button b) const { return released & bit(b); }
  bool isPressed(Button b) const { return held & bit(b); }
  bool hasTouch() const { return false; }
  bool isNavDirectionSwapped() const { return swapped; }
  Labels mapLabels(const char* back, const char* confirm, const char* previous, const char* next) const {
    return {back, confirm, swapped ? next : previous, swapped ? previous : next};
  }
};
struct ClippingResult { enum class Action { Clip, Lookup, Bookmark }; };
struct Popup {
  bool active = false;
  int closed = 0;
  bool isActive() const { return active; }
  template <typename F> bool handleButtons(bool, bool, bool confirm, bool back, F&&) {
    if (confirm || back) { active = false; ++closed; }
    return true;
  }
};
struct WordBox { int16_t x = 0, y = 0, width = 0, height = 0; uint16_t row = 0; uint8_t pageOffset = 0; };
Page pages[2];
std::vector<std::string> previews;
void preview(const std::string& text, bool fits) { previews.push_back(text + (fits ? "" : "!")); }

struct Activity { static constexpr uint32_t NOTHING_TIMED = UINT32_MAX; };
struct ClipSelectionActivity {
  enum class Mode { Clip, Lookup, DefinitionLookup };
""" + watcher_class + header_line("enum class RangeText") + header_line("RangeText textForRange(") + r"""
  std::unique_ptr<SelectionWatcher> selectionWatcher;
  Mode mode = Mode::Clip;
  using SelectionPreview = void (*)(const std::string& text, bool fits);
""" + handle_keys + header_line("bool usesHandles() const") + r"""
  MappedInputManager mappedInput;
  Renderer renderer;
  Popup actionPopup;
  std::vector<WordBox> words;
  size_t wordCount = 0;
  uint16_t rowCount = 0;
  int selected = 0, rangeStart = 0;
  uint8_t currentPageOffset = 0;
  int updates = 0;
  bool cancelled = false;
  int confirmedFirst = -1, confirmedLast = -1;
  int fontId = 0, marginLeft = 0, marginTop = 0;
  int selectionDraws = 0;
  uint32_t lastRenderedVisit = 0;
  int lastRenderedSelected = -1, lastRenderedRangeStart = -1, lastRenderedPageOffset = -1;
  int lastRenderedTextOffset = 0, lastRenderedTextXOffset = 0;
  HandleKeys handleKeys{};
  bool handlesBound = false;
  std::array<selectionHandles::KeyRepeat, 4> handleRepeats{};
  selectionHandles::StepQueue pendingSteps;
  bool confirmArmed = false, backArmed = false, confirmPending = false, backPending = false;
  SelectionPreview selectionPreview = nullptr;
  int previewFirst = -1, previewLast = -1;
  std::string previewText;

  void requestUpdate() { ++updates; }
  void cancel() { cancelled = true; }
  bool isLookup() const { return false; }
  void confirmSelection(ClippingResult::Action) {
    confirmedFirst = std::min(rangeStart, selected);
    confirmedLast = std::max(rangeStart, selected);
  }
  bool buildSelectedText(int first, int last, std::string& text, size_t) const {
    text = std::to_string(first) + "-" + std::to_string(last);
    return last - first < 50;
  }
  int textOffset() const { return 0; }
  int textXOffset() const { return 0; }
  const Page& pageAt(size_t i) const { return pages[i]; }
  void drawSelection() const { ++const_cast<ClipSelectionActivity*>(this)->selectionDraws; }
  int closestInRow(uint16_t row, int centerX) const;
  void loopHandles();
  int lineTarget(int index, int direction) const;
  const char* handleLabel(MappedInputManager::Button button) const;
  void showFrame();
  bool renderIncremental();
};
""" + closest + loop_handles + text_for_range + show_frame + incremental + r"""
using B = MappedInputManager::Button;
unsigned bit(B b) { return MappedInputManager::bit(b); }

// 2 pages of 4 lines of 5 words, 20 px apart: words 0-19 on page 0, 20-39 on page 1.
ClipSelectionActivity make() {
  ClipSelectionActivity a;
  for (int i = 0; i < 40; ++i) {
    WordBox w;
    w.x = static_cast<int16_t>((i % 5) * 20);
    w.y = static_cast<int16_t>((i / 5) * 20);
    w.width = 15;
    w.height = 15;
    w.row = static_cast<uint16_t>(i / 5);
    w.pageOffset = static_cast<uint8_t>(i / 20);
    a.words.push_back(w);
  }
  a.wordCount = a.words.size();
  a.rowCount = 8;
  a.handleKeys = {B::Up, B::Down, B::Left, B::Right};
  a.handlesBound = true;
  a.selectionPreview = preview;
  return a;
}
// One frame of input: keys pressed this frame (and held), keys held, keys released.
void frame(ClipSelectionActivity& a, uint32_t t, unsigned pressed, unsigned held, unsigned released = 0) {
  clockMs = t;
  a.mappedInput.pressed = pressed;
  a.mappedInput.held = held | pressed;
  a.mappedInput.released = released;
  a.loopHandles();
}
void tap(ClipSelectionActivity& a, uint32_t& t, B key) {
  frame(a, t, bit(key), 0);
  frame(a, t + 30, 0, 0, bit(key));
  t += 60;
}

int main() {
  {  // R-NEXT moves the end a word; the cursor and the page follow it.
    auto a = make();
    uint32_t t = 0;
    tap(a, t, B::Right);
    assert(a.rangeStart == 0 && a.selected == 1 && a.updates == 1);
    tap(a, t, B::Left);
    assert(a.rangeStart == 0 && a.selected == 0 && a.updates == 2);
  }
  {  // Steps during a refresh wait, then apply together with one redraw.
    auto a = make();
    uint32_t t = 0;
    RenderLock::busy = true;
    tap(a, t, B::Right);
    tap(a, t, B::Right);
    tap(a, t, B::Right);
    tap(a, t, B::Down);
    assert(a.updates == 0 && a.selected == 0 && a.pendingSteps.pending() == 2);
    RenderLock::busy = false;
    frame(a, t, 0, 0);
    assert(a.updates == 1 && a.pendingSteps.empty());
    assert(a.rangeStart == 3 && a.selected == 1);  // start moved last: it carries the cursor
  }
  {  // The start pushes the end when they meet; it never passes it.
    auto a = make();
    uint32_t t = 0;
    tap(a, t, B::Right);
    tap(a, t, B::Right);
    for (int i = 0; i < 5; ++i) tap(a, t, B::Down);
    assert(std::min(a.rangeStart, a.selected) == 5 && std::max(a.rangeStart, a.selected) == 5);
    tap(a, t, B::Up);
    assert(std::min(a.rangeStart, a.selected) == 4 && std::max(a.rangeStart, a.selected) == 5);
  }
  {  // A held end key moves by line after the hold delay, onto the next page.
    auto a = make();
    frame(a, 0, bit(B::Right), 0);
    assert(a.selected == 1);
    frame(a, selectionHandles::KeyRepeat::HOLD_MS, 0, bit(B::Right));
    assert(a.selected == 6);
    for (uint32_t i = 1; i <= 3; ++i) {
      frame(a, selectionHandles::KeyRepeat::HOLD_MS + i * selectionHandles::KeyRepeat::LINE_MS, 0, bit(B::Right));
    }
    assert(a.selected == 21 && a.currentPageOffset == 1);
    frame(a, 5000, 0, 0);
    assert(a.selected == 21);
  }
  {  // Confirm saves the range after the steps still waiting; a stray release does nothing.
    auto a = make();
    uint32_t t = 0;
    frame(a, t, 0, 0, bit(B::Confirm));
    assert(a.confirmedFirst < 0);
    RenderLock::busy = true;
    tap(a, t, B::Right);
    tap(a, t, B::Right);
    tap(a, t, B::Confirm);
    assert(a.confirmedFirst < 0);
    RenderLock::busy = false;
    frame(a, t, 0, 0);
    assert(a.confirmedFirst == 0 && a.confirmedLast == 2);
  }
  {  // Back cancels and drops the waiting steps.
    auto a = make();
    uint32_t t = 0;
    RenderLock::busy = true;
    tap(a, t, B::Right);
    tap(a, t, B::Back);
    RenderLock::busy = false;
    frame(a, t, 0, 0);
    assert(a.cancelled && a.updates == 0 && a.selected == 0);
  }
  {  // A key held as the screen opened does nothing.
    auto a = make();
    frame(a, 0, 0, bit(B::Right) | bit(B::Down));
    frame(a, 3000, 0, bit(B::Right) | bit(B::Down));
    assert(a.updates == 0 && a.selected == 0 && a.rangeStart == 0);
  }
  {  // A popup takes Confirm and Back; steps under it are dropped.
    auto a = make();
    uint32_t t = 0;
    a.actionPopup.active = true;
    tap(a, t, B::Right);
    tap(a, t, B::Confirm);
    assert(a.actionPopup.closed == 1 && a.confirmedFirst < 0 && a.selected == 0);
  }
  {  // The hints name what each front key moves; the preview sees each range once.
    previews.clear();
    auto a = make();
    a.showFrame();
    assert(GUI.hints[0] == "STR_CANCEL" && GUI.hints[1] == "STR_DONE");
    assert(GUI.hints[2] == "STR_SELECTION_END" && GUI.hints[3] == "STR_SELECTION_END");
    assert(a.renderer.displays == 1 && a.renderer.mode == HalDisplay::FAST_REFRESH);
    a.showFrame();
    assert(previews.size() == 1 && previews[0] == "0-0");
    a.selected = 60 > 39 ? 39 : 0;
    a.rangeStart = 0;
    a.showFrame();
    assert(previews.size() == 2 && previews[1] == "0-39");
    a.handleKeys = {B::Left, B::Right, B::Up, B::Down};
    a.mappedInput.swapped = true;
    a.showFrame();
    assert(GUI.hints[2] == "STR_SELECTION_START" && GUI.hints[3] == "STR_SELECTION_START");
  }
  {  // A text past the clipping limit reaches the preview marked as not fitting.
    previews.clear();
    auto a = make();
    a.words.resize(80, a.words[39]);
    a.wordCount = a.words.size();
    a.rangeStart = 0;
    a.selected = 60;
    a.showFrame();
    assert(previews.size() == 1 && previews[0] == "0-60!");
  }
  {  // A watcher is handed every frame with its page, and may show it itself.
    struct Frames : ClipSelectionActivity::SelectionWatcher {
      std::vector<int>* pages;
      bool showsIt = false;
      explicit Frames(std::vector<int>* pages) : pages(pages) {}
      void shown(const std::string&, bool) override {}
      void resting(const std::string&) override {}
      bool presentFrame(uint8_t pageOffset) override {
        pages->push_back(pageOffset);
        return showsIt;
      }
    };
    std::vector<int> pages;
    auto a = make();
    auto watcher = std::make_unique<Frames>(&pages);
    Frames* frames = watcher.get();
    a.selectionWatcher = std::move(watcher);
    a.showFrame();
    assert(pages == (std::vector<int>{0}) && a.renderer.displays == 1);  // not shown by it: the renderer's
    a.currentPageOffset = 1;
    frames->showsIt = true;
    a.showFrame();
    assert(pages == (std::vector<int>{0, 1}) && a.renderer.displays == 1);  // shown by the watcher alone
  }
  {  // Low memory skips the preview until there is room again.
    previews.clear();
    auto a = make();
    heapFree = 100;
    a.showFrame();
    assert(previews.empty() && a.renderer.displays == 1);
    heapFree = 1 << 20;
    a.showFrame();
    assert(previews.size() == 1);
  }
  {  // Handles are for clipping: a lookup keeps the one cursor.
    auto a = make();
    a.mode = ClipSelectionActivity::Mode::Lookup;
    assert(!a.usesHandles());
  }
  {  // Without handles the one-cursor hints are kept.
    auto a = make();
    a.handlesBound = false;
    a.selectionPreview = nullptr;
    a.rangeStart = -1;
    a.showFrame();
    assert(GUI.hints[0] == "STR_BACK" && GUI.hints[1] == "STR_SELECT" && GUI.hints[2] == "STR_DIR_LEFT");
  }
  {  // Moving the start after the end redraws only what changed.
    auto a = make();
    a.lastRenderedPageOffset = 0;
    a.lastRenderedRangeStart = 0;
    a.lastRenderedSelected = 3;  // range 0-3, cursor on the end
    a.rangeStart = 3;
    a.selected = 1;  // the start moved to word 1
    assert(a.renderIncremental());
    // Words 0 (left the range), 1 (new cursor) and 3 (old cursor) and their gaps: row 0 only, then the clip is restored.
    assert(a.renderer.clips.size() == 2 && a.renderer.clips[0] == (std::array<int, 4>{0, 0, 95, 15}));
    assert(a.selectionDraws == 1 && a.renderer.displays == 1);
    assert(a.lastRenderedRangeStart == 3 && a.lastRenderedSelected == 1);
    assert(a.renderIncremental() && a.renderer.displays == 1);  // nothing changed: no refresh
  }
  {  // A range running onto this page from the last still redraws in place.
    auto a = make();
    a.currentPageOffset = 1;
    a.lastRenderedPageOffset = 1;
    a.lastRenderedRangeStart = 15;
    a.lastRenderedSelected = 22;
    a.rangeStart = 15;
    a.selected = 23;
    assert(a.renderIncremental());
    // Words 22 (old cursor) and 23 (joined the range, new cursor) and their gaps, on row 4.
    assert(a.renderer.clips.size() == 2 && a.renderer.clips[0] == (std::array<int, 4>{20, 80, 75, 15}));
    assert(a.selectionDraws == 1 && a.renderer.displays == 1);
  }
  {  // A covering activity replaced both the selection page and its preview.
    previews.clear();
    auto a = make();
    a.lastRenderedPageOffset = a.currentPageOffset;
    a.lastRenderedSelected = a.selected;
    a.lastRenderedRangeStart = a.rangeStart;
    a.showFrame();
    assert(a.renderIncremental() && a.renderer.displays == 1);
    activityManager.current += 2;  // push and pop
    assert(!a.renderIncremental());  // the caller must rebuild the whole page
    a.showFrame();
    assert(previews == (std::vector<std::string>{"0-0", "0-0"}));
    assert(a.renderIncremental() && a.renderer.displays == 2);
    assert(previews.size() == 2);

    // A cursor move before the first paint must not patch the covering frame either.
    a.mode = ClipSelectionActivity::Mode::Lookup;
    a.selectionPreview = nullptr;
    a.rangeStart = a.lastRenderedRangeStart = -1;
    activityManager.current += 2;
    ++a.selected;
    assert(!a.renderIncremental());
  }
  assert(queueFull == 0);
}
"""

with tempfile.TemporaryDirectory() as directory:
    cpp = Path(directory) / "handles.cpp"
    executable = Path(directory) / "handles"
    cpp.write_text(harness)
    subprocess.run(["c++", "-std=c++20", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(cpp), "-o",
                    str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
print("Two-handle selection loop checks passed")
