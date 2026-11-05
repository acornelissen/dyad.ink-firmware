#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <GfxRenderer.h>

#include <string>

// dip-7cg.29: dyad.ink's on-screen button hints, beside the buttons they label
// instead of in the X4's bottom row. MENU is on panel A's top edge near its
// outer corner and SELECT on panel B's; each page pair is on its panel's outer
// edge about 60% down (spec ERG-01, ERG-02). Positions are portrait pixels on
// the 480 x 800 panels, from the mechanical model (the function buttons 62.7 mm
// from the spine, the page buttons 51.0 and 43.4 mm up) mapped onto the
// panel's active area (55.68 x 92.80 mm, 3.34 mm in, 9.79 mm up).
namespace dyadink_hints {

constexpr int TAB_W = 88;  // a tab hanging from the top edge: MENU's, SELECT's
constexpr int TAB_H = 32;
constexpr int SIDE_W = 34;   // a tab on the outer edge, its label rotated
constexpr int SIDE_H = 64;   // the page keys are 66 px apart: 2 px between tabs
constexpr int PREV_Y = 499;  // the page buttons' centres, from the top
constexpr int NEXT_Y = 565;

// The theme's front hints. btn1 is MENU's, drawn on panel A; btn2 to btn4 are
// SELECT's and the right pair's, handed to panel B (dual_panel::setHints).
void drawFront(GfxRenderer& renderer, const char* btn1, const char* btn2, const char* btn3, const char* btn4);

// The theme's side hints: the left pair's, on panel A's outer edge. Drawn in
// the renderer's orientation, as the X3's edge hints are.
void drawSide(const GfxRenderer& renderer, const char* top, const char* bottom);

// Panel B's hints on its framebuffer, their areas cleared first so a hint that
// went away leaves nothing. Empty labels draw no tab.
void drawPanelB(const GfxRenderer& rendererB, const std::string& select, const std::string& prev,
                const std::string& next);

}  // namespace dyadink_hints

#endif
