#include "FrontlightWarmth.h"

#if FREEINK_DEVICE_DYADINK

#include <Arduino.h>
#include <HalClock.h>
#include <HalFrontlight.h>
#include <TrustedTime.h>
#include <esp_attr.h>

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

// A warmth chosen by hand holds until this time (trusted epoch seconds).
constexpr uint32_t HELD_MAGIC = 0x57524D48;  // "WRMH"
RTC_NOINIT_ATTR uint32_t heldMagic;
RTC_NOINIT_ATTR int64_t heldUntil;

bool heldByHand() {
  if (heldMagic != HELD_MAGIC) return false;
  const int64_t t = trustedtime::trustedNow();
  if (t > 0 && t < heldUntil) return true;
  heldMagic = 0;  // over, or no clock to say it is not
  return false;
}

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
  if (!SETTINGS.eveningWarmth || heldByHand()) return base;
  return evening_warmth::effective(base, minuteOfDay());
}

void chosenByHand() {
  const int minutes = evening_warmth::minutesHeld(minuteOfDay());
  const int64_t t = trustedtime::trustedNow();
  if (minutes <= 0 || t <= 0) return;
  heldUntil = t + static_cast<int64_t>(minutes) * 60;
  heldMagic = HELD_MAGIC;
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
