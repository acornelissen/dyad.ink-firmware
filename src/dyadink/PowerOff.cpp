#include "PowerOff.h"

#include "BenchCommands.h"

#if FREEINK_DEVICE_DYADINK

#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalDisplay.h>
#include <HalFrontlight.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <SPI.h>
#include <esp_system.h>

#include <optional>

#include "BatteryPolicy.h"
#include "CoverClock.h"
#include "CoverDisplay.h"
#include "CrossPointState.h"
#include "DualPanel.h"
#include "activities/ActivityManager.h"
#include "activities/RenderLock.h"
#include "components/UITheme.h"

extern GfxRenderer renderer;

namespace dyadink_power {
namespace {
constexpr unsigned long CHECK_MS = 30000;
battery_policy::State state;
unsigned long lastCheckMs = 0;
bool sleepRequested = false;

battery_policy::Reading read() {
  const auto s = powerManager.readBatteryStatus();
  return {s.percentageKnown, s.percentage, s.millivoltsKnown, s.millivolts, s.externalPowerKnown && s.externalPower};
}
}  // namespace

void shutdown(const bool panelsAwake) {
  LOG_INF("PWR", "Battery empty: switching off");
  bench::noteSleep("battery empty");
  // Held to the end once the panels are up (dip-7cg.35): a render waiting on
  // the lock would otherwise drive them after their deep sleep. A timer wake
  // has no render task to hold off.
  std::optional<RenderLock> lock;
  if (panelsAwake) {
    Frontlight.setOn(false);  // the largest load, off before the work below
    // Leave the screen as a lid sleep does (Quick Resume), so the reader saves
    // its session, place and cover texts, and the next boot reopens the book.
    // The page stays on the glass under the popup. Without a card there is
    // nothing to save.
    if (Storage.ready()) {
      APP_STATE.lastSleepFromReader = activityManager.isReaderActivity();
      activityManager.prepareForSleep();
      activityManager.goToSleep(false, /*keepFrame=*/true);
      APP_STATE.saveToFile();
    }
    lock.emplace();
    GUI.drawPopup(renderer, tr(STR_BATTERY_EMPTY));  // stays on the glass
    display.deepSleep();
    dual_panel::deepSleep();
  } else {
    // A timer wake brought up nothing: the cover display's sequence needs its bus.
    halClock.begin();
    SPI.begin(BoardConfig::ACTIVE.display.sclk, -1, BoardConfig::ACTIVE.display.mosi, -1);
    coverDisplay.begin(halClock.oneHzClockOut());
  }
  coverDisplay.powerOff();
  cover_display::forgetRefresh();  // dip-q1f.39: no slot wake for a display that is off
  halClock.setClockOutput(false);  // EXTCOMIN low with the other inputs
  delayMicroseconds(50);           // T6: >= 30 us before 5 V goes
  Storage.prepareForDeepSleep();
  if (!powerManager.enterShipMode()) LOG_ERR("PWR", "Charger did not enter shutdown mode");
  delay(1000);  // SYS drops here
  // Still running: a charger came in (SYS stays up on VIN), or the charger
  // refused shutdown mode. The cover display is off and its CLKOUT stopped, so
  // nothing may draw on it: no ULP, and no hand-back to one (dip-7cg.37).
  cover_clock::stop();
  // With the ULP stopped, the hand-back holds the display's inputs low and
  // arms the hourly wake, which checks the battery and tries again.
  powerManager.setBeforeDeepSleep(cover_clock::handBack);
  const auto status = powerManager.readBatteryStatus();
  if (status.externalPowerKnown && status.externalPower) {
    LOG_INF("PWR", "Charger connected while switching off: restarting");
    esp_restart();  // a normal boot on the charger sets the cover display up afresh
  }
  // So does a lid, key or charger wake.
  powerManager.startDeepSleep(gpio);
}

void sleepWithoutCard() {
  LOG_INF("PWR", "No card: sleeping");
  bench::noteSleep("no card");
  HalPowerManager::Lock powerLock;  // full speed for the sleep's own work
  RenderLock lock;                  // held to the sleep, as in shutdown()
  display.deepSleep();
  dual_panel::deepSleep();
  Storage.prepareForDeepSleep();
  // The settings never loaded, so the cover clock was not begun: setup()'s
  // handBack hands the cover display back to the ULP as an early wake does.
  powerManager.startDeepSleep(gpio);
}

void loop() {
  const unsigned long now = millis();
  if (lastCheckMs != 0 && now - lastCheckMs < CHECK_MS) return;
  lastCheckMs = now == 0 ? 1 : now;
  switch (battery_policy::assess(state, read())) {
    case battery_policy::Action::Warn: {
      LOG_INF("PWR", "Battery low");
      RenderLock lock;
      GUI.drawPopup(renderer, tr(STR_BATTERY_LOW));
      break;
    }
    case battery_policy::Action::Shutdown:
      shutdown(true);
      break;
    case battery_policy::Action::Unknown: {
      LOG_ERR("PWR", "Battery gauge unreadable");
      RenderLock lock;
      GUI.drawPopup(renderer, tr(STR_BATTERY_UNKNOWN));
      break;
    }
    case battery_policy::Action::None:
      break;
  }
}

void checkAtWake() {
  // Two readings in a row, as awake, but a second apart at idle load. A healthy
  // or unreadable gauge costs one read and no wait.
  battery_policy::State s;
  s.warned = true;  // the warnings are the awake loop's
  battery_policy::assess(s, read());
  if (s.lowReadings == 0) return;
  delay(1000);
  if (battery_policy::assess(s, read()) == battery_policy::Action::Shutdown) shutdown(false);
}

void requestSleep() { sleepRequested = true; }

bool takeSleepRequest() {
  const bool requested = sleepRequested;
  sleepRequested = false;
  return requested;
}

}  // namespace dyadink_power

#endif
