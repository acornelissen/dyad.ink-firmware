#include "FrontlightWarmth.h"

#if FREEINK_DEVICE_DIPTYNCH

#include <Arduino.h>
#include <HalClock.h>
#include <HalFrontlight.h>
#include <TrustedTime.h>

#include <ctime>

#include "CrossPointSettings.h"
#include "EveningWarmth.h"

namespace frontlight_warmth {
namespace {
// With HalClock's 10 s cache, the light follows a minute within 30 s.
constexpr unsigned long CHECK_MS = 20000;
bool heldByPanel = false;
int lastTarget = -1;
unsigned long lastCheck = 0;
bool wasOn = false;  // the light may show a shifted warmth

// Turned off: the reader's own warmth, at once rather than at the next
// check, so nothing (the quick panel above all) reads a shifted light.
void restoreIfTurnedOff() {
  if (SETTINGS.eveningWarmth || !wasOn) return;
  wasOn = false;
  lastTarget = SETTINGS.frontlightWarmth;
  if (Frontlight.present() && Frontlight.hasColorTemperature()) Frontlight.setWarmth(SETTINGS.frontlightWarmth);
}

// The cover clock's time (the RTC, local), once the clock is trusted.
int minuteOfDay() {
  tm local{};
  if (trustedtime::trustedNow() <= 0 || !halClock.localTime(local)) return evening_warmth::NO_TIME;
  return local.tm_hour * 60 + local.tm_min;
}
}  // namespace

uint8_t now(const uint8_t base) {
  if (!SETTINGS.eveningWarmth) return base;
  return evening_warmth::effective(base, minuteOfDay());
}

void loop() {
  if (heldByPanel) return;
  restoreIfTurnedOff();
  // Off, the light is left as it always was.
  if (!SETTINGS.eveningWarmth) return;
  if (lastCheck != 0 && millis() - lastCheck < CHECK_MS) return;
  lastCheck = millis() | 1;
  wasOn = true;
  if (!Frontlight.present() || !Frontlight.hasColorTemperature()) return;
  const int target = now(SETTINGS.frontlightWarmth);
  if (target == lastTarget) return;
  lastTarget = target;
  Frontlight.setWarmth(static_cast<uint8_t>(target));
}

void panelOpen(const bool open) {
  if (open) restoreIfTurnedOff();  // before the panel reads the light
  heldByPanel = open;
  if (open) return;
  lastTarget = -1;  // apply afresh from the saved warmth, at once
  lastCheck = 0;
}

}  // namespace frontlight_warmth

#endif
