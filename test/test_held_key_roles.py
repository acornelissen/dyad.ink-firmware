"""Compile production long-press and release bookkeeping; run with python3 test/test_held_key_roles.py."""

from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / "src/MappedInputManager.cpp").read_text()


def between(start, end):
    begin = source.index(start)
    return source[begin:source.index(end, begin)]


code = between("void MappedInputManager::settleKeyRecords()", "bool MappedInputManager::isNavDirectionSwapped()")
code += source[source.index("bool MappedInputManager::isNavDirectionSwapped()"):
               source.index("namespace {", source.index("bool MappedInputManager::mapButton("))]
code += between("bool MappedInputManager::wasReleased(", "bool MappedInputManager::isPressed(")
library = (ROOT / "src/activities/library/LibraryListActivity.cpp").read_text()
code += library[library.index("bool releaseStillComing("):library.index("\n}\n", library.index("bool releaseStillComing(")) + 3]

stub = r"""
#pragma once
#include <cstdint>
struct HalGPIO {
  enum { BTN_BACK, BTN_CONFIRM, BTN_LEFT, BTN_RIGHT, BTN_UP, BTN_DOWN, BTN_POWER };
  uint8_t held = 0, pressed = 0, released = 0;
  bool hasTouch() const { return false; }
  bool wasPressed(uint8_t b) const { return pressed & (1u << b); }
  bool wasReleased(uint8_t b) const { return released & (1u << b); }
  bool isPressed(uint8_t b) const { return held & (1u << b); }
  bool isCapacitivePagePressed(uint8_t) const { return false; }
  bool isPowerButtonPhysicallyPressed() const { return isPressed(BTN_POWER); }
};
"""
harness = r"""
#include <cassert>
#include <cstdint>
namespace BoardConfig {
  bool isOnePage() { return false; }
}
#define private public
#include "MappedInputManager.h"
#undef private
class GfxRenderer {
 public:
  enum Orientation { Portrait, LandscapeClockwise, PortraitInverted, LandscapeCounterClockwise };
  Orientation orientation = Portrait;
  Orientation getOrientation() const { return orientation; }
};
struct CrossPointSettings {
  enum { PORTRAIT, LANDSCAPE_CW, INVERTED, LANDSCAPE_CCW, ORIENTATION_COUNT };
  enum { PREV_NEXT, NEXT_PREV, SIDE_BUTTONS_DISABLED, NEXT_NEXT, PREV_PREV };
  enum { VIBRATION_OFF, VIBRATION_TOUCH_PAGE };
  enum { IGNORE };
  static bool hasPowerDoubleClick() { return false; }
  uint8_t doublePwrBtn = IGNORE, vibration = VIBRATION_OFF, hapticIntensity = 0;
  uint8_t frontButtonBack = 0, frontButtonConfirm = 1, frontButtonLeft = 2, frontButtonRight = 3;
  uint8_t frontButtonFollowOrientation = 0, sideButtonFollowOrientation = 0, sideButtonLayout = PREV_NEXT;
} SETTINGS;
struct HalHaptics {
  static void longPress(bool, int) {}
};
unsigned long heldMs = 0;
unsigned long MappedInputManager::getHeldTime() const { return heldMs; }
bool MappedInputManager::wasBackGesture() const { return false; }
bool MappedInputManager::isPressed(Button b) const { return mapButton(b, &HalGPIO::isPressed); }
bool MappedInputManager::wasPressed(Button b) const { return mapButton(b, &HalGPIO::wasPressed); }
""" + code + r"""
uint8_t bit(int key) { return 1u << key; }
// One poll: the keys down now, and those that went down or came up since the last.
void poll(MappedInputManager& input, HalGPIO& gpio, uint8_t held) {
  gpio.pressed = held & ~gpio.held;
  gpio.released = gpio.held & ~held;
  gpio.held = held;
  input.settleKeyRecords();
}
int main() {
  HalGPIO gpio;
  GfxRenderer renderer;
  MappedInputManager input(gpio, renderer);
  using Button = MappedInputManager::Button;

  // A long press that turns the reader upside down swaps the side keys while
  // the key is still held: under its new role the same hold must not fire
  // again, its release must not act, and the other key's next release must.
  poll(input, gpio, bit(HalGPIO::BTN_UP));
  heldMs = 800;
  assert(input.wasLongPressed(Button::PageBack, 700));
  renderer.orientation = GfxRenderer::PortraitInverted;
  poll(input, gpio, bit(HalGPIO::BTN_UP));
  assert(input.isPressed(Button::PageForward));
  assert(!input.wasLongPressed(Button::PageForward, 700));
  poll(input, gpio, 0);
  assert(!input.wasReleased(Button::PageForward) && !input.wasReleased(Button::PageBack));
  heldMs = 80;
  poll(input, gpio, bit(HalGPIO::BTN_DOWN));
  poll(input, gpio, 0);
  assert(input.wasReleased(Button::PageBack));
  renderer.orientation = GfxRenderer::Portrait;

  // A long-pressed key let go in the same poll as another key goes down: only
  // its own release is hidden; the other key's press still acts.
  heldMs = 0;
  poll(input, gpio, bit(HalGPIO::BTN_CONFIRM));
  heldMs = 500;
  assert(input.wasLongPressed(Button::Confirm, 400));
  poll(input, gpio, bit(HalGPIO::BTN_RIGHT));
  assert(!input.wasReleased(Button::Confirm));
  assert(input.wasPressed(Button::Right));
  poll(input, gpio, 0);
  assert(input.wasReleased(Button::Right));

  // A screen opened by a press that already acted can tell its release will
  // not reach it, and need not swallow it itself; a plain held key's will.
  heldMs = 0;
  poll(input, gpio, bit(HalGPIO::BTN_CONFIRM));
  assert(!input.isReleaseSwallowed(Button::Confirm));
  heldMs = 500;
  assert(input.wasLongPressed(Button::Confirm, 400));
  assert(input.isReleaseSwallowed(Button::Confirm));
  poll(input, gpio, 0);
  assert(!input.isReleaseSwallowed(Button::Confirm));

  // The Library, opened while SELECT is held, locks that release only if it
  // will arrive: a press Home took early (120 ms) already has its release
  // hidden, and a lock for it would eat the user's next SELECT.
  heldMs = 0;
  input.setEarlyPressMs(120);
  poll(input, gpio, bit(HalGPIO::BTN_CONFIRM));
  heldMs = 150;
  assert(input.takePress(Button::Confirm));  // Home opens the Library
  assert(!releaseStillComing(input, Button::Confirm));
  poll(input, gpio, 0);
  input.setEarlyPressMs(0);
  heldMs = 0;
  poll(input, gpio, bit(HalGPIO::BTN_CONFIRM));
  assert(releaseStillComing(input, Button::Confirm));  // held, nothing acted yet
  poll(input, gpio, 0);

  // The hiding lasts one poll: the key's next press and release act.
  heldMs = 80;
  poll(input, gpio, bit(HalGPIO::BTN_CONFIRM));
  assert(!input.wasLongPressed(Button::Confirm, 400));
  poll(input, gpio, 0);
  assert(input.wasReleased(Button::Confirm));
}
"""
with tempfile.TemporaryDirectory() as directory:
    tmp = Path(directory)
    (tmp / "HalGPIO.h").write_text(stub)
    (tmp / "roles.cpp").write_text(harness)
    subprocess.run(["c++", "-std=c++20", "-Wall", "-Wextra", "-Werror", "-I" + directory, "-I" + str(ROOT / "src"),
                    "-I" + str(ROOT / "freeink-sdk/libs/ui/FreeInkUI/include"), str(tmp / "roles.cpp"), "-o",
                    str(tmp / "roles")], check=True)
    subprocess.run([str(tmp / "roles")], check=True)
print("Passed: long presses and swallowed releases follow the physical key")
