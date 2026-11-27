#pragma once

#include "ReadingWeek.h"

// dip-q1f.37: which of the reader's records (the pace, the reading log and
// week) it loaded as it opened, and so feeds and saves. Decided once: the
// settings that keep them can change over an open book (the cover layout,
// in the quick panel), and a record never loaded must not be saved over the
// one on the card.
namespace reading_records {

struct Opened {
  bool pace = false;      // loaded, and saved at close
  bool log = false;       // the log and the week loaded, and fed
  bool saveLog = false;   // and the log on the card checked out
  bool saveWeek = false;  // and the week did
};

// From the settings and what the loads found, as the reader opens.
constexpr Opened opened(const bool paceKept, const bool logKept, const bool logUnreadable, const bool weekUnreadable) {
  return Opened{paceKept, logKept, logKept && !logUnreadable, logKept && !weekUnreadable};
}

// Whether the week is saved at close: as loaded it checked out, and the
// reading since changed it (a session with no reading writes nothing).
constexpr bool weekToSave(const Opened& opened, const reading_week::Week& atOpen, const reading_week::Week& now) {
  return opened.saveWeek && !reading_week::same(atOpen, now);
}

}  // namespace reading_records
