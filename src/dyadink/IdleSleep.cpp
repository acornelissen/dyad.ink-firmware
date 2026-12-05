#include "IdleSleep.h"

#if FREEINK_DEVICE_DYADINK

#include <Arduino.h>
#include <BatteryMonitor.h>
#include <BoardConfig.h>
#include <HalGPIO.h>
#include <Logging.h>
#include <driver/gpio.h>
#include <esp_attr.h>
#include <esp_sleep.h>
#include <esp_timer.h>
#include <soc/gpio_periph.h>
#include <soc/io_mux_reg.h>
#include <soc/rtc_cntl_reg.h>

namespace idle_sleep {
namespace {
constexpr uint32_t STATS_MAGIC = 0x4C534C51;  // "LSLQ"
// The RTC's INT pin, also named in cover_clock (CoverClock.cpp).
constexpr gpio_num_t RTC_INT = GPIO_NUM_8;
RTC_NOINIT_ATTR uint32_t statsMagic;
RTC_NOINIT_ATTR Stats counters;
uint32_t usbUntilMs = 0;  // bench: light sleep allowed on USB until then
bool usbAllowed = false;
bool retention = false;

constexpr int KEY_COUNT = 6;

void keyPins(int8_t (&keys)[KEY_COUNT]) {
  const auto& in = BoardConfig::ACTIVE.input;
  const int8_t pins[KEY_COUNT] = {in.back, in.confirm, in.left, in.right, in.up, in.down};
  for (int i = 0; i < KEY_COUNT; ++i) keys[i] = pins[i];
}

bool anyKeyDown(const int8_t (&keys)[KEY_COUNT]) {
  for (const int8_t pin : keys) {
    if (pin >= 0 && gpio_get_level(static_cast<gpio_num_t>(pin)) == 0) return true;  // active low
  }
  return false;
}

// The same six keys as the input poll last committed them.
static_assert(HalGPIO::BTN_DOWN - HalGPIO::BTN_BACK + 1 == KEY_COUNT, "the six keys are contiguous indices");
bool anyKeyDebouncedDown() {
  for (uint8_t button = HalGPIO::BTN_BACK; button <= HalGPIO::BTN_DOWN; ++button) {
    if (gpio.isPressed(button)) return true;
  }
  return false;
}

// SSD1677 BUSY is high while a refresh runs.
bool panelBusy() {
  for (const int8_t pin : {BoardConfig::ACTIVE.display.busy, BoardConfig::ACTIVE.displayB.busy}) {
    if (pin >= 0 && gpio_get_level(static_cast<gpio_num_t>(pin)) == 1) return true;
  }
  return false;
}

// Only a pin whose input is enabled reads its pad; otherwise it reads low, which
// is not a pulse. Reads the level without configuring the pin.
bool rtcPulseLow() {
  if (!REG_GET_BIT(GPIO_PIN_MUX_REG[RTC_INT], FUN_IE)) return false;
  return gpio_get_level(RTC_INT) == 0;
}

void arm(const int8_t pin, const gpio_int_type_t level) {
  if (pin >= 0) gpio_wakeup_enable(static_cast<gpio_num_t>(pin), level);
}

void disarm(const int8_t pin) {
  if (pin < 0) return;
  gpio_wakeup_disable(static_cast<gpio_num_t>(pin));
  // gpio_wakeup_disable keeps the level type; with the GPIO ISR service up (the
  // panels' BUSY) a later pinMode() could enable it and storm, as on the Picco.
  gpio_set_intr_type(static_cast<gpio_num_t>(pin), GPIO_INTR_DISABLE);
}
}  // namespace

void begin() {
#if ESP_SLEEP_POWER_DOWN_CPU
  // With CONFIG_PM_ENABLE off nothing else allocates it, and without it
  // cpu_domain_pd_allowed() is false (IDF sleep_cpu.c). CPU registers (8.6 KB)
  // and the cache tags (4.5 KB), internal DMA-capable RAM, kept for good.
  const esp_err_t err = esp_sleep_cpu_retention_init();
#else
  const esp_err_t err = ESP_ERR_NOT_SUPPORTED;  // CONFIG_PM_POWER_DOWN_CPU_IN_LIGHT_SLEEP is off
#endif
  retention = err == ESP_OK;
  if (retention) {
    LOG_INF("SLP", "Light sleep powers the CPU down");
  } else if (err == ESP_ERR_NO_MEM) {
    LOG_ERR("SLP", "No memory for CPU retention: light sleep keeps the CPU powered");
  } else {
    LOG_ERR("SLP", "CPU retention not set up (%d): light sleep keeps the CPU powered", static_cast<int>(err));
  }
}

bool cpuRetention() { return retention; }

bool lastSleepCpuOff() { return REG_GET_BIT(RTC_CNTL_DIG_PWC_REG, RTC_CNTL_CPU_TOP_PD_EN) != 0; }

bool sleep(const uint32_t dueInMs) {
  const uint64_t timer = timerUs(dueInMs);
  if (timer == 0) return false;
  int8_t keys[KEY_COUNT];
  keyPins(keys);
  // A press in progress must reach the poll twice; a refresh must finish so its
  // completion is seen on time.
  if (statsMagic != STATS_MAGIC) resetStats();
  // USB-Serial-JTAG stops in light sleep and the host loses the port. Only a
  // charger that answers and reports no VIN counts as battery: a failed read
  // must not, as HalGPIO's charging fallback reads "no USB" once charged.
  static const BatteryMonitor battery;
  Gate gate{};
  gate.usbPresent = battery.isExternalPowerPresent(&gate.usbKnown);
  gate.usbAllowed = allowedOnUsb();
  gate.keyDown = anyKeyDown(keys);
  gate.keyDebouncedDown = anyKeyDebouncedDown();
  gate.keyDebouncing = gpio.isDebouncePending();
  gate.panelBusy = panelBusy();
  gate.rtcPulseLow = rtcPulseLow();
  switch (refusal(gate)) {
    case Refusal::None:
      break;
    case Refusal::Usb:
      counters.usbRefusals++;
      return false;
    case Refusal::Key:
      counters.keyRefusals++;
      return false;
    case Refusal::Busy:
      counters.busyRefusals++;
      return false;
    case Refusal::RtcPulse:
      counters.rtcRefusals++;
      return false;
  }

  const int8_t lid = BoardConfig::ACTIVE.input.lidSensor;
  const int lidBefore = lid >= 0 ? gpio_get_level(static_cast<gpio_num_t>(lid)) : -1;

  for (const int8_t pin : keys) arm(pin, GPIO_INTR_LOW_LEVEL);
  // The lid wakes on the level it is not at: closing sleeps the board (FW-08).
  if (lid >= 0) arm(lid, lidBefore ? GPIO_INTR_LOW_LEVEL : GPIO_INTR_HIGH_LEVEL);
  // RTC_INT keeps the low-level wake the cover clock gave it for its ULP, so
  // its minute pulse wakes this sleep too; it is left as it is.
  esp_sleep_enable_gpio_wakeup();
  esp_sleep_enable_timer_wakeup(timer);

  const int64_t start = esp_timer_get_time();
  const esp_err_t slept = esp_light_sleep_start();
  const int64_t elapsed = esp_timer_get_time() - start;
  const esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();

  for (const int8_t pin : keys) disarm(pin);
  disarm(lid);
  // Only the two sources this armed: deep sleep arms its own at the time.
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER);

  if (slept != ESP_OK) return false;
  counters.sleeps++;
  counters.sleptMs += static_cast<uint32_t>(elapsed / 1000);
  if (cause == ESP_SLEEP_WAKEUP_TIMER) {
    counters.timerWakes++;
  } else if (anyKeyDown(keys)) {
    counters.keyWakes++;
  } else if (lid >= 0 && gpio_get_level(static_cast<gpio_num_t>(lid)) != lidBefore) {
    counters.lidWakes++;
  } else {
    counters.otherWakes++;
  }
  return true;
}

const Stats& stats() {
  if (statsMagic != STATS_MAGIC) resetStats();
  return counters;
}

void resetStats() {
  counters = {};
  statsMagic = STATS_MAGIC;
}

void allowOnUsb(const uint32_t seconds) {
  usbAllowed = seconds > 0;
  usbUntilMs = millis() + seconds * 1000;
}

bool allowedOnUsb() {
  if (usbAllowed && static_cast<int32_t>(millis() - usbUntilMs) >= 0) usbAllowed = false;
  return usbAllowed;
}

}  // namespace idle_sleep

#endif
