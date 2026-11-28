#pragma once

#include <cstddef>
#include <cstring>

// The sentence a selection sits in, as a range of a page's words: back to
// just after a word that ends a sentence, forward to one that does, never
// across a paragraph start, and at most `maxWords` words either side. Only
// the punctuation is read, so an abbreviation such as "Mr." ends a sentence.
namespace sentence_span {

struct Span {
  int first;
  int last;
};

// Whether a word ends a sentence: its last character, past any closing quotes
// and brackets, is '.', '!', '?' or an ellipsis.
inline bool endsSentence(const char* word) {
  if (word == nullptr) return false;
  size_t n = strlen(word);
  const auto byte = [word](const size_t i) { return static_cast<unsigned char>(word[i]); };
  while (n > 0) {
    const unsigned char c = byte(n - 1);
    if (c == '"' || c == '\'' || c == ')' || c == ']' || c == ' ') {
      --n;
    } else if (n >= 3 && byte(n - 3) == 0xE2 && byte(n - 2) == 0x80 && (c == 0x99 || c == 0x9D)) {
      n -= 3;  // ’ ”
    } else if (n >= 2 && byte(n - 2) == 0xC2 && c == 0xBB) {
      n -= 2;  // »
    } else {
      break;
    }
  }
  if (n == 0) return false;
  const unsigned char last = byte(n - 1);
  if (last == '.' || last == '!' || last == '?') return true;
  return n >= 3 && byte(n - 3) == 0xE2 && byte(n - 2) == 0x80 && last == 0xA6;  // …
}

// `text(i)` is word i's text and `startsParagraph(i)` whether a paragraph
// begins at it, for the `count` words in reading order; [first, last] is the
// selection.
template <typename Text, typename StartsParagraph>
Span around(const int count, const int first, const int last, const int maxWords, Text text,
            StartsParagraph startsParagraph) {
  if (count <= 0 || first < 0 || last < first || last >= count) return Span{first, last};
  int start = first;
  while (start > 0 && first - start < maxWords && !startsParagraph(start) && !endsSentence(text(start - 1))) --start;
  int end = last;
  while (end + 1 < count && end - last < maxWords && !endsSentence(text(end)) && !startsParagraph(end + 1)) ++end;
  return Span{start, end};
}

// `span` (from around()) cut to about `maxBytes`, where `bytes(i)` is word
// i's share with its separator: words go from the end farther from the
// selection [first, last] first, so the selection stays near the middle. The
// selection itself is never cut.
template <typename Bytes>
Span fit(Span span, const int first, const int last, const size_t maxBytes, Bytes bytes) {
  size_t total = 0;
  for (int i = span.first; i <= span.last; ++i) total += bytes(i);
  while (total > maxBytes && (span.first < first || span.last > last)) {
    if (span.last > last && span.last - last >= first - span.first) {
      total -= bytes(span.last--);
    } else {
      total -= bytes(span.first++);
    }
  }
  return span;
}

}  // namespace sentence_span
