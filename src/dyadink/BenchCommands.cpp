#include "BenchCommands.h"

#if FREEINK_DEVICE_DYADINK && DYADINK_BENCH

#include <InputManager.h>
#include <Logging.h>

#include <atomic>

#include "DualPanel.h"

namespace bench {

namespace {
std::atomic<uint8_t> held{0};

int keyIndex(const String& name) {
  for (uint8_t i = InputManager::BTN_BACK; i <= InputManager::BTN_DOWN; ++i) {
    if (name.equalsIgnoreCase(InputManager::getButtonName(i))) return i;
  }
  return -1;
}
}  // namespace

void begin() {
  InputManager::setButtonHook([]() -> uint8_t { return held.load(); });
}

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
  if (cmd == "RESTART") {
    logSerial.printf("KEY_OK\n");
    logSerial.flush();
    ESP.restart();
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
