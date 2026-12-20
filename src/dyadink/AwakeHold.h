#pragma once

#include <algorithm>
#include <cstdint>

// dip-7cg.75.2: a screen may hold the board awake (Activity::preventAutoSleep).
// One with work in progress (an update, a sync) holds it until the work is
// done. One that only waits, on a key or on a client (file transfer, the Wi-Fi
// list, the keyboard), holds it from when it last heard from one: the sleep
// timeout then runs as on any screen, and a closed lid sleeps the board after
// a short grace. Such a screen used to hold it until the battery was flat.
namespace awake_hold {

// With the lid closed nobody is at the keys; a transfer still running keeps
// the board awake by its own traffic.
constexpr uint32_t LID_CLOSED_GRACE_MS = 3 * 60 * 1000;

// A waiting screen is given at least this long, so a short sleep timeout does
// not end file transfer before a client has reached it.
constexpr uint32_t WAITING_MIN_MS = 10 * 60 * 1000;

constexpr uint32_t waitingTimeout(const uint32_t settingMs) {
  return settingMs > 0 ? std::max(settingMs, WAITING_MIN_MS) : 0;
}

// Main-loop snapshot for waiting screens, including input and any disabled timeout.
inline uint32_t idleMs = 0;
inline uint32_t timeoutMs = 0;

// What the main loop does about the screen's hold on this pass.
struct Decision {
  bool resetIdle;           // the idle time starts again now
  uint32_t idleStart;       // otherwise, when it started (millis)
  uint32_t sleepTimeoutMs;  // the sleep timeout to use; 0 = never
  bool lidHeld;             // a closed lid must leave the board awake
  bool useWallClock = false;

  // Polling for clients or keys is idle time. Keep excluding blocking work on other screens.
  uint32_t afterLoop(uint32_t duration) const { return idleStart + (useWallClock ? 0 : duration); }
};

// The hold with no limit, as upstream has it: any hold counts as activity.
inline Decision unlimited(const bool holds, const uint32_t lastActivity, const uint32_t settingMs) {
  return {holds, lastActivity, settingMs, holds};
}

// dyad.ink's. `waitingMs` is Activity::autoSleepHoldWaitingMs(): 0 with work in
// progress, else how long since the screen's client was heard from.
// `lastActivity` is when the idle time last started (the last key), `settingMs`
// the sleep timeout setting. Times are millis(); the differences survive its wrap.
inline Decision decide(const bool holds, const uint32_t waitingMs, const uint32_t now, const uint32_t lastActivity,
                       const uint32_t settingMs) {
  if (!holds) return {false, lastActivity, settingMs, false};
  if (waitingMs == 0) return {true, now, settingMs, true, true};
  // The later of the last key and the client's last word.
  const uint32_t idleStart = now - lastActivity > waitingMs ? now - waitingMs : lastActivity;
  return {false, idleStart, waitingTimeout(settingMs), now - idleStart < LID_CLOSED_GRACE_MS, true};
}

}  // namespace awake_hold
