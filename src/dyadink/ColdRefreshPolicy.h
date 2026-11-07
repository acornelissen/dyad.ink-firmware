#pragma once

// dip-7cg.70: when the panels' fast page turn may use the fast-DU shortcut.
// The shortcut (FREEINK_DYADINK_FAST_DU_SHORTCUT, 143 ms) skips the per-refresh
// temperature load; the stock sequence (405 ms) loads it, so the waveform
// follows the cold. The temperature is the RV-3032's own sensor.
//
// Provisional: 15 C, from no cold test yet. Set it from one: below the
// temperature where the shortcut starts to ghost or blotch on the glass.
namespace cold_refresh {

constexpr int COLD_BELOW_C = 15;
constexpr int WARM_FROM_C = 17;  // two degrees of hysteresis

// Whether the panels should run cold, given whether they do now.
inline bool nextCold(const bool cold, const int celsius) {
  return cold ? celsius < WARM_FROM_C : celsius < COLD_BELOW_C;
}

}  // namespace cold_refresh
