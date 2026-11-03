#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DIPTYNCH

#include <GfxRenderer.h>

#include <string>

#include "SpreadStatus.h"

namespace spread_status {

// One panel's status bar in a spread (dip-7cg.30). Each item still follows its
// status bar setting; this only decides which panel shows it and where.
struct Bar {
  Side side;
  int page;  // 1-based, this panel's
  int pageCount;
  bool pageCountEstimated;
  int bookPercent;    // at this panel's page
  int barPercent;     // the spread's, the same on both panels so the bar meets at the hinge
  std::string title;  // book title (or a note) on panel A, chapter title on panel B
  int titleYOffset;
  bool bookmarked;
  std::string timeLeft;  // dip-q1f.10: panel B's time left in the chapter, or empty
  bool stacked = false;  // dip-q1f.8: tall mode, panels one above the other
};

void draw(const GfxRenderer& renderer, const Bar& bar);

}  // namespace spread_status

#endif
