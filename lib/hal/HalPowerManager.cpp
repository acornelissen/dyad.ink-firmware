#include "HalPowerManager.h"

#include <BoardConfig.h>
#include <Logging.h>
#include <PowerManager.h>
#include <WiFi.h>
#include <esp_sleep.h>
#include <soc/soc_caps.h>

#include <cassert>

#include "HalGPIO.h"
#include "HalLid.h"

#if FREEINK_DEVICE_EEGO_A4 || FREEINK_DEVICE_PICCO
#include <HalFrontlight.h>
#endif

#if FREEINK_DEVICE_PICCO
#include <driver/gpio.h>
#endif

#if FREEINK_DEVICE_PAPERMONO
#include <M5Pm1.h>
#endif

HalPowerManager powerManager;  // Singleton instance

// GPIO13 controls the X4 battery latch and the X3 SD power rail on the C3
// Xteink boards. Other boards use it for unrelated signals, including the
// X4 Pro display chip select.
static constexpr gpio_num_t XTEINK_C3_GPIO13 = GPIO_NUM_13;

void HalPowerManager::begin() {
  if (BoardConfig::ACTIVE.batteryAdc >= 0) {
    pinMode(BoardConfig::ACTIVE.batteryAdc, INPUT);
  }
  // Board charger setup (Picco SGM41562: stock charge voltage and limits;
  // dyad.ink BQ25180: watchdog off, charge, OCP, UVLO and SYS limits); a no-op
  // on boards without a configurable charger.
  if (BatteryMonitor::configureCharger()) {
    LOG_INF("PWR", "Charger configured");
  } else if (BoardConfig::isDyadink()) {
    LOG_ERR("PWR", "BQ25180 boot limits not applied");
  }
  // Board gauge setup (MAX17048: reset threshold for a captive cell); a no-op
  // on other gauges.
  if (BatteryMonitor::configureGauge()) {
    LOG_INF("PWR", "Gauge configured");
  } else if (BoardConfig::isDyadink()) {
    LOG_ERR("PWR", "MAX17048 reset threshold not set");
  }
  // A gauge alert latched before boot (MAX17048: low SOC fires from power-up)
  // would hold its shared interrupt line low; a no-op on other gauges.
  BatteryMonitor::clearGaugeAlert();
  serviceChargeWindow();
  normalFreq = getCpuFrequencyMhz();
  modeMutex = xSemaphoreCreateMutex();
  assert(modeMutex != nullptr);
}

uint64_t HalPowerManager::chargerTimerCapUs = 0;

namespace {
// Timer backstop while the charge window needs watching in deep sleep: the
// charger's /INT is a 128 us pulse, and PWR_INT can be held low by a latched
// gauge alert, when it cannot be armed at all.
constexpr uint64_t CHARGE_WINDOW_SLEEP_US = 15ULL * 60 * 1000 * 1000;

[[maybe_unused]] uint64_t chargeWindowSleepUs() {
  const uint64_t cap = HalPowerManager::chargerTimerCapUs;
  return cap > 0 && cap < CHARGE_WINDOW_SLEEP_US ? cap : CHARGE_WINDOW_SLEEP_US;
}

void applyChargeWindowLogged() {
  bool allowed = false;
  uint8_t stat0 = 0, stat1 = 0;
  if (BatteryMonitor::applyChargeWindow(&allowed, &stat0, &stat1)) {
    LOG_DBG("PWR", "Charge window: charging %s (STAT0 %02X STAT1 %02X)", allowed ? "allowed" : "off", stat0, stat1);
    // dip-7cg.44: SAFETY_TMR_FAULT_FLAG clears on this read; say so while it can.
    if (BoardConfig::isDyadink() && (stat1 & 0x04) != 0)
      LOG_ERR("PWR", "Charger safety timer expired: charging stopped");
  } else if (BoardConfig::isDyadink()) {
    LOG_ERR("PWR", "Charge window not applied");
  }
}

// Arms the charger interrupt (ext0, LOW) and the timer backstop: while VIN is
// present, while PWR_INT cannot be armed, and once after an interrupt wake, in
// case VIN_PGOOD was not yet set when a plug-in woke the board. Applies the
// window first so sleep starts from a checked state.
void armChargerWake() {
#if SOC_PM_SUPPORT_EXT0_WAKEUP
  const int8_t pin = BoardConfig::ACTIVE.power.powerInt;
  if (pin < 0) return;
  applyChargeWindowLogged();
  bool known = false;
  const bool vin = BatteryMonitor().isExternalPowerPresent(&known) && known;
  BatteryMonitor::clearGaugeAlert();  // a latched ALRT shares the line
  pinMode(pin, INPUT);                // open-drain with a board pull-up
  const bool idleHigh = digitalRead(pin) == HIGH;
  if (idleHigh) {
    esp_sleep_enable_ext0_wakeup(static_cast<gpio_num_t>(pin), 0);
  } else {
    LOG_ERR("PWR", "PWR_INT held low, sleeping on the timer only");
  }
  const bool wokeOnInt =
      esp_reset_reason() == ESP_RST_DEEPSLEEP && esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0;
  if (vin || !idleHigh || wokeOnInt) esp_sleep_enable_timer_wakeup(chargeWindowSleepUs());
#endif  // the C3 boards have no ext0 and no charger interrupt line
}
}  // namespace

