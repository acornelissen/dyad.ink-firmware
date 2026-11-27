#include "NoCard.h"

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <Arduino.h>
#include <HalGPIO.h>
#include <HalLid.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <Logging.h>

#include "CrossPointSettings.h"
#include "PowerOff.h"

namespace no_card {
namespace {
constexpr unsigned long RETRY_MS = 2000;
constexpr unsigned long SETTLE_MS = 2000;
}  // namespace

void loop() {
  static const unsigned long began = millis();
  static unsigned long lastTry = 0;
  static unsigned long lastKey = began;
  const unsigned long now = millis();
  if (now - lastTry >= RETRY_MS) {
    lastTry = now;
    if (Storage.begin()) {
      LOG_INF("MAIN", "SD card in, restarting");
      ESP.restart();
    }
  }
  // Nothing else reads the keys here: no activity runs without a card.
  gpio.update();
  if (gpio.wasAnyPressed() || gpio.wasAnyReleased()) lastKey = now;
  dyadink_power::loop();  // FW-09: the empty-battery shutdown
  // The settings are on the card, so the timeout is the default one.
  const Inputs in{halLid.isClosed(), now - began >= SETTLE_MS, static_cast<uint32_t>(now - lastKey),
                  static_cast<uint32_t>(SETTINGS.getSleepTimeoutMs())};
  if (next(in) == Action::Sleep) dyadink_power::sleepWithoutCard();
  powerManager.setPowerSaving(true);
  delay(50);
}

}  // namespace no_card

#endif
