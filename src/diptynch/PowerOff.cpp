#include "PowerOff.h"

#if FREEINK_DEVICE_DIPTYNCH

#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalDisplay.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <SPI.h>

#include "BatteryPolicy.h"
#include "CoverDisplay.h"
#include "DualPanel.h"
#include "activities/RenderLock.h"
#include "components/UITheme.h"

extern GfxRenderer renderer;

namespace diptynch_power {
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
  if (panelsAwake) {
    {
      RenderLock lock;
      GUI.drawPopup(renderer, tr(STR_BATTERY_EMPTY));  // stays on the glass
    }
    display.deepSleep();
    dual_panel::deepSleep();
  } else {
    // A timer wake brought up nothing: the cover display's sequence needs its bus.
    halClock.begin();
    SPI.begin(BoardConfig::ACTIVE.display.sclk, -1, BoardConfig::ACTIVE.display.mosi, -1);
    coverDisplay.begin(halClock.oneHzClockOut());
  }
  coverDisplay.powerOff();
  halClock.setClockOutput(false);  // EXTCOMIN low with the other inputs
  delayMicroseconds(50);           // T6: >= 30 us before 5 V goes
  Storage.prepareForDeepSleep();
  if (!powerManager.enterShipMode()) LOG_ERR("PWR", "Charger did not enter shutdown mode");
  delay(1000);  // SYS drops here; still running means a charger is connected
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
    case battery_policy::Action::None:
      break;
  }
}

void checkOnTimerWake() {
  // Two readings in a row, as awake, half a second apart.
  battery_policy::State s;
  s.warned = true;
  battery_policy::assess(s, read());
  delay(500);
  if (battery_policy::assess(s, read()) == battery_policy::Action::Shutdown) shutdown(false);
}

void requestSleep() { sleepRequested = true; }

bool takeSleepRequest() {
  const bool requested = sleepRequested;
  sleepRequested = false;
  return requested;
}

}  // namespace diptynch_power

#endif