void HalPowerManager::serviceChargeWindow() {
  if (BoardConfig::ACTIVE.power.powerInt < 0) return;
  const unsigned long now = millis();
  if (_chargeWindowLastMs != 0 && now - _chargeWindowLastMs < CHARGE_WINDOW_MS) return;
  _chargeWindowLastMs = now == 0 ? 1 : now;
  applyChargeWindowLogged();
}

bool HalPowerManager::wokeForCharger() const {
  if (BoardConfig::ACTIVE.power.powerInt < 0 || esp_reset_reason() != ESP_RST_DEEPSLEEP) return false;
#if SOC_PM_SUPPORT_EXT0_WAKEUP
  const auto cause = esp_sleep_get_wakeup_cause();
  return cause == ESP_SLEEP_WAKEUP_EXT0 || cause == ESP_SLEEP_WAKEUP_TIMER;
#else
  return false;
#endif
}

void HalPowerManager::setPowerSaving(bool enabled) {
  if (normalFreq <= 0) {
    return;  // invalid state
  }

  auto wifiMode = WiFi.getMode();
  if (wifiMode != WIFI_MODE_NULL) {
    // Wifi is active, force disabling power saving
    enabled = false;
  }

  // Held across the check and the switch: a Lock taken in between would find full speed, do
  // nothing, and then run at LOW_POWER_FREQ until the next key press.
  xSemaphoreTake(modeMutex, portMAX_DELAY);
  const LockMode mode = currentLockMode;

  if (mode == None && enabled && !isLowPower) {
    LOG_DBG("PWR", "Going to low-power mode");
    if (!setCpuFrequencyMhz(LOW_POWER_FREQ)) {
      LOG_DBG("PWR", "Failed to set CPU frequency = %d MHz", LOW_POWER_FREQ);
      xSemaphoreGive(modeMutex);
      return;
    }
    isLowPower = true;

  } else if ((!enabled || mode != None) && isLowPower) {
    LOG_DBG("PWR", "Restoring normal CPU frequency");
    if (!setCpuFrequencyMhz(normalFreq)) {
      LOG_DBG("PWR", "Failed to set CPU frequency = %d MHz", normalFreq);
      xSemaphoreGive(modeMutex);
      return;
    }
    isLowPower = false;
  }

  // Otherwise, no change needed
  xSemaphoreGive(modeMutex);
}

void HalPowerManager::busyWaitBegin() {
  if (normalFreq <= 0 || !modeMutex) return;
  xSemaphoreTake(modeMutex, portMAX_DELAY);
  if (busyWaits++ == 0 && !isLowPower && setCpuFrequencyMhz(LOW_POWER_FREQ)) busyLowered = true;
  xSemaphoreGive(modeMutex);
}

void HalPowerManager::busyWaitEnd() {
  if (normalFreq <= 0 || !modeMutex) return;
  xSemaphoreTake(modeMutex, portMAX_DELAY);
  if (busyWaits > 0 && --busyWaits == 0 && busyLowered) {
    // Idle power saving may have begun meanwhile: then the clock stays low.
    if (!isLowPower) setCpuFrequencyMhz(normalFreq);
    busyLowered = false;
  }
  xSemaphoreGive(modeMutex);
}

