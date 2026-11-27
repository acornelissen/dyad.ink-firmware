#pragma once

#include <Utf8.h>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

#include "JacketPattern.h"
#include "clock_band.h"
#include "pet.h"

// dip-q1f.34: the jacket's type. The title, flush left in bold on white under
// the rule, at the largest face that sets it in MAX_TITLE_LINES lines; the
// author on one line under it, a size down if it needs it. The block sits on
// TEXT_BOTTOM, clear of the clock band and of the cover pet standing on it,
// and the pattern field takes what is left above. Book metadata is untrusted:
// tidied and capped first.
namespace jacket {

constexpr int MARGIN = 24;
constexpr int TEXT_WIDTH = WIDTH - 2 * MARGIN;
constexpr int MAX_TITLE_LINES = 4;
constexpr size_t MAX_TEXT_BYTES = 256;
// A change to TEXT_BOTTOM, or to the band's or pet's rows behind it, changes
// cached jackets: bump DESIGN (JacketPattern.h).
constexpr int TEXT_BOTTOM = CLOCK_BAND_FIRST_ROW - PET_ROWS * PET_SCALE - 6;  // 396
constexpr int RULE_TO_TITLE = 4;                                              // rule to the title's first line box
constexpr int TITLE_TO_AUTHOR = 6;                                            // last title line box to the author's
constexpr char ELLIPSIS[] = "\xE2\x80\xA6";

// The next code point of `text` from `pos`, which it moves on, decoded as the
// renderer decodes it (utf8NextCodepoint): a malformed, overlong, surrogate or
// out-of-range sequence reads as U+FFFD. `text` holds no NUL (tidy); one would
// be stepped over, so no caller can stand still on it.
inline uint32_t nextCodepoint(const std::string& text, size_t& pos) {
  const auto* cursor = reinterpret_cast<const unsigned char*>(text.c_str()) + pos;
  const uint32_t cp = utf8NextCodepoint(&cursor);
  const auto next = static_cast<size_t>(cursor - reinterpret_cast<const unsigned char*>(text.c_str()));
  pos = next > pos ? next : pos + 1;
  return cp;
}

// One line of text: control characters and whitespace runs as one space, the
// ends trimmed, capped at MAX_TEXT_BYTES on a character boundary.
inline std::string tidy(const std::string& text) {
  std::string out;
  out.reserve(text.size() < MAX_TEXT_BYTES ? text.size() : MAX_TEXT_BYTES);
  bool capped = false;
  for (const char c : text) {
    const bool space = static_cast<unsigned char>(c) <= ' ' || c == 0x7F;
    if (space && (out.empty() || out.back() == ' ')) continue;
    if (out.size() == MAX_TEXT_BYTES) {
      capped = true;
      break;
    }
    out.push_back(space ? ' ' : c);
  }
  if (capped) {
    // Drop a character the cap cut short.
    size_t lead = out.size();
    while (lead > 0 && (static_cast<unsigned char>(out[lead - 1]) & 0xC0) == 0x80) --lead;
    if (lead > 0 && static_cast<unsigned char>(out[lead - 1]) >= 0xC0) {
      const unsigned char first = static_cast<unsigned char>(out[lead - 1]);
      const size_t length = (first & 0xE0) == 0xC0 ? 2 : (first & 0xF0) == 0xE0 ? 3 : 4;
      if (out.size() - (lead - 1) < length) out.resize(lead - 1);
    }
  }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}

// The title to set: the book's, or its file name without the extension (and
// with underscores as spaces) when it has none.
inline std::string shownTitle(const std::string& title, const std::string& bookPath) {
  std::string shown = tidy(title);
  if (!shown.empty()) return shown;
  const size_t slash = bookPath.find_last_of('/');
  std::string name = bookPath.substr(slash == std::string::npos ? 0 : slash + 1);
  const size_t dot = name.find_last_of('.');
  if (dot != std::string::npos && dot > 0) name.resize(dot);
  for (char& c : name) {
    if (c == '_') c = ' ';
  }
  return tidy(name);
}

// The share of a line's characters (spaces and combining marks aside) the
// face must draw for the line to be set: below it, the line is left off, so a
// title in a script the faces lack never leaves a stump of stray letters.
constexpr int MIN_DRAWABLE_PERCENT = 50;

// `text` without the characters the face cannot draw (which it would draw as
// replacement boxes), malformed bytes and the marks over a removed character,
// tidied; empty when fewer than MIN_DRAWABLE_PERCENT of its characters remain.
template <typename CanDraw>
std::string drawablePart(const std::string& text, CanDraw canDraw) {
  std::string kept;
  kept.reserve(text.size());
  int characters = 0, drawn = 0;
  bool baseKept = false;
  size_t pos = 0;
  while (pos < text.size()) {
    const size_t start = pos;
    const uint32_t cp = nextCodepoint(text, pos);
    const bool mark = utf8IsCombiningMark(cp);
    const bool draws = cp != REPLACEMENT_GLYPH && (cp == ' ' || canDraw(cp));
    if (cp != ' ' && !mark) {
      ++characters;
      baseKept = draws;
      if (draws) ++drawn;
    } else if (cp == ' ') {
      baseKept = false;
    }
    if (draws && (!mark || baseKept)) kept.append(text, start, pos - start);
  }
  if (drawn == 0 || drawn * 100 < characters * MIN_DRAWABLE_PERCENT) return std::string();
  return tidy(kept);
}

namespace detail {
enum class Join : uint8_t { Space, AddedHyphen, OwnHyphen };  // how a line runs on to the next
struct Line {
  std::string text;
  Join join = Join::Space;
};

// End of the longest prefix of `word` that `fits` (which must hold for every
// shorter prefix too), at a code point boundary with its combining marks; at
// least one character.
template <typename Fits>
size_t widestPrefix(const std::string& word, Fits fits) {
  size_t best = 0, pos = 0;
  while (pos < word.size()) {
    size_t next = pos;
    nextCodepoint(word, next);
    while (next < word.size()) {
      size_t after = next;
      if (!utf8IsCombiningMark(nextCodepoint(word, after))) break;
      next = after;
    }
    if (best > 0 && !fits(word.substr(0, next))) break;
    best = next;
    pos = next;
  }
  return best;
}

// Greedy wrap at `maxWidth`. A word wider than the line breaks after its own
// last hyphen that fits, or else with an added hyphen, only when `breakWords`;
// otherwise such a word fails the wrap (an empty result).
template <typename Width>
std::vector<Line> wrap(const std::string& text, const int maxWidth, const bool breakWords, Width width) {
  std::vector<Line> lines;
  lines.reserve(MAX_TITLE_LINES + 1);
  std::string current;
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find(' ', start);
    if (end == std::string::npos) end = text.size();
    std::string word = text.substr(start, end - start);
    start = end + 1;
    if (word.empty()) continue;
    const std::string joined = current.empty() ? word : current + " " + word;
    if (width(joined) <= maxWidth) {
      current = joined;
      continue;
    }
    if (!current.empty()) lines.push_back({current, Join::Space});
    current.clear();
    while (width(word) > maxWidth) {
      if (!breakWords) return {};
      // The word's last own hyphen that fits: prefixes only widen, so the walk
      // stops at the first that does not, one measure per hyphen on the line.
      size_t own = 0;
      for (size_t h = word.find('-', 1); h != std::string::npos && h + 1 < word.size(); h = word.find('-', h + 1)) {
        if (width(word.substr(0, h + 1)) > maxWidth) break;
        own = h + 1;
      }
      if (own > 0) {
        lines.push_back({word.substr(0, own), Join::OwnHyphen});
        word.erase(0, own);
        continue;
      }
      const size_t cut = widestPrefix(word, [&](const std::string& part) { return width(part + "-") <= maxWidth; });
      lines.push_back({word.substr(0, cut) + "-", Join::AddedHyphen});
      word.erase(0, cut);
    }
    current = word;
  }
  if (!current.empty()) lines.push_back({current, Join::Space});
  return lines;
}
}  // namespace detail

