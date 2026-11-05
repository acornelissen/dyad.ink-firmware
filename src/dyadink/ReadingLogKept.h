#pragma once

#include "CrossPointSettings.h"

namespace home_place {

// dip-7cg.55.4: the Open book home shows today's reading, so the log is kept
// for it too, not only while the cover display shows the goal.
inline bool readingLogKept() { return SETTINGS.coverShowGoal || SETTINGS.uiTheme == CrossPointSettings::DYADELL; }

}  // namespace home_place