void HalPowerManager::startDeepSleep(HalGPIO& gpio, const bool wakeOnHeldButton) const {
  if (beforeDeepSleep) beforeDeepSleep();
#if FREEINK_DEVICE_EEGO_A4 || FREEINK_DEVICE_PICCO
  // The frontlight driver and touch share I2C; turn the light off before touch
  // releases the bus. On Picco this also puts the TMA525C to sleep.
  Frontlight.setOn(false);
  gpio.prepareForDeepSleep();
#endif
#ifdef ENABLE_SERIAL_LOG
  // Tear down HWCDC so the host sees a clean disconnect and the peripheral
  // doesn't hold power domains that interfere with USB-powered GPIO wake.
  // logSerial is the raw HWCDC reference; Serial is the MySerialImpl proxy
  // (which doesn't expose end()).
  logSerial.end();
#endif

#if !SOC_PM_SUPPORT_EXT1_WAKEUP
  if (gpio.isXteinkDevice()) {
    // GPIO13 gates the battery MOSFET on both Xteink C3 boards; driving it low
    // is the battery power-off (the SDK wake source still handles USB power).
    // Release any surviving pad hold first: hold_en survives deep sleep via
    // the SDK's deepSleep() (esp_sleep_config_gpio_isolate +
    // gpio_deep_sleep_hold_en), and a held pad silently ignores the drive.
    gpio_hold_dis(XTEINK_C3_GPIO13);
    gpio_set_direction(XTEINK_C3_GPIO13, GPIO_MODE_OUTPUT);
    gpio_set_level(XTEINK_C3_GPIO13, 0);
    gpio_hold_en(XTEINK_C3_GPIO13);
  }
#endif

  // Hold every configured power-latch pin HIGH through deep sleep. These are
  // keep-alive enables (the X4 Pro's master peripheral rail on GPIO1, the
  // Sticky's PWR_HOLD/PWR_LOCK): deepSleep() isolates all pads
  // (esp_sleep_config_gpio_isolate), so a latch without an armed hold loses its
  // output driver and floats — on the X4 Pro the latch drops as soon as
  // external power leaves (serial/pogo adapter unplugged), and the next power-
  // button press cold-boots instead of fast-waking. holdPowerRails() asserted
  // the latches at boot but arms no sleep hold; arm it here instead. Skips
  // XTEINK_C3_GPIO13: it IS power.latch0 on the C3 Xteink boards, where the
  // block above drives it LOW on purpose (battery power-off).
  for (const int8_t pin : {BoardConfig::ACTIVE.power.latch0, BoardConfig::ACTIVE.power.latch1}) {
    if (pin < 0 || static_cast<gpio_num_t>(pin) == XTEINK_C3_GPIO13) continue;
    const auto g = static_cast<gpio_num_t>(pin);
    // Release any surviving pad hold first: a held pad silently ignores the
    // drive below (same trap as the GPIO13 block above).
    gpio_hold_dis(g);
    pinMode(pin, OUTPUT);
    digitalWrite(pin, HIGH);
    gpio_hold_en(g);
  }

  // Cut the gated peripheral rails (touch/SD/EPD on boards like the Sticky) and
  // hold the enables off through deep sleep — otherwise the GT911 and SD card
  // stay powered all through "off" and drain the battery. No-op on boards with
  // no switched rails (X4/X3). Trade-off: no touch-to-wake; wake is the power
  // button. Must run after display.deepSleep() so the panel controller gets its
  // deep-sleep command while its rail is still up (enterDeepSleep() in main.cpp
  // guarantees that ordering).
  freeink::PowerManager::powerDownRailsForSleep();

#if FREEINK_DEVICE_PAPERMONO
  // Its power button is behind the M5PM1 PMIC rather than an ESP GPIO, so
  // normal GPIO deep sleep would have no wake source. Ask the PMIC to shut the
  // device down; a button click then restarts it through a cold boot.
  if (freeink::m5pm1::requestShutdown()) {
    delay(1000);  // allow the PMIC firmware time to drop power
  }
#endif
#if FREEINK_DEVICE_METALIO_EINK4
  // Deep sleep leaves the board, 4G modem and audio module powered, so cut
  // power instead; the button cold-boots it. Returns only on USB power.
  freeink::metalio::powerOff();
#endif

  if (wakeOnHeldButton) {
    freeink::PowerManager::armPowerButtonWakeup();
    freeink::PowerManager::deepSleep();
  }
  // Waits for the power button to be physically released (so holding it doesn't
  // immediately wake the device again), then arms the wake source and sleeps.
  // Boards without a power key wake on the lid (and dyad.ink on its keys while
  // the lid is open); inert elsewhere.
  halLid.armWake();
  armChargerWake();
  freeink::PowerManager::deepSleepUntilPowerButton();
}

