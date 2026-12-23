#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "SpreadLayout.h"

// dip-gya: Look up's entry on the other panel. While a word is being picked on
// one panel, the other shows the dictionary entry for the selection once it
// has rested REST_MS on screen: which panel is which, when the entry is due,
// and how it fits the panel.
namespace lookup_peek {

// Keep the two pages before the visible pair. At a staggered chapter
// ending the page held on the other panel can precede the reading page.
constexpr int firstPage(const uint16_t page, const uint16_t count, const bool staggered) {
  const auto shown = spread::shownPages(page, count, staggered);
  const int first = shown.b == spread::NONE ? shown.a : std::min(shown.a, shown.b);
  return std::max(0, first - 2);
}

// Counted from when the highlight is on screen, after its panel's refresh, not
// from the key: the refresh takes about as long, so a count from the key would
// look up on nearly every step (Albert, 2026-12-08).
constexpr uint32_t REST_MS = 400;
constexpr uint32_t NOTHING_DUE = UINT32_MAX;

// On a spread each page is picked on the panel that shows it, and the entry
// shows on the other (Albert, 2026-12-08). Off a spread (one page, or panel B
// holding the companion, Word notes or a pinned page) the word is picked on
// panel A and the entry shows on panel B.
enum class Panel : uint8_t { A, B };

inline Panel other(const Panel panel) { return panel == Panel::A ? Panel::B : Panel::A; }

// The panel that shows `page` of the book's spreads: even pages on the first in
// reading order, odd pages on the other, for whole and staggered turns alike
// (SpreadLayout.h); `mirrored` when panel B is read first (dip-2hi.9).
inline Panel selectionPanel(const bool onSpread, const bool mirrored, const int page) {
  if (!onSpread) return Panel::A;
  return (page % 2 == 0) != mirrored ? Panel::A : Panel::B;
}

// Look up reopened on a page shown on panel B would leave panel A as it was
// (a menu, the definition screen) until the entry is drawn there. It keeps the
// spread only if panel A still shows the reader's page; otherwise the word is
// picked on panel A, as off a spread.
inline bool keepsSpread(const bool mirrored, const int firstFramePage, const bool panelAShowsSpread) {
  return panelAShowsSpread || selectionPanel(true, mirrored, firstFramePage) == Panel::A;
}

// Where the entry was drawn, so a refresh of that panel by something else
// (the selection crossing onto it, a screen opened above, night mode) is noticed.
struct EntryOnPanel {
  bool shown = false;
  Panel panel = Panel::B;
  uint32_t refreshes = 0;  // that panel's refresh count once the entry was started

  void drew(const Panel on, const uint32_t count) {
    shown = true;
    panel = on;
    refreshes = count;
  }

  // True once when the entry's panel has refreshed since.
  bool paintedOver(const uint32_t refreshesA, const uint32_t refreshesB) {
    if (!shown || (panel == Panel::A ? refreshesA : refreshesB) == refreshes) return false;
    shown = false;
    return true;
  }
};

// While the entry's panel still refreshes, how soon to look again: the loop
// idles in between rather than spin, and light sleep is refused meanwhile anyway.
constexpr uint32_t BUSY_RETRY_MS = 50;

// The dictionary as the panel holds it.
enum class Source : uint8_t { Closed, Ready, NeedsIndex, Failed };

// What a pass does for the shown selection. Each is one pass, so a key
// pressed between them is seen before the next; drawing waits for the entry's
// panel to finish its last refresh.
enum class Step : uint8_t {
  None,
  Open,            // open the dictionary
  LookUp,          // look the selection up; Draw shows the result next pass
  Draw,            // turn the result into text, lay it out and draw it
  ShowTooLong,     // past the clipping limit: Confirm would not look it up either
  ShowNeedsIndex,  // a search without the index would block the keys for seconds
  ShowFailed,      // the dictionary would not open
};

class Plan {
 public:
  void shown(const uint32_t now, const bool fits) {
    since = now;
    waitMs = REST_MS;
    pending = true;
    known = true;
    lookedUp = false;  // a result found for the last selection is not drawn
    restEnded = false;
    this->fits = fits;
  }

  // The selection's panel is still refreshing its frame: the rest starts over,
  // so it counts from when the highlight is on screen.
  void framePending(const uint32_t now) {
    if (pending && !restEnded) since = now;
  }

