#include "BenchCommands.h"

#include "CoverClock.h"
#include "CoverDeckPlace.h"
#include "CoverDisplay.h"
#include "CoverFrame.h"
#include "UpdateRollback.h"

#if FREEINK_DEVICE_DYADINK && DYADINK_BENCH

#include <HalFrontlight.h>
#include <HalStorage.h>
#include <InputManager.h>
#include <Logging.h>
#include <WiFi.h>
#include <driver/ledc.h>
#include <esp_attr.h>
#include <esp_sleep.h>
#include <esp_system.h>

#include <atomic>
#include <cstdio>
#include <cstring>

#include "CrossPointSettings.h"
#include "DualPanel.h"
#include "IdleSleep.h"
#include "activities/ActivityManager.h"
#include "activities/RenderLock.h"
#include "components/UITheme.h"

extern GfxRenderer renderer;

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

namespace {
constexpr uint32_t SLEEP_MAGIC = 0x534C5052;  // "SLPR"
RTC_NOINIT_ATTR uint32_t sleepMagic;
RTC_NOINIT_ATTR uint32_t sleepAtMs;
RTC_NOINIT_ATTR char sleepReason[32];
char lastSleep[96] = "none recorded";  // this boot's copy, for CMD:LASTSLEEP
}  // namespace

void noteSleep(const char* reason) {
  strncpy(sleepReason, reason ? reason : "?", sizeof(sleepReason) - 1);
  sleepReason[sizeof(sleepReason) - 1] = '\0';
  sleepAtMs = millis();
  sleepMagic = SLEEP_MAGIC;
}

void noteSleepIfUnset(const char* reason) {
  if (sleepMagic != SLEEP_MAGIC) noteSleep(reason);
}

void logLastSleep() {
  if (sleepMagic == SLEEP_MAGIC) {
    sleepReason[sizeof(sleepReason) - 1] = '\0';
    snprintf(lastSleep, sizeof(lastSleep), "%s, %lu ms after its boot", sleepReason,
             static_cast<unsigned long>(sleepAtMs));
  } else {
    snprintf(lastSleep, sizeof(lastSleep), "none recorded (cold boot or reset)");
  }
  // dip-7cg.57: the reset and wake causes too, so a power-on, brownout or
  // watchdog reset cannot pass for "no sleep".
  const size_t used = strlen(lastSleep);
  snprintf(lastSleep + used, sizeof(lastSleep) - used, "; reset %d, wake %d", static_cast<int>(esp_reset_reason()),
           static_cast<int>(esp_sleep_get_wakeup_cause()));
  LOG_INF("BENCH", "Last sleep: %s", lastSleep);
  sleepMagic = 0;
}

namespace {
constexpr uint32_t MARKS_MAGIC = 0x4D41524B;  // "MARK"
RTC_NOINIT_ATTR uint32_t marksMagic;
RTC_NOINIT_ATTR char bootMarks[192];  // this boot's, written as they happen
char previousMarks[192] = "none";     // the boot before, copied at begin()

void appendMark(const char* text) {
  const size_t used = strnlen(bootMarks, sizeof(bootMarks));
  snprintf(bootMarks + used, sizeof(bootMarks) - used, "%s; ", text);
}
}  // namespace

void markBoot(const char* what) {
  char text[48];
  snprintf(text, sizeof(text), "%s %lu", what, millis());
  appendMark(text);
  LOG_INF("BENCH", "Boot mark: %s ms", text);
}

