#include "HalLid.h"

#include <BoardConfig.h>
#include <PowerManager.h>

#include "LidWake.h"

HalLid halLid;  // Singleton instance

namespace {
int8_t lidPin() { return BoardConfig::ACTIVE.input.lidSensor; }

// The lid's state when the board last went to sleep; survives deep sleep.
RTC_DATA_ATTR bool closedAtSleep = false;
// noteSleep() ran since this boot.
bool sleepNoted = false;
}  // namespace

void HalLid::begin() const {
  // A push-pull sensor needs no pull; an open-drain one has its pull-up on the board.
  if (present()) pinMode(lidPin(), INPUT);
}

bool HalLid::present() const { return lidPin() >= 0; }

bool HalLid::isClosed() const {
  if (!present()) return false;
  return digitalRead(lidPin()) == (BoardConfig::ACTIVE.input.lidClosedHigh ? HIGH : LOW);
}

void HalLid::noteSleep() const {
  if (!present()) return;
  closedAtSleep = isClosed();
  sleepNoted = true;
}

void HalLid::armWake() const {
  if (!present()) return;
  // Wake on the closed level while open, on the open level while closed. The
  // sleep pull goes to the level the sensor already drives, so it draws nothing.
  // dyad.ink's keys join while the lid is open (spec INP-02); their sleep
  // pull-up is their idle level too.
  const auto& in = BoardConfig::ACTIVE.input;
  const int8_t keys[] = {in.back, in.confirm, in.left, in.right, in.up, in.down};
  constexpr int KEY_COUNT = sizeof(keys) / sizeof(keys[0]);
  const int keyCount = BoardConfig::isDyadink() ? KEY_COUNT : 0;
  bool held[KEY_COUNT] = {};
  for (int i = 0; i < keyCount; ++i) held[i] = keys[i] >= 0 && digitalRead(keys[i]) == LOW;
  if (!sleepNoted) closedAtSleep = isClosed();
  const auto a = lid_wake::arming(lidPin(), in.lidClosedHigh, closedAtSleep, keys, held, keyCount);
  freeink::PowerManager::armWakeOnPins(a.mask, a.wakeLow);
}

bool HalLid::changedSinceSleep() const { return present() && isClosed() != closedAtSleep; }
