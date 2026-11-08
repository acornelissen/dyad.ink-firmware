#pragma once

#include <cstdint>

// When a new screen's first render should clear panel B to its hints alone: it
// drew nothing there, and nothing else drew since the previous render ended.
// A context drawn between renders (the reader's, for its menu) is kept.
namespace panel_b_visit {

struct State {
  uint32_t lastVisit = 0;
  uint32_t refreshesAtStart = 0;
  bool claimed = false;
};

// After a screen rendered. True if panel B should be cleared.
inline bool endRender(State& state, const uint32_t visit, const uint32_t refreshes) {
  const bool newVisit = visit != state.lastVisit;
  state.lastVisit = visit;
  const bool drawn = state.claimed || refreshes != state.refreshesAtStart;
  state.claimed = false;
  return newVisit && !drawn;
}

// Panel B's refreshes so far belong to the render just ended, the render loop's
// own hint refresh included.
inline void settled(State& state, const uint32_t refreshes) { state.refreshesAtStart = refreshes; }

}  // namespace panel_b_visit