// dip-7cg.71: a walk acts on the real library, so a stray SELECT opens a
// book (it then tops Recent) or toggles a setting. STATE SAVE copies the
// card's global reader state aside; STATE RESTORE puts it back and restarts,
// so the settings reload. A book's own progress and bookmarks, kept in its
// cache directory, are not covered.
namespace {
constexpr const char* STATE_DIR = "/.crosspoint/bench-state";
constexpr const char* STATE_FILES[] = {"settings.json",   "state.json",      "recent.json",   "home_place.txt",
                                       "pace.bin",        "reading_log.bin", "last_line.txt", "cover_highlight.txt",
                                       "reading_week.bin"};

bool copyFile(const std::string& from, const std::string& to) {
  HalFile in, out;
  if (!Storage.openFileForRead("BENCH", from, in)) return false;
  if (!Storage.openFileForWrite("BENCH", to, out)) return false;
  uint8_t buf[512];
  bool ok = true;
  for (int got; ok && (got = in.read(buf, sizeof(buf))) > 0;) {
    ok = out.write(buf, static_cast<size_t>(got)) == static_cast<size_t>(got);
  }
  in.close();
  return out.close() && ok;
}

// Copies each file from one directory to the other. A file the source lacks
// is marked absent on save and removed on restore, so a file the walk
// created goes too.
int copyState(const bool save) {
  int copied = 0;
  for (const char* name : STATE_FILES) {
    const std::string live = std::string("/.crosspoint/") + name;
    const std::string kept = std::string(STATE_DIR) + "/" + name;
    const std::string absent = kept + ".absent";
    if (save) {
      Storage.remove(absent.c_str());
      if (Storage.exists(live.c_str())) {
        if (copyFile(live, kept)) copied++;
      } else {
        Storage.remove(kept.c_str());
        HalFile mark;
        if (Storage.openFileForWrite("BENCH", absent, mark)) mark.close();
      }
    } else if (Storage.exists(absent.c_str())) {
      Storage.remove(live.c_str());
    } else if (Storage.exists(kept.c_str()) && copyFile(kept, live)) {
      copied++;
    }
  }
  return copied;
}
}  // namespace

void begin() {
  InputManager::setButtonHook(pollHook);
  if (marksMagic == MARKS_MAGIC) {
    bootMarks[sizeof(bootMarks) - 1] = '\0';
    snprintf(previousMarks, sizeof(previousMarks), "%s", bootMarks);
  }
  marksMagic = MARKS_MAGIC;
  bootMarks[0] = '\0';
  char text[48];
  snprintf(text, sizeof(text), "reset %d wake %d", static_cast<int>(esp_reset_reason()),
           static_cast<int>(esp_sleep_get_wakeup_cause()));
  appendMark(text);
  markBoot("begin");
}

