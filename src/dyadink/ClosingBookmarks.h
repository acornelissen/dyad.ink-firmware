#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>

#include "BookmarkEntry.h"

// dip-q1f.18: closing the lid keeps a bookmark with the date and time, so
// "where was I on Tuesday" has an answer. They sit in the book's bookmark
// list, newest first, beside the reader's own, and only the latest few are
// kept; they are not the page's bookmark (its flag and toggle).
namespace closing_bookmarks {

constexpr size_t MAX_KEPT = 10;

inline bool isClosing(const BookmarkEntry& b) { return b.closedAt != 0; }

// The same place: the same text offset, or for older entries without one the
// same progress string.
inline bool samePlace(const BookmarkEntry& a, const BookmarkEntry& b) {
  if (a.computedSpineIndex != b.computedSpineIndex) return false;
  if (a.hasVisibleTextOffset && b.hasVisibleTextOffset) return a.visibleTextOffset == b.visibleTextOffset;
  return a.xpath == b.xpath;
}

// Adds `closing` (closedAt set) first in the list, unless the newest closing
// bookmark is at the same place: closing again without reading keeps the
// earlier time. Drops the oldest closing bookmarks past MAX_KEPT; one the
// reader has named is theirs to keep, and neither counts nor is dropped. True
// when the list changed.
inline bool add(std::vector<BookmarkEntry>& list, const BookmarkEntry& closing) {
  for (const auto& b : list) {
    if (!isClosing(b)) continue;
    if (samePlace(b, closing)) return false;
    break;  // only the newest counts
  }
  list.insert(list.begin(), closing);
  size_t kept = 0;
  for (auto it = list.begin(); it != list.end();) {
    if (isClosing(*it) && it->name.empty() && ++kept > MAX_KEPT) {
      it = list.erase(it);
    } else {
      ++it;
    }
  }
  return true;
}

// "Tue 4 Nov, 21:14", or "Tue 4 Nov, 9:14 pm" on a 12-hour clock, from the
// local time it was kept.
inline std::string label(const tm& t, const bool twelveHour) {
  static constexpr const char* DAYS[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  static constexpr const char* MONTHS[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                           "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  const char* dayName = t.tm_wday >= 0 && t.tm_wday < 7 ? DAYS[t.tm_wday] : "";
  const char* month = t.tm_mon >= 0 && t.tm_mon < 12 ? MONTHS[t.tm_mon] : "";
  const int hour = ((t.tm_hour % 24) + 24) % 24;
  const int minute = ((t.tm_min % 60) + 60) % 60;
  char text[40];
  if (twelveHour) {
    snprintf(text, sizeof(text), "%s %d %s, %d:%02d %s", dayName, t.tm_mday, month, hour % 12 == 0 ? 12 : hour % 12,
             minute, hour < 12 ? "am" : "pm");
  } else {
    snprintf(text, sizeof(text), "%s %d %s, %02d:%02d", dayName, t.tm_mday, month, hour, minute);
  }
  return text;
}

}  // namespace closing_bookmarks
