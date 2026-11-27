#pragma once

#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>

#include "ColophonRecord.h"
#include "CoverDate.h"
#include "CoverHighlight.h"

// dip-q1f.33: a finished book's colophon on the cover display, in place of the
// layout: its title and author, the day it was finished, and the reading it
// took ("6 h 12 over 9 days"), from the book's record (ColophonRecord.h).
namespace colophon {

// The card's wording (tr() strings on the device); all but `finished` are
// printf formats.
struct Words {
  const char* finished;  // "Finished": the label over the date
  const char* hours;     // "%d h %02d": hours and minutes
  const char* minutes;   // "%d min"
  const char* oneDay;    // "%s in one day": the time
  const char* days;      // "%s over %d days": the time and the days
};

// Whole minutes, rounded, as hours and minutes from an hour; empty under a
// minute, as nothing worth showing was counted.
inline std::string duration(const uint32_t seconds, const Words& w) {
  const uint32_t minutes = seconds / 60 + (seconds % 60 >= 30 ? 1 : 0);
  if (minutes == 0) return std::string();
  char text[40];
  if (minutes < 60) {
    snprintf(text, sizeof(text), w.minutes, static_cast<int>(minutes));
  } else {
    snprintf(text, sizeof(text), w.hours, static_cast<int>(minutes / 60), static_cast<int>(minutes % 60));
  }
  return text;
}

// "27 November 2026", as the cover's clock words it; empty for no day.
inline std::string dateText(const int32_t day) {
  if (known(day) == NO_DAY) return std::string();
  const reading_log::Date d = reading_log::dateOf(day);
  tm t{};
  t.tm_year = d.year - 1900;
  t.tm_mon = d.month - 1;
  t.tm_mday = d.day;
  char text[cover_date::TEXT_BYTES];
  cover_date::text(t, text);
  return text;
}

// "6 h 12 over 9 days", "45 min in one day", or the time alone when the days
// are not known. Empty when the time is not whole (begun before the record,
// skipped ahead, read with the setting off) and when under a minute was counted.
inline std::string figuresLine(const Record& r, const Words& w) {
  if (!(r.flags & WHOLE_BOOK)) return std::string();
  const std::string time = duration(r.seconds, w);
  if (time.empty()) return time;
  const int days = daysTaken(r);
  if (days == 0) return time;
  char text[80];
  if (days == 1) {
    snprintf(text, sizeof(text), w.oneDay, time.c_str());
  } else {
    snprintf(text, sizeof(text), w.days, time.c_str(), days);
  }
  return text;
}

// Book metadata is untrusted: each is one tidied line, capped.
constexpr size_t MAX_TITLE_BYTES = 200;
constexpr size_t MAX_AUTHOR_BYTES = 120;

struct Card {
  std::string title;
  std::string author;
  std::string label;    // "Finished"
  std::string date;     // empty when the clock was not set
  std::string figures;  // empty when not known
  std::string time;     // the figures' time alone, for when they are too wide
  bool operator==(const Card&) const = default;
};

inline Card card(const Record& r, const std::string& title, const std::string& author, const Words& w) {
  return Card{cover_highlight::tidy(title, MAX_TITLE_BYTES),
              cover_highlight::tidy(author, MAX_AUTHOR_BYTES),
              w.finished,
              dateText(r.finishedDay),
              figuresLine(r, w),
              (r.flags & WHOLE_BOOK) ? duration(r.seconds, w) : std::string()};
}

// The faces the card draws in: the title's, large and small, and the text's.
enum class Face : uint8_t { TITLE, TITLE_SMALL, TEXT, TEXT_SMALL };

constexpr int PET_STRIP = 36;  // ulp/pet.h's PET_HEIGHT, checked where both are seen
constexpr int TOP = 32;
constexpr int PET_ROOM = PET_STRIP + 8;  // the pet walks on the floor under the text
constexpr int AUTHOR_GAP = 12;
constexpr int RULE_GAP = 24;
constexpr int RULE_HEIGHT = 2;

// The rows the card may fill: from TOP down to the pet's rows over `floor`
// (the band's first row, or the display's bottom edge).
constexpr int room(const int floor) { return floor - PET_ROOM - TOP; }

// How the card is set: the title in `title`, wrapped to at most `titleLines`;
// the author in TEXT, `authorLines` (0: left out); a rule; the label in
// TEXT_SMALL, then the date and the figures (or their time alone), one line each.
struct Layout {
  Face title = Face::TITLE;
  int titleLines = 0;
  int authorLines = 0;
  Face date = Face::TEXT;
  Face figures = Face::TEXT;
  bool timeOnly = false;  // the figures are too wide even in TEXT_SMALL: the time alone
  int height = 0;
  bool fits = false;
};

// The largest setting whose height is within `room`: the whole title in the
// larger face, then the smaller, the author giving up its second line first;
// only when neither shows it whole, the title cut in the smaller face, which
// shows the most of it, to fewer lines until it fits. The date and figures step down to TEXT_SMALL when wider than
// `textWidth`; figures too wide even for that give their time alone, never a cut figure. `m` measures as the renderer
// draws: lineHeight(face), width(face, text), and lines(face, text, maxLines), the lines `text` wraps to at
// `textWidth`, at most maxLines.
template <typename Measure>
Layout fit(const Card& c, const int room, const int textWidth, const Measure& m) {
  const auto oneLine = [&](const std::string& s) {
    return s.empty() || m.width(Face::TEXT, s) <= textWidth ? Face::TEXT : Face::TEXT_SMALL;
  };
  const Face date = oneLine(c.date);
  const Face figures = oneLine(c.figures);
  const bool timeOnly = figures == Face::TEXT_SMALL && m.width(Face::TEXT_SMALL, c.figures) > textWidth;
  const int fixed = 2 * RULE_GAP + RULE_HEIGHT + m.lineHeight(Face::TEXT_SMALL) +
                    (c.date.empty() ? 0 : m.lineHeight(date)) + (c.figures.empty() ? 0 : m.lineHeight(figures));
  struct Step {
    Face title;
    int titleLines;
    int authorLines;
  };
  // The lines the whole title wraps to in each face; over MAX_TITLE_LINES it
  // cannot show whole.
  constexpr int MAX_TITLE_LINES = 4;
  const int whole = m.lines(Face::TITLE, c.title, MAX_TITLE_LINES + 1);
  const int wholeSmall = m.lines(Face::TITLE_SMALL, c.title, MAX_TITLE_LINES + 1);
  const Step steps[] = {{Face::TITLE, whole, 2},
                        {Face::TITLE, whole, 1},
                        {Face::TITLE_SMALL, wholeSmall, 2},
                        {Face::TITLE_SMALL, wholeSmall, 1},
                        {Face::TITLE_SMALL, 4, 1},
                        {Face::TITLE_SMALL, 3, 1},
                        {Face::TITLE_SMALL, 2, 1},
                        {Face::TITLE_SMALL, 1, 1},
                        {Face::TITLE_SMALL, 1, 0}};
  Layout l;
  for (const Step& s : steps) {
    if (s.titleLines > MAX_TITLE_LINES) continue;  // not whole in this face
    const int authorLines = c.author.empty() || s.authorLines == 0 ? 0 : m.lines(Face::TEXT, c.author, s.authorLines);
    const int height = m.lines(s.title, c.title, s.titleLines) * m.lineHeight(s.title) +
                       (authorLines > 0 ? AUTHOR_GAP + authorLines * m.lineHeight(Face::TEXT) : 0) + fixed;
    l = Layout{s.title, s.titleLines, authorLines, date, figures, timeOnly, height, height <= room};
    if (l.fits) break;
  }
  return l;
}

}  // namespace colophon
