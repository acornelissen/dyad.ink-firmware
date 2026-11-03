#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include "ReadingLog.h"
#include "ReadingPace.h"

// dip-q1f.10: the reading pace kept on the SD card between sessions.
namespace pace_store {

// The saved pace, or an unknown one when there is none or it does not check out.
reading_pace::Pace load();
void save(const reading_pace::Pace& pace);

// dip-q1f.12: the reading log (minutes today, the goal streak), or an empty
// one when there is none or it does not check out; `unreadable`, when given,
// is set when a whole record is there but does not check out (another build's,
// perhaps), so it is not overwritten. A short one is torn, and saved over.
reading_log::Log loadLog(bool* unreadable = nullptr);
void saveLog(const reading_log::Log& log);

// Today's day number (reading_log::dayNumber) from the RTC's local date, or
// reading_log::NO_DAY when the clock is not set.
int32_t today();

}  // namespace pace_store

#endif
