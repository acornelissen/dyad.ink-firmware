#pragma once

// dip-q1f.39: how the literary clock's pack tool sets a page. A passage from
// the source file (scripts/literary_clock/passages.txt) in the regular face,
// its time phrase in bold, wrapped and sized to fit, with the book's title
// (italic) and author beneath; a slot with no passage gets the time in words.
// The text sits in the room the firmware's other text pages leave: under the
// colophon's top margin, above the cover pet's rows and the clock band.
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>

#include "clock_band.h"
#include "dyadink/Colophon.h"
#include "dyadink/CoverFrame.h"

namespace literary_type {

constexpr int MARGIN = 24;  // CoverInfo.cpp's
constexpr int TEXT_WIDTH = cover_frame::WIDTH - 2 * MARGIN;
constexpr int TOP = colophon::TOP;
constexpr int BOTTOM = CLOCK_BAND_FIRST_ROW - colophon::PET_ROOM;  // the pet walks under it, on the band
constexpr int ROOM = BOTTOM - TOP;
constexpr int ATTRIBUTION_GAP = 16;  // between the passage and the title
constexpr int WORDS_GAP = 8;         // between the time in words and its part of the day

enum class Style : uint8_t { REGULAR, BOLD, ITALIC };

// The passage's sizes, largest first; the title and author's.
constexpr int PASSAGE_SIZES[] = {18, 16, 14, 12};
constexpr int ATTRIBUTION_SIZE = 12;
constexpr int WORDS_SIZE = 18;  // the time in words, bold
constexpr int PART_SIZE = 14;   // its part of the day, regular

// ---- The source file ----

// One line of the source: "HH:MM | passage | title | author | source", and
// "| translator" after it for a translation, the passage's time phrase in
// braces. Blank lines and lines starting '#' hold none. The translator is
// kept in the source for the record and not drawn on the page.
struct Record {
  int minute = 0;  // of the day
  std::string passage;
  std::string title;
  std::string author;
  std::string source;
  std::string translator;
};

inline std::string trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return s.substr(a, b - a);
}

// Whether `line` holds a record. False with `error` empty for a blank or
// comment line; false with `error` set for a line that is wrong.
inline bool parseLine(const std::string& line, Record& out, std::string& error) {
  error.clear();
  const std::string t = trim(line);
  if (t.empty() || t[0] == '#') return false;
  std::vector<std::string> fields;
  size_t start = 0;
  for (;;) {
    const size_t bar = t.find('|', start);
    fields.push_back(trim(t.substr(start, bar == std::string::npos ? std::string::npos : bar - start)));
    if (bar == std::string::npos) break;
    start = bar + 1;
  }
  if (fields.size() != 5 && fields.size() != 6) {
    error = "want 5 fields split by | (6 with a translator), found " + std::to_string(fields.size());
    return false;
  }
  const std::string& time = fields[0];
  if (time.size() != 5 || time[2] != ':' || !std::isdigit(static_cast<unsigned char>(time[0])) ||
      !std::isdigit(static_cast<unsigned char>(time[1])) || !std::isdigit(static_cast<unsigned char>(time[3])) ||
      !std::isdigit(static_cast<unsigned char>(time[4]))) {
    error = "time is not HH:MM";
    return false;
  }
  const int h = (time[0] - '0') * 10 + (time[1] - '0');
  const int m = (time[3] - '0') * 10 + (time[4] - '0');
  if (h > 23 || m > 59) {
    error = "time out of range";
    return false;
  }
  const std::string& p = fields[1];
  const size_t open = p.find('{');
  const size_t close = p.find('}');
  if (open == std::string::npos || close == std::string::npos || close < open + 2 ||
      p.find('{', open + 1) != std::string::npos || p.find('}', close + 1) != std::string::npos) {
    error = "the passage needs one {time phrase}";
    return false;
  }
  if (fields[2].empty() || fields[4].empty()) {
    error = "a passage needs its book's title and a source";
    return false;
  }
  if (fields.size() == 6 && fields[5].empty()) {
    error = "the translator field is empty";
    return false;
  }
  out = Record{h * 60 + m, p, fields[2], fields[3], fields[4], fields.size() == 6 ? fields[5] : std::string()};
  return true;
}

