#pragma once

#include <cstdint>

// dyad.ink low battery (FW-09). Thresholds chosen 2026-10-29 pending the
// PPK2's discharge curve: a warning at 10%, and a clean shutdown at 3% or
// below 3.30 V (a backstop for a wrong gauge, well above the charger's 2.8 V
// BUVLO after the path's ~0.47 V sag at 1.6 A, dip-p04).
namespace battery_policy {

constexpr uint16_t WARN_PERCENT = 10;
constexpr uint16_t REARM_PERCENT = 15;  // warn again only after charging past this
constexpr uint16_t SHUTDOWN_PERCENT = 3;
constexpr uint16_t SHUTDOWN_MILLIVOLTS = 3300;
constexpr uint8_t SHUTDOWN_READINGS = 2;  // in a row, so one load sag cannot do it

struct Reading {
  bool percentKnown;
  uint16_t percent;
  bool millivoltsKnown;
  uint16_t millivolts;
  bool externalPower;
};

struct State {
  bool warned = false;
  uint8_t lowReadings = 0;
  bool unknownSaid = false;  // the unreadable gauge, said once until it reads again
};

// Unknown: the gauge gave neither value (dip-7cg.37). Never a shutdown, since
// one I2C glitch would switch off a working reader; BUVLO still protects the cell.
enum class Action : uint8_t { None, Warn, Shutdown, Unknown };

inline Action assess(State& state, const Reading& r) {
  if (r.percentKnown && r.percent > REARM_PERCENT) state.warned = false;
  if (r.percentKnown || r.millivoltsKnown) state.unknownSaid = false;
  if (r.externalPower) {
    state.lowReadings = 0;
    return Action::None;
  }
  if (!r.percentKnown && !r.millivoltsKnown) {
    state.lowReadings = 0;
    if (state.unknownSaid) return Action::None;
    state.unknownSaid = true;
    return Action::Unknown;
  }
  const bool empty =
      (r.percentKnown && r.percent <= SHUTDOWN_PERCENT) || (r.millivoltsKnown && r.millivolts < SHUTDOWN_MILLIVOLTS);
  state.lowReadings = empty ? static_cast<uint8_t>(state.lowReadings + 1) : 0;
  if (state.lowReadings >= SHUTDOWN_READINGS) return Action::Shutdown;
  if (r.percentKnown && r.percent <= WARN_PERCENT && !state.warned) {
    state.warned = true;
    return Action::Warn;
  }
  return Action::None;
}

}  // namespace battery_policy
