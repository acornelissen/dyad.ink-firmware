#include "HalLid.h"

#include <BoardConfig.h>
#include <PowerManager.h>

HalLid halLid;  // Singleton instance

namespace {
int8_t lidPin() { return BoardConfig::ACTIVE.input.lidSensor; }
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

void HalLid::armWake() const {
  if (!present()) return;
  // Wake on the closed level while open, on the open level while closed. The
  // sleep pull goes to the level the sensor already drives, so it draws nothing.
  const bool closedHigh = BoardConfig::ACTIVE.input.lidClosedHigh;
  const bool wakeHigh = isClosed() ? !closedHigh : closedHigh;
  freeink::PowerManager::armWakeOnPins(1ULL << lidPin(), /*wakeLow=*/!wakeHigh);
}