  // The entry's panel was painted over (the selection crossing onto it, a
  // screen opened above this one, night mode): show the selection's entry or
  // message again, without another rest. A selection still resting keeps its
  // rest.
  void paintedOver(const uint32_t now) {
    onPanel = OnPanel::Other;
    if (!known || pending) return;
    since = now;
    waitMs = 0;
    pending = true;
    lookedUp = false;
  }

  // The draw step just returned did not start (a key went down first): do it
  // on a later pass, with the result already looked up.
  void deferred(const uint32_t now) {
    since = now;
    waitMs = 0;
    pending = true;
    restEnded = true;
    lookedUp = lastDraw == Step::Draw;
    onPanel = OnPanel::Other;
  }

  uint32_t msUntilDue(const uint32_t now, const bool panelBusy) const {
    if (!pending) return NOTHING_DUE;
    const uint32_t elapsed = now - since;
    if (elapsed < waitMs) return waitMs - elapsed;
    return panelBusy ? BUSY_RETRY_MS : 0;
  }

  // One step at most a pass, and none while a key is down: the key goes first.
  // `entryPanelBusy`: the panel the entry goes to is still refreshing.
  Step next(const uint32_t now, const bool keyDown, const Source source, const bool entryPanelBusy) {
    if (!pending || keyDown || now - since < waitMs) return Step::None;
    restEnded = true;
    if (!fits) return message(OnPanel::TooLong, Step::ShowTooLong, entryPanelBusy);
    switch (source) {
      case Source::Closed:
        return Step::Open;
      case Source::NeedsIndex:
        return message(OnPanel::NeedsIndex, Step::ShowNeedsIndex, entryPanelBusy);
      case Source::Failed:
        return message(OnPanel::Failed, Step::ShowFailed, entryPanelBusy);
      case Source::Ready:
        break;
    }
    if (!lookedUp) {
      lookedUp = true;
      return Step::LookUp;
    }
    if (entryPanelBusy) return Step::None;
    lookedUp = false;
    pending = false;
    onPanel = OnPanel::Entry;
    lastDraw = Step::Draw;
    return Step::Draw;
  }

 private:
  // What this plan last drew on the entry's panel, so a fixed message is drawn once.
  enum class OnPanel : uint8_t { Other, Entry, TooLong, NeedsIndex, Failed };

  Step message(const OnPanel kind, const Step step, const bool entryPanelBusy) {
    if (onPanel == kind) {
      pending = false;
      return Step::None;
    }
    if (entryPanelBusy) return Step::None;
    onPanel = kind;
    pending = false;
    lastDraw = step;
    return step;
  }