// ---- Words and lines ----

struct Run {
  std::string text;
  Style style;
};
using Word = std::vector<Run>;  // runs with no space between
using Line = std::vector<Word>;

// The words of `text` split at spaces, in `style`; a passage's braces set
// what they enclose in bold and are dropped.
inline std::vector<Word> words(const std::string& text, const Style style, const bool braces = false) {
  std::vector<Word> out;
  Word word;
  Run run{"", style};
  bool bold = false;
  const auto endRun = [&] {
    if (!run.text.empty()) word.push_back(run);
    run = Run{"", bold ? Style::BOLD : style};
  };
  const auto endWord = [&] {
    endRun();
    if (!word.empty()) out.push_back(word);
    word.clear();
  };
  for (const char c : text) {
    if (c == ' ') {
      endWord();
    } else if (braces && (c == '{' || c == '}')) {
      endRun();
      bold = c == '{';
      run.style = bold ? Style::BOLD : style;
    } else {
      run.text += c;
    }
  }
  endWord();
  return out;
}

// What a Measure gives: advance(style, size, text), the pen's travel over
// text as the renderer draws it; lineHeight(size).
template <typename Measure>
int wordWidth(const Word& w, const int size, const Measure& m) {
  int width = 0;
  for (const Run& r : w) width += m.advance(r.style, size, r.text);
  return width;
}

template <typename Measure>
int lineWidth(const Line& line, const int size, const Measure& m) {
  int width = 0;
  for (size_t i = 0; i < line.size(); ++i) {
    if (i > 0) width += m.advance(Style::REGULAR, size, " ");
    width += wordWidth(line[i], size, m);
  }
  return width;
}

// Greedy lines no wider than `width`. False when one word alone is wider.
template <typename Measure>
bool wrap(const std::vector<Word>& ws, const int size, const int width, const Measure& m, std::vector<Line>& out) {
  out.clear();
  const int space = m.advance(Style::REGULAR, size, " ");
  Line line;
  int used = 0;
  for (const Word& w : ws) {
    const int ww = wordWidth(w, size, m);
    if (ww > width) return false;
    if (!line.empty() && used + space + ww > width) {
      out.push_back(line);
      line.clear();
      used = 0;
    }
    used += (line.empty() ? 0 : space) + ww;
    line.push_back(w);
  }
  if (!line.empty()) out.push_back(line);
  return true;
}

// ---- A passage's page ----

struct Layout {
  bool fits = false;
  int size = 0;  // the passage's
  std::vector<Line> passage;
  std::vector<Line> title;   // "— Title", italic
  std::vector<Line> author;  // regular
  int height = 0;
  int top = 0;  // the passage's first line, the block centred in the room
};

// The largest passage size whose page fits the room; fits is false when not
// even the smallest does, or a word is wider than the page.
template <typename Measure>
Layout layout(const Record& r, const Measure& m) {
  Layout l;
  std::vector<Word> title = words("\xE2\x80\x94 " + r.title, Style::ITALIC);  // em dash
  if (!title.empty()) title.front().front().style = Style::REGULAR;
  if (!wrap(title, ATTRIBUTION_SIZE, TEXT_WIDTH, m, l.title)) return Layout{};
  if (!r.author.empty() && !wrap(words(r.author, Style::REGULAR), ATTRIBUTION_SIZE, TEXT_WIDTH, m, l.author)) {
    return Layout{};
  }
  const int attribution =
      ATTRIBUTION_GAP + static_cast<int>(l.title.size() + l.author.size()) * m.lineHeight(ATTRIBUTION_SIZE);
  const std::vector<Word> passage = words(r.passage, Style::REGULAR, true);
  for (const int size : PASSAGE_SIZES) {
    if (!wrap(passage, size, TEXT_WIDTH, m, l.passage)) continue;
    l.size = size;
    l.height = static_cast<int>(l.passage.size()) * m.lineHeight(size) + attribution;
    if (l.height <= ROOM) {
      l.fits = true;
      break;
    }
  }
  l.top = TOP + (l.fits ? (ROOM - l.height) / 2 : 0);
  return l;
}