// `text` on one line of `maxWidth`: whole, or cut behind an ellipsis, at a
// word's end when one leaves something before it.
template <typename Width>
std::string fitLine(const std::string& text, const int maxWidth, Width width) {
  if (width(text) <= maxWidth) return text;
  const auto fits = [&](const std::string& part) {
    std::string trimmed = part;
    while (!trimmed.empty() && trimmed.back() == ' ') trimmed.pop_back();
    return width(trimmed + ELLIPSIS) <= maxWidth;
  };
  size_t cut = 0;
  for (size_t space = text.find(' '); space != std::string::npos; space = text.find(' ', space + 1)) {
    if (!fits(text.substr(0, space))) break;
    cut = space;
  }
  if (cut == 0) cut = detail::widestPrefix(text, fits);
  std::string out = text.substr(0, cut);
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out + ELLIPSIS;
}

struct LineFit {
  int size = 0;  // index into the caller's faces, largest first
  std::string line;
};

// `text` on one line of TEXT_WIDTH in the largest of `sizes` faces that sets
// it whole; else in the smallest, cut behind an ellipsis (fitLine).
template <typename Width>
LineFit fitOneLine(const std::string& text, const int sizes, Width width) {
  LineFit fit;
  if (text.empty() || sizes < 1) return fit;
  for (int size = 0; size < sizes; ++size) {
    if (width(size, text) <= TEXT_WIDTH) {
      fit.size = size;
      fit.line = text;
      return fit;
    }
  }
  fit.size = sizes - 1;
  fit.line = fitLine(text, TEXT_WIDTH, [&](const std::string& t) { return width(fit.size, t); });
  return fit;
}

