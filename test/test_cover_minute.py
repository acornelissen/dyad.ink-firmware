"""Run the cover minute reader with the HAL's real time cache and a simulated RTC."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
hal = (root / 'lib/hal/HalClock.cpp').read_text()
cover = (root / 'src/dyadink/CoverClock.cpp').read_text()
header = (root / 'lib/hal/HalClock.h').read_text()
source = r"""
#include <cassert>
#include <ctime>
#include <cstdint>
#include "dyadink/UlpMinute.h"
unsigned long ms = 15000;
unsigned long millis() { return ms; }
uint32_t ulp_tick_count = 7;
bool running = true, fail = false, pulse = false;
int failures = 0;
time_t rtc = 86399;
int reads = 0;
struct Rtc {
  using DateTime = time_t;
  bool now(time_t& out) {
    ++reads;
    if (failures) { --failures; return false; }
    out = rtc;
    if (pulse) { ++ulp_tick_count; ++rtc; pulse = false; }
    return !fail;
  }
  bool oneHzClockOut() const { return true; }
  bool setMinuteUpdate(bool) { return true; }
  bool setClockOutput(bool) { return true; }
};
time_t epochFromUtc(time_t dt) { return dt; }
""" + header[header.index('class HalClock {'):].replace('class HalClock {','struct HalClock {') + """
HalClock halClock;
""" + hal[hal.index('bool HalClock::cachedUtc'):hal.index('bool HalClock::formatTime')] + """
void delay(int) {}
uint32_t ulp_minute_of_day = 655, ulp_time_known = 1;
constexpr uint16_t CLOCK_MINUTE_UNKNOWN = 65535;
""" + cover[cover.index('ulp_minute::Anchor anchor;'):cover.index('void panelSelectHold(')] + r"""
int main() {
  halClock._available = true;
  failures = 2;
  assert(minuteToShow() == CLOCK_MINUTE_UNKNOWN && reads == 2 && timeRead == 0);
  assert(minuteToShow() == CLOCK_MINUTE_UNKNOWN && reads == 2);
  ms += 10001;
  failures = 1;
  assert(minuteToShow() == 1439 && reads == 4);
  anchor = {};
  tm t{};
  assert(halClock.localTime(t));
  ++rtc;
  ++ms;
  ++ulp_tick_count;
  uint16_t minute = 0;
  assert(localMinute(minute) && minute == 0 && anchor.minute == 0);
  int before = reads;
  assert(localMinute(minute) && reads == before);
  rtc = 119;
  ++ulp_tick_count;
  pulse = true;
  assert(localMinute(minute) && minute == 2 && anchor.ticks == ulp_tick_count);
  assert(ulp_minute::carried(anchor, ulp_tick_count + 1) == 3);
  ++ulp_tick_count;
  fail = true;
  assert(localMinute(minute) && minute == 3 && anchor.minute == 2);
  before = reads;
  assert(localMinute(minute) && minute == 3 && reads == before);
  fail = false;
  ms += 10001;
  rtc = 240;
  assert(localMinute(minute) && minute == 4);
}
"""
with tempfile.TemporaryDirectory() as temp:
    binary = Path(temp) / 'minute'
    subprocess.run(['c++', '-std=c++20', '-I', root / 'src', '-x', 'c++', '-', '-o', binary],
                   input=source, text=True, check=True)
    subprocess.run([binary], check=True, env={'TZ': 'UTC0'})
