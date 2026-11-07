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
int8_t forced = -1;  // bench: -1 follow the temperature
}  // namespace

void poll() {
  if (polled && millis() - lastPoll < POLL_MS) return;
  // The flag is read as a refresh starts: change it only between renders.
  RenderLock lock(RenderLock::Mode::Try);
  if (!lock.ownsLock()) return;
  polled = true;
  lastPoll = millis();
  int8_t celsius = 0;
  const bool reading = halClock.readTemperature(celsius);
  if (reading) {
    lastCelsius = celsius;
    haveReading = true;
  }
  bool next = cold;
  if (forced >= 0) {
    next = forced == 1;
  } else if (reading) {
    next = nextCold(cold, celsius);
  }  // no reading: keep what is set
  if (next == cold) return;
  cold = next;
  display.setColdRefresh(cold);
  displayB.setColdRefresh(cold);
  LOG_INF("COLD", "%d C: fast page turns %s", celsius, cold ? "load the temperature" : "take the shortcut");
}

#if DYADINK_BENCH
void force(const int8_t mode) {
  forced = mode;
  polled = false;  // apply at the next loop
}
#endif

bool last(int8_t& celsius, bool& isCold) {
  celsius = lastCelsius;
  isCold = cold;
  return haveReading;
}

}  // namespace cold_refresh

#endif