struct TitleFit {
  int size = 0;  // index into the caller's faces, largest first
  std::vector<std::string> lines;
};

// The title in at most MAX_TITLE_LINES lines of TEXT_WIDTH, in the largest of
// `sizes` faces (0 the largest) that sets it without breaking a word; else the
// largest that does with only the words wider than a line broken; else the
// smallest, its last line cut behind an ellipsis. `width(size, text)` is the
// text's width in pixels in face `size`.
template <typename Width>
TitleFit fitTitle(const std::string& title, const int sizes, Width width) {
  TitleFit fit;
  if (title.empty() || sizes < 1) return fit;
  for (const bool breakWords : {false, true}) {
    for (int size = 0; size < sizes; ++size) {
      const auto measure = [&](const std::string& text) { return width(size, text); };
      const auto lines = detail::wrap(title, TEXT_WIDTH, breakWords, measure);
      if (lines.empty() || lines.size() > MAX_TITLE_LINES) continue;
      fit.size = size;
      fit.lines.reserve(lines.size());
      for (const auto& line : lines) fit.lines.push_back(line.text);
      return fit;
    }
  }
  fit.size = sizes - 1;
  const auto measure = [&](const std::string& text) { return width(fit.size, text); };
  const auto lines = detail::wrap(title, TEXT_WIDTH, true, measure);
  fit.lines.reserve(MAX_TITLE_LINES);
  for (size_t i = 0; i < lines.size() && i + 1 < MAX_TITLE_LINES; ++i) fit.lines.push_back(lines[i].text);
  // The rest of the title runs on in the last line, broken words rejoined.
  std::string rest;
  for (size_t i = MAX_TITLE_LINES - 1; i < lines.size(); ++i) {
    const auto& line = lines[i];
    if (line.join == detail::Join::AddedHyphen) {
      rest += line.text.substr(0, line.text.size() - 1);
    } else {
      rest += line.text;
      if (line.join == detail::Join::Space) rest += ' ';
    }
  }
  while (!rest.empty() && rest.back() == ' ') rest.pop_back();
  if (!rest.empty()) fit.lines.push_back(fitLine(rest, TEXT_WIDTH, measure));
  return fit;
}

