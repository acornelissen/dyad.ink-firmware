#pragma once

#include <algorithm>
#include <cstddef>
#include <string_view>
#include <vector>

// dip-q1f.28: panel B's view of a highlight being made, the selected text in
// large type with its word count under it.
namespace highlight_preview {

inline bool isSpace(const char c) { return c == ' ' || c == '\n' || c == '\t' || c == '\r'; }

// Words as the reader sees them in the selected text: runs between spaces and
// line breaks. A word hyphenated across lines is one word here.
inline int countWords(const std::string_view text) {
  int words = 0;
  bool inWord = false;
  for (const char c : text) {
    if (isSpace(c)) {
      inWord = false;
    } else if (!inWord) {
      inWord = true;
      ++words;
    }
  }
  return words;
}

// `text` in lines no wider than `width`, a new line for each paragraph ('\n').
// `measure(std::string_view)` is a run's width; a line is its words' widths
// plus `spaceWidth` between them. A word wider than the line (a run of Chinese
// or Japanese) is cut at a codepoint.
template <typename Measure>
std::vector<std::string_view> wrap(const std::string_view text, const int width, const int spaceWidth,
                                   Measure&& measure) {
  std::vector<std::string_view> lines;
  size_t paragraphStart = 0;
  while (paragraphStart <= text.size()) {
    size_t paragraphEnd = text.find('\n', paragraphStart);
    if (paragraphEnd == std::string_view::npos) paragraphEnd = text.size();
    size_t lineStart = std::string_view::npos;
    size_t lineEnd = 0;
    int lineWidth = 0;
    size_t pos = paragraphStart;
    while (pos < paragraphEnd) {
      while (pos < paragraphEnd && isSpace(text[pos])) ++pos;
      if (pos == paragraphEnd) break;
      size_t end = pos;
      while (end < paragraphEnd && !isSpace(text[end])) ++end;
      int wordWidth = measure(text.substr(pos, end - pos));
      if (lineStart != std::string_view::npos && lineWidth + spaceWidth + wordWidth <= width) {
        lineEnd = end;
        lineWidth += spaceWidth + wordWidth;
        pos = end;
        continue;
      }
      if (lineStart != std::string_view::npos) {
        lines.push_back(text.substr(lineStart, lineEnd - lineStart));
        lineStart = std::string_view::npos;
      }
      // Too wide alone: keep the longest codepoint prefix that fits (at least one).
      size_t take = end;
      while (wordWidth > width && take > pos + 1) {
        do {
          --take;
        } while (take > pos + 1 && (static_cast<unsigned char>(text[take]) & 0xC0) == 0x80);
        wordWidth = measure(text.substr(pos, take - pos));
      }
      lineStart = pos;
      lineEnd = take;
      lineWidth = wordWidth;
      pos = take;
    }
    if (lineStart != std::string_view::npos) lines.push_back(text.substr(lineStart, lineEnd - lineStart));
    paragraphStart = paragraphEnd + 1;
  }
  return lines;
}

// Which lines show when `total` do not fit in `room`: the first `head`, a gap
// line, then the last `tail`, so both ends of the selection stay in view.
struct Window {
  size_t head = 0;
  size_t tail = 0;
  bool gap = false;
};

inline constexpr size_t HEAD_LINES = 2;

inline Window fitLines(const size_t total, const size_t room) {
  if (total <= room) return {total, 0, false};
  if (room < 3) return {room, 0, false};
  const size_t head = std::min(HEAD_LINES, (room - 1) / 2);
  return {head, room - 1 - head, true};
}

}  // namespace highlight_preview
