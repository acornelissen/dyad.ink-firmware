#pragma once

#include <algorithm>
#include <cstdint>

#include "ReadingLog.h"

// dip-q1f.37: the reading time of each of the last few days, for the reader's
// recent rate of reading a day. Fed with the reading log's timed page turns.
namespace reading_week {

constexpr int WINDOW = 7;          // whole days before today the rate is the mean of
constexpr int MIN_DAYS = 3;        // whole days counted before there is a rate
constexpr int SLOTS = WINDOW + 1;  // those days and today

struct Week {
  int32_t firstDay = reading_log::NO_DAY;  // the day the record began; earlier days are not known
  int32_t day = reading_log::NO_DAY;       // the latest day counted; ms[i] is day - i
  uint32_t ms[SLOTS] = {};
};

// `ms` more read on `day`. A day before the latest (the clock set back) is
// ignored.
constexpr void add(Week& week, const int32_t day, const uint32_t ms) {
  if (day < 0 || (week.day != reading_log::NO_DAY && day < week.day)) return;
  if (week.day == reading_log::NO_DAY) {
    week = Week{};
    week.firstDay = day;
    week.day = day;
  }
  const int32_t shift = day - week.day;
  if (shift > 0) {
    for (int i = SLOTS - 1; i >= 0; --i) week.ms[i] = i >= shift ? week.ms[i - shift] : 0;
    week.day = day;
  }
  week.ms[0] = static_cast<uint32_t>(std::min<uint64_t>(reading_log::DAY_MS, uint64_t{week.ms[0]} + ms));
}

// The reading time on `day`: 0 for a day not read, or no longer held.
constexpr uint32_t msOn(const Week& week, const int32_t day) {
  if (week.day == reading_log::NO_DAY || day > week.day || week.day - day >= SLOTS) return 0;
  return week.ms[week.day - day];
}

// The mean reading time a day over the WINDOW whole days before `today`, days
// not read counted as none, days before the record began left out. 0 with
// fewer than MIN_DAYS of them, or no clock.
constexpr uint32_t msPerDay(const Week& week, const int32_t today) {
  if (today == reading_log::NO_DAY || week.firstDay == reading_log::NO_DAY || today < week.day) return 0;
  const int32_t from = std::max(week.firstDay, today - WINDOW);
  const int32_t days = today - from;
  if (days < MIN_DAYS) return 0;
  uint64_t sum = 0;
  for (int32_t day = from; day < today; ++day) sum += msOn(week, day);
  return static_cast<uint32_t>(sum / static_cast<uint64_t>(days));
}

constexpr bool same(const Week& a, const Week& b) {
  if (a.firstDay != b.firstDay || a.day != b.day) return false;
  for (int i = 0; i < SLOTS; ++i) {
    if (a.ms[i] != b.ms[i]) return false;
  }
  return true;
}

// A saved week as loaded on `today` (NO_DAY when the clock is not set): one
// dated after today (the clock moved back since) starts again, as the log does.
constexpr Week loaded(const Week& saved, const int32_t today) {
  return today != reading_log::NO_DAY && saved.day != reading_log::NO_DAY && saved.day > today ? Week{} : saved;
}

// A week read back from the SD card is sane: no day over 24 hours, and
// nothing counted before the record began.
constexpr bool valid(const Week& week) {
  if (week.day == reading_log::NO_DAY && week.firstDay != reading_log::NO_DAY) return false;
  if (week.day != reading_log::NO_DAY && (week.day < 0 || week.firstDay < 0 || week.firstDay > week.day)) {
    return false;
  }
  for (int i = 0; i < SLOTS; ++i) {
    if (week.ms[i] > reading_log::DAY_MS) return false;
    const bool known = week.day != reading_log::NO_DAY && week.day - i >= week.firstDay;
    if (!known && week.ms[i] != 0) return false;
  }
  return true;
}

}  // namespace reading_week