// ---- The time in words, for a slot with no passage ----

struct TimeWords {
  std::string time;  // "A quarter past ten"
  std::string part;  // "in the evening"; empty for midnight and noon
};

inline TimeWords timeInWords(const int minuteOfDay) {
  static const char* const HOURS[12] = {"twelve", "one",   "two",   "three", "four", "five",
                                        "six",    "seven", "eight", "nine",  "ten",  "eleven"};
  static const char* const NUMBERS[30] = {"",
                                          "one",
                                          "two",
                                          "three",
                                          "four",
                                          "five",
                                          "six",
                                          "seven",
                                          "eight",
                                          "nine",
                                          "ten",
                                          "eleven",
                                          "twelve",
                                          "thirteen",
                                          "fourteen",
                                          "a quarter",
                                          "sixteen",
                                          "seventeen",
                                          "eighteen",
                                          "nineteen",
                                          "twenty",
                                          "twenty-one",
                                          "twenty-two",
                                          "twenty-three",
                                          "twenty-four",
                                          "twenty-five",
                                          "twenty-six",
                                          "twenty-seven",
                                          "twenty-eight",
                                          "twenty-nine"};
  const int m = ((minuteOfDay % 1440) + 1440) % 1440;
  const int hour = m / 60;
  const int minute = m % 60;
  const int named = minute <= 30 ? hour : (hour + 1) % 24;  // "past" this hour, or "to" the next
  const std::string hourName = named == 0 ? "midnight" : named == 12 ? "noon" : HOURS[named % 12];
  std::string time;
  if (minute == 0) {
    time = named == 0 || named == 12 ? hourName
                                     : hourName +
                                           " o\xE2\x80\x99"
                                           "clock";
  } else if (minute == 30) {
    time = "half past " + hourName;
  } else {
    const int n = minute < 30 ? minute : 60 - minute;
    const char* way = minute < 30 ? " past " : " to ";
    const std::string count = NUMBERS[n];
    const bool bare = n % 5 == 0;  // "ten past", "a quarter to"; else "seven minutes past"
    time = count + (bare ? "" : n == 1 ? " minute" : " minutes") + way + hourName;
  }
  time[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(time[0])));
  std::string part;
  if (named != 0 && named != 12) {
    part = named < 12 ? "in the morning" : named < 18 ? "in the afternoon" : named < 21 ? "in the evening" : "at night";
  }
  return TimeWords{time, part};
}

// The time in words, set as a page: each line centred.
struct WordsLayout {
  bool fits = false;
  std::vector<Line> time;  // bold, WORDS_SIZE
  std::vector<Line> part;  // regular, PART_SIZE
  int top = 0;
};

template <typename Measure>
WordsLayout wordsLayout(const TimeWords& w, const Measure& m) {
  WordsLayout l;
  if (!wrap(words(w.time, Style::BOLD), WORDS_SIZE, TEXT_WIDTH, m, l.time)) return WordsLayout{};
  if (!w.part.empty() && !wrap(words(w.part, Style::REGULAR), PART_SIZE, TEXT_WIDTH, m, l.part)) return WordsLayout{};
  const int height = static_cast<int>(l.time.size()) * m.lineHeight(WORDS_SIZE) +
                     (l.part.empty() ? 0 : WORDS_GAP + static_cast<int>(l.part.size()) * m.lineHeight(PART_SIZE));
  l.fits = height <= ROOM;
  l.top = TOP + std::max(0, (ROOM - height) / 2);
  return l;
}

}  // namespace literary_type
