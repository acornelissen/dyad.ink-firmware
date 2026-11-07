#include "ColdRefresh.h"

#if FREEINK_DEVICE_DYADINK

#include <Arduino.h>
#include <HalClock.h>
#include <HalDisplay.h>
#include <Logging.h>

#include "ColdRefreshPolicy.h"
#include "activities/RenderLock.h"

extern HalDisplay display;
extern HalDisplay displayB;

namespace cold_refresh {

namespace {
constexpr unsigned long POLL_MS = 60UL * 1000;
unsigned long lastPoll = 0;
bool polled = false;
bool cold = false;  // as the panels start: the shortcut
int8_t lastCelsius = 0;
bool haveReading = false;
}  // namespace

void poll() {
  if (polled && millis() - lastPoll < POLL_MS) return;
  // The flag is read as a refresh starts: change it only between renders.
  RenderLock lock(RenderLock::Mode::Try);
  if (!lock.ownsLock()) return;
  polled = true;
  lastPoll = millis();
  int8_t celsius = 0;
  if (!halClock.readTemperature(celsius)) return;  // no reading: keep what is set
  lastCelsius = celsius;
  haveReading = true;
  const bool next = nextCold(cold, celsius);
  if (next == cold) return;
  cold = next;
  display.setColdRefresh(cold);
  displayB.setColdRefresh(cold);
  LOG_INF("COLD", "%d C: fast page turns %s", celsius, cold ? "load the temperature" : "take the shortcut");
}

bool last(int8_t& celsius, bool& isCold) {
  celsius = lastCelsius;
  isCold = cold;
  return haveReading;
}

}  // namespace cold_refresh

#endif