bool handle(const String& cmd) {
  if (cmd == "SCREENSHOT_B") {
    if (!dual_panel::present()) {
      logSerial.printf("SCREENSHOT_ERR:no panel B\n");
      return true;
    }
    RenderLock lock;  // dip-96w: a page drawn while it is sent would tear it
    const uint32_t size = displayB.getBufferSize();
    logSerial.printf("SCREENSHOT_START:%u\n", static_cast<unsigned>(size));
    logSerial.write(displayB.getFrameBuffer(), size);
    logSerial.printf("SCREENSHOT_END\n");
    return true;
  }
  if (cmd == "SCREENSHOT_C") {
    if (!coverDisplay.ready()) {
      logSerial.printf("SCREENSHOT_ERR:no cover display\n");
      return true;
    }
    const cover_display::Frame frame = cover_display::lastFrame();
    if (frame.empty()) {
      logSerial.printf("SCREENSHOT_ERR:no cover frame\n");
      return true;
    }
    HalFile file;
    if (!Storage.openFileForRead("BENCH", frame.path.c_str(), file)) {
      logSerial.printf("SCREENSHOT_ERR:cannot open %s\n", frame.path.c_str());
      return true;
    }
    if (frame.offset > 0 && !file.seek(frame.offset)) {
      logSerial.printf("SCREENSHOT_ERR:cannot seek\n");
      return true;
    }
    uint8_t row[cover_frame::ROW_BYTES];
    logSerial.printf("SCREENSHOT_C_START:%u %d %d\n", static_cast<unsigned>(cover_frame::FRAME_BYTES),
                     cover_frame::WIDTH, cover_frame::HEIGHT);
    for (int r = 0; r < cover_frame::HEIGHT; ++r) {
      if (file.read(row, cover_frame::ROW_BYTES) != cover_frame::ROW_BYTES) break;
      logSerial.write(row, cover_frame::ROW_BYTES);
    }
    logSerial.printf("SCREENSHOT_END\n");
    return true;
  }
  if (cmd == "LASTSLEEP") {
    logSerial.printf("LASTSLEEP:%s\nKEY_OK\n", lastSleep);
    return true;
  }
  // The last lines logged, from the RTC ring, so a run on battery (or in
  // light sleep, port silent) can be read back over USB afterwards.
  if (cmd == "LOGS") {
    // Written as is: printf would copy the ring (up to 4 KB) into a second buffer.
    const std::string logs = getLastLogs();
    logSerial.printf("LOGS_START\n");
    logSerial.write(reinterpret_cast<const uint8_t*>(logs.data()), logs.size());
    logSerial.printf("LOGS_END\nKEY_OK\n");
    return true;
  }
  // dip-7cg.58: the light sleep counters (kept through reboots), RESET to zero
  // them, USB <s> to allow light sleep on USB power for s seconds (0 ends it).
  if (cmd == "LIGHTSLEEP" || cmd == "LIGHTSLEEP RESET") {
    if (cmd == "LIGHTSLEEP RESET") idle_sleep::resetStats();
    const auto& st = idle_sleep::stats();
    logSerial.printf(
        "LIGHTSLEEP:%lu sleeps, %lu ms asleep; wakes: key %lu, lid %lu, timer %lu, other %lu; "
        "refused: key %lu, busy %lu, usb %lu; usb %s, light %s, wifi %d, held %d; "
        "cpu retention %s, last sleep cpu %s\nKEY_OK\n",
        static_cast<unsigned long>(st.sleeps), static_cast<unsigned long>(st.sleptMs),
        static_cast<unsigned long>(st.keyWakes), static_cast<unsigned long>(st.lidWakes),
        static_cast<unsigned long>(st.timerWakes), static_cast<unsigned long>(st.otherWakes),
        static_cast<unsigned long>(st.keyRefusals), static_cast<unsigned long>(st.busyRefusals),
        static_cast<unsigned long>(st.usbRefusals), idle_sleep::allowedOnUsb() ? "on" : "off",
        Frontlight.isOn() ? "on" : "off", static_cast<int>(WiFi.getMode()), activityManager.preventAutoSleep() ? 1 : 0,
        idle_sleep::cpuRetention() ? "yes" : "no", idle_sleep::lastSleepCpuOff() ? "off" : "on");
    return true;
  }
  if (cmd.startsWith("LIGHTSLEEP USB ")) {
    const int seconds = cmd.substring(15).toInt();
    if (seconds < 0 || seconds > 600) {
      logSerial.printf("KEY_ERR:%d\n", seconds);
      return true;
    }
    idle_sleep::allowOnUsb(static_cast<uint32_t>(seconds));
    logSerial.printf("KEY_OK\n");
    return true;
  }
  if (cmd == "FRONTLIGHT ON" || cmd == "FRONTLIGHT OFF") {
    Frontlight.setOn(cmd.endsWith("ON"));
    logSerial.printf("KEY_OK\n");
    return true;
  }
  // A small file under /.crosspoint (a saved record), as text.
  if (cmd.startsWith("CAT /.crosspoint/") && cmd.indexOf("..") < 0) {
    HalFile in;
    if (Storage.openFileForRead("BENCH", cmd.substring(4).c_str(), in)) {
      char buffer[1024];
      const int got = in.read(reinterpret_cast<uint8_t*>(buffer), sizeof(buffer) - 1);
      buffer[got > 0 ? got : 0] = '\0';
      logSerial.printf("%s\n", buffer);
    } else {
      logSerial.printf("CAT:missing\n");
    }
    logSerial.printf("KEY_OK\n");
    return true;
  }
  // dip-7cg.76.23: how long Storage.exists() takes for a path, to see whether
  // lookups in /.crosspoint slow down as book cache folders accumulate.
  if (cmd.startsWith("FSTIME /")) {
    const String path = cmd.substring(7);
    constexpr int RUNS = 20;
    uint32_t total = 0;
    uint32_t first = 0;
    uint32_t slowest = 0;
    bool found = false;
    for (int i = 0; i < RUNS; ++i) {
      const uint32_t start = micros();
      found = Storage.exists(path.c_str());
      const uint32_t took = micros() - start;
      if (i == 0) first = took;
      if (took > slowest) slowest = took;
      total += took;
    }
    unsigned entries = 0;
    if (HalFile dir = Storage.open("/.crosspoint"); dir && dir.isDirectory()) {
      for (HalFile entry = dir.openNextFile(); entry; entry = dir.openNextFile()) ++entries;
    }
    logSerial.printf("FSTIME:%s %s, mean %lu us, first %lu us, slowest %lu us over %d; /.crosspoint has %u entries\n",
                     path.c_str(), found ? "exists" : "missing", static_cast<unsigned long>(total / RUNS),
                     static_cast<unsigned long>(first), static_cast<unsigned long>(slowest), RUNS, entries);
    logSerial.printf("KEY_OK\n");
    return true;
  }
  // dip-7cg.6: the light as the firmware drives it: brightness, warmth and the
  // duty LEDC holds on the cool (0) and warm (1) channels. WARM <n> sets the
  // warmth as the quick panel does, in memory only.
  if (cmd == "FRONTLIGHT" || cmd.startsWith("FRONTLIGHT WARM ")) {
    if (cmd.startsWith("FRONTLIGHT WARM ")) Frontlight.setWarmth(static_cast<uint8_t>(cmd.substring(16).toInt()));
    logSerial.printf("light %s, brightness %u, warmth %u, colour %s; duty cool %lu, warm %lu\nKEY_OK\n",
                     Frontlight.isOn() ? "on" : "off", Frontlight.brightness(), Frontlight.warmth(),
                     Frontlight.hasColorTemperature() ? "yes" : "no",
                     static_cast<unsigned long>(ledc_get_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0)),
                     static_cast<unsigned long>(ledc_get_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1)));
    return true;
  }
  // A popup over the current screen, to see the theme's popup on the glass.
  if (cmd.startsWith("POPUP ")) {
    RenderLock lock;
    GUI.drawPopup(renderer, cmd.substring(6).c_str());
    logSerial.printf("KEY_OK\n");
    return true;
  }
  // A message page ("title|what to do"), as for no card or a broken book.
  if (cmd.startsWith("MESSAGE ")) {
    std::string text = cmd.substring(8).c_str();
    const auto bar = text.find('|');
    if (bar != std::string::npos) text[bar] = '\n';
    activityManager.goToFullScreenMessage(text);
    logSerial.printf("KEY_OK\n");
    return true;
  }
  if (cmd == "BOOTMARKS") {
    logSerial.printf("BOOTMARKS:previous: %s| this: %s\nKEY_OK\n", previousMarks, bootMarks);
    return true;
  }
  if (cmd == "AA ON" || cmd == "AA OFF") {  // dip-7t5: in memory only, not saved
    SETTINGS.textAntiAliasing = cmd == "AA ON" ? 1 : 0;
    logSerial.printf("KEY_OK\n");
    return true;
  }
  if (cmd == "COVER") {
    char line[512];
    cover_clock::describe(line, sizeof(line));
    logSerial.printf("COVER:%s\nKEY_OK\n", line);
    return true;
  }
  if (cmd.startsWith("COVER LAYOUT ")) {
    const int n = cmd.substring(13).toInt();
    if (n < 0 || n >= CrossPointSettings::COVER_LAYOUT_COUNT) {
      logSerial.printf("SCREENSHOT_ERR:layout %d out of range 0..%d\n", n, CrossPointSettings::COVER_LAYOUT_COUNT - 1);
      return true;
    }
    cover_deck::chooseLayout(static_cast<uint8_t>(n));
    logSerial.printf("KEY_OK\n");
    return true;
  }
  if (cmd == "COVER REDRAW") {
    cover_display::requestRedraw();
    logSerial.printf("KEY_OK\n");
    return true;
  }
  // dip-7cg.69: the update rollback. OTASTATE names the running slot and its
  // state; OTASELF installs this image into the other slot as an update does;
  // OTASELF CRASH also aborts that boot before its first screen, once.
  if (cmd == "OTASTATE") {
    logSerial.printf("OTASTATE:%s\nKEY_OK\n", update_rollback::describe());
    return true;
  }
  if (cmd == "OTASELF" || cmd == "OTASELF CRASH") {
    logSerial.printf("KEY_OK\n");
    logSerial.flush();
    if (!update_rollback::installSelf(cmd == "OTASELF CRASH")) logSerial.printf("OTASELF:failed\n");
    return true;
  }
  if (cmd == "STATE SAVE") {
    Storage.mkdir(STATE_DIR);
    logSerial.printf("STATE:saved %d files\nKEY_OK\n", copyState(true));
    return true;
  }
  if (cmd == "STATE RESTORE") {
    if (!Storage.exists(STATE_DIR)) {
      logSerial.printf("STATE:nothing saved\nKEY_OK\n");
      return true;
    }
    logSerial.printf("STATE:restored %d files; restarting\nKEY_OK\n", copyState(false));
    logSerial.flush();
    ESP.restart();  // the settings and the recent list reload from the card
  }
  if (cmd == "HOME") {
    activityManager.goHome();
    logSerial.printf("KEY_OK\n");
    return true;
  }
  if (cmd.startsWith("SETTINGS ")) {
    const int section = cmd.substring(9).toInt();
    if (section < 0 || section > static_cast<int>(SettingsSection::End)) {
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
