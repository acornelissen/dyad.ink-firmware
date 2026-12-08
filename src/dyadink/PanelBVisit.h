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

// dip-gya: panel B's hints held off by a drawing between renders, until the
// screen that drew it is left (a screen opened above it is a new visit too).
struct HintsHold {
  bool held = false;
  uint32_t visit = 0;
};

inline void hold(HintsHold& hold, const uint32_t visit) {
  hold.held = true;
  hold.visit = visit;
}

// Before each render.
inline void startVisit(HintsHold& hold, const uint32_t visit) {
  if (visit != hold.visit) hold.held = false;
}

// dip-gya: Look up's frame, drawn in panel A's buffer, shown on panel B. It
// belongs to the screen's visit, and only until panel B is drawn on again.
struct FrameOnPanelB {
  bool shown = false;
  uint32_t visit = 0;
};

inline void frameShown(FrameOnPanelB& frame, const uint32_t visit) {
  frame.shown = true;
  frame.visit = visit;
}

// Anything else drawn on panel B.
inline void panelBDrawn(FrameOnPanelB& frame) { frame.shown = false; }

inline bool holdsFrame(const FrameOnPanelB& frame, const uint32_t visit) { return frame.shown && frame.visit == visit; }

// dip-gya: Look up's entry drawn in panel A's buffer while panel B shows the
// frame the screen draws there. Nothing may borrow panel A's buffer
// (GfxRenderer's frame buffer loans) while the entry is in it: the render loop
// settles panel A and copies the frame back from panel B's buffer before the
// screen draws again.
struct PanelAEntry {
  bool inBuffer = false;
};

inline void entryDrawn(PanelAEntry& entry) { entry.inBuffer = true; }

// Before each render: true once after entryDrawn().
inline bool takeFrameBack(PanelAEntry& entry) {
  const bool drawn = entry.inBuffer;
  entry.inBuffer = false;
  return drawn;
}

}  // namespace panel_b_visit
