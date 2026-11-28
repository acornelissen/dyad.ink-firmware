#pragma once

#include <cstdint>

#include "ReadingLog.h"

// dip-q1f.40: the season the cover pet's scenery marks, from the date alone
// (the northern hemisphere's), never at random.
namespace pet_season {

enum Season : uint8_t {
  NONE = 0,
  WINTER,   // 1 December to 6 January: snow
  SHOWERS,  // April: rain
};

// The season on `day`, in days since 1970-01-01 local. A negative day, such
// as reading_log::NO_DAY when the clock is not set, gives NONE.
constexpr Season at(const int32_t day) {
  if (day < 0) return NONE;
  const reading_log::Date date = reading_log::dateOf(day);
  if (date.month == 12 || (date.month == 1 && date.day <= 6)) return WINTER;
  if (date.month == 4) return SHOWERS;
  return NONE;
}

}  // namespace pet_season
