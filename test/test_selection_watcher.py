"""Run with python3 test/test_selection_watcher.py (requires a host C++ compiler).

Compiles ClipSelectionActivity's button poller and its selection watcher call
against stubs: the watcher hears of a selection only once its frame is drawn,
never while keys wait or a popup is up, once per new selection, with the text
Confirm would act on; later idle passes are rests.
"""

from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / "src/activities/reader/ClipSelectionActivity.cpp").read_text()
header = (ROOT / "src/activities/reader/ClipSelectionActivity.h").read_text()
shared = (ROOT / "src/util/WordSelectionInput.h").read_text()
helpers = "class WordSelectionInput" + shared.split("class WordSelectionInput", 1)[1] + "\nusing Input = WordSelectionInput;\n"
watcher_class = "  class SelectionWatcher {" + header.split("  class SelectionWatcher {", 1)[1].split("\n  };\n", 1)[0] + "\n  };\n"
header_lines = "\n".join(line for line in header.splitlines() if "enum class RangeText" in line or "RangeText textForRange(" in line) + "\n"
text_for_range = "ClipSelectionActivity::RangeText ClipSelectionActivity::textForRange" + source.split(
    "ClipSelectionActivity::RangeText ClipSelectionActivity::textForRange", 1
)[1].split("void ClipSelectionActivity::confirmSelection", 1)[0]
watch = "void ClipSelectionActivity::watchSelection()" + source.split(
    "void ClipSelectionActivity::watchSelection()", 1
)[1].split("void ClipSelectionActivity::loopButtons()", 1)[0]
loop_buttons = "void ClipSelectionActivity::loopButtons()" + source.split(
    "void ClipSelectionActivity::loopButtons()", 1
)[1].split("void ClipSelectionActivity::loop()", 1)[0]