  uint32_t since = 0;
  uint32_t waitMs = REST_MS;
  bool pending = false;
  bool known = false;  // a selection has been shown
  bool fits = true;
  bool lookedUp = false;
  bool restEnded = false;
  Step lastDraw = Step::None;  // the last draw step returned, for deferred()
  OnPanel onPanel = OnPanel::Other;
};

// More than either panel holds in any orientation; the rest is not laid out.
constexpr size_t MAX_TEXT_BYTES = 3 * 1024;
// Longest run measured at once, as the definition screen's (a run with no
// spaces, in Chinese or Japanese, is split at this length).
constexpr size_t MAX_TOKEN_BYTES = 191;
// Starts a headword's label line (DICTIONARY_PLAIN_HEADWORD_MARKER).
constexpr char HEADING_MARKER = '\x01';

struct Line {
  std::string_view text;
  bool bold = false;
  bool gapBefore = false;  // half a line, for the blank lines before it
};

struct Layout {
  std::vector<Line> lines;
  bool cut = false;  // there was more than fits: the last line ends in an ellipsis
};

inline bool isContinuation(const char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }

// The longest prefix of `text` of at most `maxBytes` that ends between codepoints.
inline size_t utf8Prefix(const std::string_view text, const size_t maxBytes) {
  if (text.size() <= maxBytes) return text.size();
  size_t end = maxBytes;
  while (end > 0 && isContinuation(text[end])) --end;
  return end;
}

// `text` (plain, paragraphs split by '\n') in lines no wider than `width`, as
// many as fit in `room` lines; a gap for blank lines takes half a line.
// `measure(run, bold)` is a run's width; a line is its words' widths plus
// `spaceWidth` between them. Work stops where the room ends, so a long entry
// costs what fits, not its length.
template <typename Measure>
Layout layOut(std::string_view text, const int width, const int spaceWidth, const int room, Measure&& measure) {
  constexpr size_t NONE = std::string_view::npos;
  const auto isSpace = [](const char c) { return c == ' ' || c == '\t' || c == '\r'; };
  Layout out;
  out.lines.reserve(static_cast<size_t>(std::max(room, 0)));
  const size_t kept = utf8Prefix(text, MAX_TEXT_BYTES);
  const bool truncated = kept < text.size();
  text = text.substr(0, kept);
  const int budget = 2 * std::max(room, 0);  // in half lines
  int used = 0;
  bool gap = false;
  const auto fits = [&] { return used + 2 + (gap ? 1 : 0) <= budget; };
  const auto add = [&](const std::string_view line, const bool bold) {
    if (!fits()) {
      out.cut = true;
      return false;
    }
    out.lines.push_back({line, bold, gap});
    used += 2 + (gap ? 1 : 0);
    gap = false;
    return true;
  };

  for (size_t start = 0; start <= text.size();) {
    size_t end = text.find('\n', start);
    if (end == NONE) end = text.size();
    std::string_view paragraph = text.substr(start, end - start);
    start = end + 1;
    bool bold = false;
    if (!paragraph.empty() && paragraph.front() == HEADING_MARKER) {
      bold = true;
      paragraph.remove_prefix(1);
    }
    size_t lineStart = NONE;
    size_t lineEnd = 0;
    int lineWidth = 0;
    size_t pos = 0;
    while (true) {
      while (pos < paragraph.size() && isSpace(paragraph[pos])) ++pos;
      if (pos == paragraph.size()) break;
      size_t tokenEnd = pos;
      while (tokenEnd < paragraph.size() && !isSpace(paragraph[tokenEnd]) && tokenEnd - pos < MAX_TOKEN_BYTES) {
        ++tokenEnd;
      }
      while (tokenEnd - pos > 1 && tokenEnd < paragraph.size() && isContinuation(paragraph[tokenEnd])) --tokenEnd;
      int tokenWidth = measure(paragraph.substr(pos, tokenEnd - pos), bold);
      if (lineStart != NONE && lineWidth + spaceWidth + tokenWidth <= width) {
        lineEnd = tokenEnd;
        lineWidth += spaceWidth + tokenWidth;
        pos = tokenEnd;
        continue;
      }
      if (lineStart != NONE && !add(paragraph.substr(lineStart, lineEnd - lineStart), bold)) return out;
      // Checked before the cut below, which measures each shorter prefix.
      if (!fits()) {
        out.cut = true;
        return out;
      }
      // Too wide alone: the longest codepoint prefix that fits, found by halving
      // (at least one codepoint).
      size_t take = tokenEnd;
      if (tokenWidth > width) {
        size_t fitEnd = pos + 1;
        while (fitEnd < tokenEnd && isContinuation(paragraph[fitEnd])) ++fitEnd;
        int fitWidth = -1;  // not measured: one codepoint is taken however wide
        size_t tooWide = tokenEnd;
        while (true) {
          size_t middle = fitEnd + (tooWide - fitEnd) / 2;
          while (middle > fitEnd && isContinuation(paragraph[middle])) --middle;
          if (middle <= fitEnd) break;
          const int middleWidth = measure(paragraph.substr(pos, middle - pos), bold);
          if (middleWidth <= width) {
            fitEnd = middle;
            fitWidth = middleWidth;
          } else {
            tooWide = middle;
          }
        }
        take = fitEnd;
        tokenWidth = fitWidth >= 0 ? fitWidth : measure(paragraph.substr(pos, take - pos), bold);
      }
      lineStart = pos;
      lineEnd = take;
      lineWidth = tokenWidth;
      pos = take;
    }
    if (lineStart != NONE) {
      if (!add(paragraph.substr(lineStart, lineEnd - lineStart), bold)) return out;
    } else if (!out.lines.empty()) {  // a blank paragraph
      gap = true;
    }
  }
  out.cut = out.cut || truncated;
  return out;
}

}  // namespace lookup_peek