#if FREEINK_DEVICE_PICCO
// ponytail: 30 s poll; the SGM41562 status is I2C-only, so USB unplug and
// charge progress are only seen when the timer fires.
static constexpr uint64_t USB_HOLD_POLL_US = 30ULL * 1000 * 1000;

bool HalPowerManager::holdWhileUsbPowered(HalGPIO& gpio, void (*onStatus)(bool charging, uint16_t percent)) const {
  if (!gpio.isUsbConnected()) return false;
  LOG_DBG("PWR", "USB power present, holding in light sleep");
  const auto powerPin = static_cast<gpio_num_t>(BoardConfig::ACTIVE.input.power);
  // The press that requested sleep may still be down; it must not end the hold.
  while (digitalRead(powerPin) == LOW) delay(10);  // Picco power button is active-low
  const BatteryMonitor battery;
  int lastCharging = -1;
  int lastPercent = -1;
  while (gpio.isUsbConnected()) {
    const bool charging = battery.isCharging();
    const uint16_t percent = getBatteryPercentage();
    if (static_cast<int>(charging) != lastCharging || percent != lastPercent) {
      lastCharging = charging;
      lastPercent = percent;
      onStatus(charging, percent);
    }
    esp_sleep_enable_timer_wakeup(USB_HOLD_POLL_US);
    gpio_wakeup_enable(powerPin, GPIO_INTR_LOW_LEVEL);
    esp_sleep_enable_gpio_wakeup();
    esp_light_sleep_start();
    gpio_wakeup_disable(powerPin);
    // gpio_wakeup_disable() keeps the LOW_LEVEL type, and a later pinMode() would
    // enable it as an interrupt that storms while the button is held.
    gpio_set_intr_type(powerPin, GPIO_INTR_DISABLE);
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    if (digitalRead(powerPin) == LOW) return true;
  }
  return false;
}
#endif

bool HalPowerManager::readBatteryPercentage(uint16_t& percent) const {
  static const BatteryMonitor battery;
  return battery.readPercentageChecked(percent);
}

uint16_t HalPowerManager::getBatteryPercentage() const {
  static const BatteryMonitor battery;
  if (BoardConfig::ACTIVE.batteryGauge.gaugeAddr != 0) {
    const unsigned long now = millis();
    if (_batteryLastPollMs != 0 && (now - _batteryLastPollMs) < BATTERY_POLL_MS) {
      return _batteryCachedPercent;
    }

    _batteryLastPollMs = now;
    uint16_t percent = 0;
    if (!battery.readPercentageChecked(percent)) {
      return _batteryCachedPercent;
    }
    _batteryCachedPercent = percent;
    return _batteryCachedPercent;
  }

  // smooth the battery %.
  if (_batteryCachedPercent == 0) {
    _batteryCachedPercent = 10 * battery.readPercentage();
  } else {
    _batteryCachedPercent = (_batteryCachedPercent * 9 + battery.readPercentage() * 10) / 10;
  }
  return _batteryCachedPercent / 10;
}

HalPowerManager::Lock::Lock() {
  xSemaphoreTake(powerManager.modeMutex, portMAX_DELAY);
  // Current limitation: only one lock at a time
  if (powerManager.currentLockMode != None) {
    LOG_ERR("PWR", "Lock already held, ignore");
    valid = false;
  } else {
    powerManager.currentLockMode = NormalSpeed;
    valid = true;
  }
  xSemaphoreGive(powerManager.modeMutex);
  if (valid) {
    // Immediately restore normal CPU frequency if currently in low-power mode
    powerManager.setPowerSaving(false);
  }
}

HalPowerManager::Lock::~Lock() {
  xSemaphoreTake(powerManager.modeMutex, portMAX_DELAY);
  if (valid) {
    powerManager.currentLockMode = None;
  }
  xSemaphoreGive(powerManager.modeMutex);
}
