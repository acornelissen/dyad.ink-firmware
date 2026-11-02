#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DIPTYNCH

#include "ReadingPace.h"

// dip-q1f.10: the reading pace kept on the SD card between sessions.
namespace pace_store {

// The saved pace, or an unknown one when there is none or it does not check out.
reading_pace::Pace load();
void save(const reading_pace::Pace& pace);

}  // namespace pace_store

#endif
