#include "BenchCommands.h"

#if FREEINK_DEVICE_DYADINK && DYADINK_BENCH

#include <InputManager.h>
#include <Logging.h>

#include <atomic>

#include "DualPanel.h"
#include "activities/ActivityManager.h"

namespace bench {

namespace {
std::atomic<uint8_t> held{0};
// CMD:TAP: a key pressed for `tapMs` from the first poll that reports it, so
// a tap lasts as long as a real one however long the loop was blocked.
std::atomic<uint8_t> tapKey{0};
std::atomic<uint32_t> tapMs{0};
uint32_t tapSeenAt = 0;
bool tapSeen = false;

uint8_t pollHook() {
  uint8_t mask = held.load();
  const uint8_t tap = tapKey.load();
  if (tap != 0) {
    const uint32_t now = millis();
    if (!tapSeen) {
      tapSeen = true;
      tapSeenAt = now;
    }
    if (now - tapSeenAt < tapMs.load()) {
      mask |= tap;
    } else {
      tapKey.store(0);
      tapSeen = false;
    }
  }
  return mask;
}

int keyIndex(const String& name) {
  for (uint8_t i = InputManager::BTN_BACK; i <= InputManager::BTN_DOWN; ++i) {
    if (name.equalsIgnoreCase(InputManager::getButtonName(i))) return i;
  }
  return -1;
}
}  // namespace

void begin() { InputManager::setButtonHook(pollHook); }

bool handle(const String& cmd) {
  if (cmd == "SCREENSHOT_B") {
    if (!dual_panel::present()) {
      logSerial.printf("SCREENSHOT_ERR:no panel B\n");
      return true;
    }
    const uint32_t size = displayB.getBufferSize();
    logSerial.printf("SCREENSHOT_START:%u\n", static_cast<unsigned>(size));
    logSerial.write(displayB.getFrameBuffer(), size);
    logSerial.printf("SCREENSHOT_END\n");
    return true;
  }
  if (cmd == "HOME") {
    activityManager.goHome();
    logSerial.printf("KEY_OK\n");
    return true;
  }
  if (cmd.startsWith("SETTINGS ")) {
    const int section = cmd.substring(9).toInt();
    if (section < 0 || section >= static_cast<int>(SettingsSection::End)) {
      logSerial.printf("KEY_ERR:%d\n", section);
      return true;
    }
    activityManager.goToSettings(static_cast<SettingsSection>(section));
    logSerial.printf("KEY_OK\n");
    return true;
  }
  if (cmd == "RESTART") {
    logSerial.printf("KEY_OK\n");
    logSerial.flush();
    ESP.restart();
  }
  if (cmd.startsWith("TAP ")) {
    String rest = cmd.substring(4);
    rest.trim();
    const int space = rest.indexOf(' ');
    const int index = keyIndex(space < 0 ? rest : rest.substring(0, space));
    const int ms = space < 0 ? 80 : rest.substring(space + 1).toInt();
    if (index < 0 || ms <= 0 || tapKey.load() != 0) {
      logSerial.printf("KEY_ERR:%s\n", rest.c_str());
      return true;
    }
    tapMs.store(static_cast<uint32_t>(ms));
    tapKey.store(static_cast<uint8_t>(1U << index));
    logSerial.printf("KEY_OK\n");
    return true;
  }
  const bool press = cmd.startsWith("PRESS ");
  if (!press && !cmd.startsWith("RELEASE ")) return false;
  String name = cmd.substring(cmd.indexOf(' ') + 1);
  name.trim();
  if (!press && name.equalsIgnoreCase("ALL")) {
    held.store(0);
    logSerial.printf("KEY_OK\n");
    return true;
  }
  const int index = keyIndex(name);
  if (index < 0) {
    logSerial.printf("KEY_ERR:%s\n", name.c_str());
    return true;
  }
  const auto bit = static_cast<uint8_t>(1U << index);
  if (press) {
    held.fetch_or(bit);
  } else {
    held.fetch_and(static_cast<uint8_t>(~bit));
  }
  logSerial.printf("KEY_OK\n");
  return true;
}

}  // namespace bench

#endif
