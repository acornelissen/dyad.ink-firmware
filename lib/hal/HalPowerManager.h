#pragma once

#include <Arduino.h>
#include <BatteryMonitor.h>
#include <InputManager.h>
#include <Logging.h>
#include <freertos/semphr.h>

#include <cassert>

#include "HalGPIO.h"

class HalPowerManager;
extern HalPowerManager powerManager;  // Singleton

class HalPowerManager {
  int normalFreq = 0;  // MHz
  bool isLowPower = false;
  // dip-7cg.57: panel refresh waits run at LOW_POWER_FREQ (see busyWaitBegin).
  int busyWaits = 0;
  bool busyLowered = false;

  mutable int _batteryCachedPercent = 0;         // Last read battery percentage (0-100)
  mutable unsigned long _batteryLastPollMs = 0;  // Timestamp of last battery read in milliseconds
  unsigned long _chargeWindowLastMs = 0;
  void (*beforeDeepSleep)() = nullptr;

  enum LockMode { None, NormalSpeed };
  LockMode currentLockMode = None;
  SemaphoreHandle_t modeMutex = nullptr;  // Protect access to currentLockMode

 public:
#if BOARD_HAS_PSRAM
  static constexpr int LOW_POWER_FREQ = 80;  // MHz
#else
  static constexpr int LOW_POWER_FREQ = 10;  // MHz
#endif
  static constexpr unsigned long IDLE_POWER_SAVING_MS = 3000;  // ms
  static constexpr unsigned long BATTERY_POLL_MS = 1500;       // ms

  void begin();

  // Control CPU frequency for power saving
  void setPowerSaving(bool enabled);

  // dip-7cg.57: a panel's BUSY wait (0.3-3.5 s per refresh) needs no CPU, so
  // the clock drops to LOW_POWER_FREQ for it, even under a Lock, and comes back
  // when the last overlapping wait ends. For the display's busy-wait hooks.
  void busyWaitBegin();
  void busyWaitEnd();

  // Setup wake up GPIO and enter deep sleep
  // Should be called inside main loop() to handle the currentLockMode
  // wakeOnHeldButton: arm the wake without waiting for the power button's
  // release, so a press that is still down wakes the device straight back up
  // through the normal power-button wake path.
  void startDeepSleep(HalGPIO& gpio, bool wakeOnHeldButton = false) const;
  // Runs first on every deep-sleep path, fast paths included (dyad.ink hands
  // the cover display's bus to its ULP clock there).
  void setBeforeDeepSleep(void (*hook)()) { beforeDeepSleep = hook; }
  // The longest the charger's timer backstop may sleep, set by the hook for a
  // sooner wake it needs (dyad.ink: the cover's date at midnight). 0 = none.
  static void capChargerTimerUs(const uint64_t us) { chargerTimerCapUs = us; }
  static uint64_t chargerTimerCapUs;

#if FREEINK_DEVICE_PICCO
  // While USB powers the device, light-sleep instead of deep sleep (deep sleep
  // cannot observe the charger), calling onStatus whenever the charging state
  // or percentage changes. Returns true when the power button ended the hold,
  // false when USB went away or was never present.
  bool holdWhileUsbPowered(HalGPIO& gpio, void (*onStatus)(bool charging, uint16_t percent)) const;
#endif

  // Get battery percentage (range 0-100)
  uint16_t getBatteryPercentage() const;
  // One reading of level, voltage and external power, for board power policy.
  static BatteryMonitor::Status readBatteryStatus() { return BatteryMonitor().readStatus(); }
  // The charger's ship or shutdown mode, where the board has one (power off).
  static bool enterShipMode() { return BatteryMonitor::enterShipMode(); }

  // Charge window (BatteryMonitor::applyChargeWindow) for boards whose charger
  // has one: applied at begin(), before sleep, and from the loop at most every
  // CHARGE_WINDOW_MS. A no-op elsewhere.
  static constexpr unsigned long CHARGE_WINDOW_MS = 10000;  // ms
  void serviceChargeWindow();
  // True when this boot is a deep-sleep wake from the charger interrupt or the
  // charge-window timer: nothing for the user, so setup() goes back to sleep.
  bool wokeForCharger() const;

  // One fresh reading. False when the battery cannot be read, which
  // getBatteryPercentage() reports as its last value or 0.
  bool readBatteryPercentage(uint16_t& percent) const;

  // RAII helper class to manage power saving locks
  // Usage: create an instance of Lock in a scope to disable power saving, for example when running a task that needs
  // full performance. When the Lock instance is destroyed (goes out of scope), power saving will be re-enabled.
  class Lock {
    friend class HalPowerManager;
    bool valid = false;

   public:
    explicit Lock();
    ~Lock();

    // Non-copyable and non-movable
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
    Lock(Lock&&) = delete;
    Lock& operator=(Lock&&) = delete;
  };
};