harness = r"""
#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
uint32_t clockMs = 0;
uint32_t millis() { return clockMs; }
#define LOG_ERR(...) ((void)0)
constexpr size_t CLIPPING_TEXT_MAX = 4096;
size_t heapFree = 1 << 20;
struct HalMemory {
  struct Heap { size_t freeBytes, largestBlockBytes; };
  static Heap getDefaultHeap() { return {heapFree, heapFree}; }
};
struct RenderLock {
  enum class Mode { Try };
  static inline bool busy = false;
  explicit RenderLock(Mode) {}
  bool ownsLock() const { return !busy; }
};
struct MappedInputManager {
  enum class Button { ScreenLeft, ScreenRight, ScreenUp, ScreenDown, Confirm, Back, NavPrevious, NavNext };
  uint8_t pressed = 0, released = 0, held = 0;
  bool wasPressed(Button b) const { return pressed & (1 << static_cast<int>(b)); }
  bool wasReleased(Button b) const { return released & (1 << static_cast<int>(b)); }
  bool isPressed(Button b) const { return held & (1 << static_cast<int>(b)); }
};
struct Activity { static constexpr uint32_t NOTHING_TIMED = UINT32_MAX; };
struct Popup {
  bool active = false;
  bool isActive() const { return active; }
};
""" + helpers + r"""
std::vector<std::string> events;
size_t lastMaxBytes = 0;

struct ClipSelectionActivity : Activity {
""" + watcher_class + r"""
""" + header_lines + r"""
  MappedInputManager mappedInput;
  Popup actionPopup;
  size_t wordCount = 20;
  int selected = 3, rangeStart = -1;
  int lastRenderedSelected = -1, lastRenderedRangeStart = -1;
  bool finished = false;
  std::array<uint8_t, 16> pendingButtons{};
  size_t pendingButtonCount = 0;
  WordSelectionInput selectionInput;
  std::unique_ptr<SelectionWatcher> selectionWatcher;
  int watchedFirst = -1;
  int watchedLast = -1;
  std::string watchedText;

  // Confirm anchors the range first, then acts on it (confirmSelection()).
  bool handleButtons(uint8_t buttons) {
    if (buttons & Input::INPUT_CONFIRM) {
      if (rangeStart < 0) rangeStart = selected; else finished = true;
      return true;
    }
    selected += bool(buttons & Input::INPUT_RIGHT) - bool(buttons & Input::INPUT_LEFT);
    return false;
  }
  bool buildSelectedText(int first, int last, std::string& text, size_t maxBytes) const {
    lastMaxBytes = maxBytes;
    text = std::to_string(first) + "-" + std::to_string(last);
    return last - first < 5;
  }
  // The render task drew the current selection and its refresh ended.
  void render() {
    lastRenderedSelected = selected;
    lastRenderedRangeStart = rangeStart;
  }
  void watchSelection();
  uint32_t msUntilTimedChange() const;
  void loopButtons();
};

struct Recorder : ClipSelectionActivity::SelectionWatcher {
  void shown(const std::string& text, bool fits) override { events.push_back(text + (fits ? "" : "!")); }
  void resting(const std::string& text) override { events.push_back("rest " + text); }
  uint32_t msUntilTimedChange() const override { return 7; }
};

""" + text_for_range + watch + loop_buttons + r"""
void poll(ClipSelectionActivity& a, uint8_t pressed = 0, uint8_t released = 0) {
  clockMs += 20;
  a.mappedInput = {pressed, released, pressed};
  a.loopButtons();
}
std::vector<std::string> take() {
  auto out = events;
  events.clear();
  return out;
}
using V = std::vector<std::string>;
constexpr uint8_t RIGHT = 1 << static_cast<int>(MappedInputManager::Button::ScreenRight);
constexpr uint8_t CONFIRM = 1 << static_cast<int>(MappedInputManager::Button::Confirm);

int main() {
  {  // No watcher: nothing to call.
    ClipSelectionActivity a;
    a.render();
    poll(a);
    assert(take().empty());
    assert(a.msUntilTimedChange() == Activity::NOTHING_TIMED);
  }
  ClipSelectionActivity a;
  a.selectionWatcher = std::make_unique<Recorder>();
  // Before the first frame is drawn the watcher hears nothing.
  poll(a);
  assert(take().empty());
  a.render();
  poll(a);
  assert(take() == (V{"3-3"}) && lastMaxBytes == CLIPPING_TEXT_MAX);
  poll(a);
  poll(a);
  assert(take() == (V{"rest 3-3", "rest 3-3"}));
  // While a frame refreshes (the render task holds the lock) nothing is said.
  RenderLock::busy = true;
  poll(a, RIGHT);
  poll(a);
  assert(take().empty() && a.pendingButtonCount == 1);
  RenderLock::busy = false;
  // The pass that applies the step says nothing; nor do passes before its frame.
  poll(a);
  assert(a.selected == 4 && take().empty());
  poll(a);
  assert(take().empty());
  a.render();
  poll(a);
  assert(take() == (V{"4-4"}));
  // Anchoring the range on the same word is no new selection.
  poll(a, 0, CONFIRM);
  assert(a.rangeStart == 4 && take().empty());
  a.render();
  poll(a);
  assert(take() == (V{"rest 4-4"}));
  assert(a.msUntilTimedChange() == 7);  // the watcher's, while it follows the screen
  // Extending it is.
  poll(a, RIGHT);
  a.render();
  poll(a);
  assert(take() == (V{"4-5"}));
  // A popup owns the screen: the watcher hears nothing and holds off no sleep.
  a.actionPopup.active = true;
  poll(a);
  assert(take().empty());
  assert(a.msUntilTimedChange() == Activity::NOTHING_TIMED);
  a.actionPopup.active = false;
  // A range past the clipping limit comes cut, marked as not fitting.
  a.selected = 10;
  a.render();
  poll(a);
  assert(take() == (V{"4-10!"}));
  // Without room for the text the watcher waits, rather than abort on reserve().
  a.selected = 9;
  a.render();
  heapFree = 100;
  a.watchedText = std::string();  // no capacity kept
  poll(a);
  assert(take().empty());
  assert(a.msUntilTimedChange() == Activity::NOTHING_TIMED);  // its work is for a selection gone
  heapFree = 1 << 20;
  poll(a);
  assert(take() == (V{"4-9!"}));
  // The pass that acts on Confirm (and finishes) starts no work.
  poll(a, 0, CONFIRM);
  assert(a.finished && take().empty());
}
"""

with tempfile.TemporaryDirectory() as directory:
    cpp = Path(directory) / "watcher.cpp"
    executable = Path(directory) / "watcher"
    cpp.write_text(harness)
    subprocess.run(["c++", "-std=c++20", "-Wall", "-Wextra", "-Werror", str(cpp), "-o", str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
print("Selection watcher checks passed")
