#pragma once

#include "CoverDeckPlace.h"
#include "CrossPointSettings.h"

namespace home_place {

// dip-q1f.37: Book info on the cover display says when the book will be
// finished, from the pace and the reading of the last days.
inline bool finishForecastShown() { return cover_deck::shownLayout() == CrossPointSettings::COVER_LAYOUT_BOOK_INFO; }

// The forecast can show before the next close (dip-q1f.36: Book info chosen,
// or in a deck that turns), so what it reads is kept.
inline bool finishForecastMayShow() { return cover_deck::layoutInUse(CrossPointSettings::COVER_LAYOUT_BOOK_INFO); }

// dip-7cg.55.4: the Open book home shows today's reading, so the log is kept
// for it too, not only while the cover display shows the goal; and for the
// cover pet's mood (dip-q1f.23), the finish forecast and the cover's dust
// (dip-q1f.35). The reading week (dip-q1f.37) is kept with it.
inline bool readingLogKept() {
  return SETTINGS.coverShowGoal || SETTINGS.uiTheme == CrossPointSettings::DYADELL || SETTINGS.coverPet != 0 ||
         finishForecastMayShow() || SETTINGS.coverDust;
}

// dip-q1f.10: the pace is loaded and saved while something shows a time from
// it: the time left in the chapter, the chapter-end card (dip-q1f.22), or the
// finish forecast.
inline bool readingPaceKept() {
  return SETTINGS.statusBarTimeLeft || SETTINGS.chapterEndCard || finishForecastMayShow();
}

}  // namespace home_place