// Where the parts go, in frame rows. The type's rows are line boxes, tops
// given to the renderer.
struct Layout {
  int fieldRows = HEIGHT;  // pattern rows (artRow); HEIGHT for the pattern alone
  int titleTop = 0;        // the first title line's top
  int authorTop = 0;       // the author line's top, when there is one
};

// Stacks the block up from TEXT_BOTTOM: `titleLines` lines `titleLeading`
// apart, the last `titleLineHeight` tall, then the author's line,
// `authorLineHeight` tall, when `author`. With neither, the pattern alone.
inline Layout place(const int titleLines, const int titleLeading, const int titleLineHeight, const bool author,
                    const int authorLineHeight) {
  Layout layout;
  if (titleLines <= 0 && !author) return layout;
  int top = TEXT_BOTTOM;
  if (author) {
    top -= authorLineHeight;
    layout.authorTop = top;
    if (titleLines > 0) top -= TITLE_TO_AUTHOR;
  }
  if (titleLines > 0) {
    top -= (titleLines - 1) * titleLeading + titleLineHeight;
    layout.titleTop = top;
  }
  layout.fieldRows = top - RULE_TO_TITLE - RULE_ROWS - RULE_GAP;
  return layout;
}

// The title's line spacing: tighter than the face's, as display type is set,
// yet an accented capital clears a descender above it (Noto Sans Bold 14-18).
constexpr int leading(const int lineHeight) { return lineHeight - lineHeight / 10; }

// A jacket as drawn: the art rows from `pattern` (artRow), the type's lines at
// their line box tops.
struct Plan {
  Pattern pattern;  // anchored at layout.fieldRows
  Layout layout;
  int titleSize = 0;
  int titleLeading = 0;
  std::vector<std::string> titleLines;
  int authorSize = 0;
  std::string author;  // one line; empty for none
};

// The jacket for a book. `faces` stands for the faces, largest first:
//   int titleSizes(), authorSizes();
//   bool canDrawTitle(uint32_t cp), canDrawAuthor(uint32_t cp);
//   int titleWidth(int size, const std::string&), authorWidth(...);
//   int titleLineHeight(int size), authorLineHeight(int size).
// Characters the faces lack are dropped (drawablePart). The pattern comes from
// the whole title (or the file name in its place), even when it is left off.
template <typename Faces>
Plan plan(const std::string& title, const std::string& author, const std::string& bookPath, const Faces& faces) {
  Plan out;
  const std::string shown = shownTitle(title, bookPath);
  const std::string settable = faces.titleSizes() > 0
                                   ? drawablePart(shown, [&faces](const uint32_t cp) { return faces.canDrawTitle(cp); })
                                   : std::string();
  if (!settable.empty()) {
    auto fit = fitTitle(settable, faces.titleSizes(),
                        [&faces](const int size, const std::string& text) { return faces.titleWidth(size, text); });
    out.titleSize = fit.size;
    out.titleLines = std::move(fit.lines);
  }
  const std::string byline =
      faces.authorSizes() > 0
          ? drawablePart(tidy(author), [&faces](const uint32_t cp) { return faces.canDrawAuthor(cp); })
          : std::string();
  if (!byline.empty()) {
    auto fit = fitOneLine(byline, faces.authorSizes(),
                          [&faces](const int size, const std::string& text) { return faces.authorWidth(size, text); });
    out.authorSize = fit.size;
    out.author = std::move(fit.line);
  }
  const int lineHeight = out.titleLines.empty() ? 0 : faces.titleLineHeight(out.titleSize);
  out.titleLeading = leading(lineHeight);
  out.layout = place(static_cast<int>(out.titleLines.size()), out.titleLeading, lineHeight, !out.author.empty(),
                     out.author.empty() ? 0 : faces.authorLineHeight(out.authorSize));
  out.pattern = anchoredAt(choose(seedOf(shown)), out.layout.fieldRows);
  return out;
}

}  // namespace jacket
