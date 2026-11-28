#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

// dip-q1f.25: Word notes. Panel B lists the uncommon words on panel A's page,
// each with a short definition from the reader's dictionary. These are the
// parts with no card or screen: which words, how their definitions are cut,
// how many fit, and the pages already worked out.
namespace gloss {

constexpr size_t MAX_WORDS = 8;        // the most panel B lists
constexpr size_t MAX_CANDIDATES = 16;  // looked up for them: some have no definition
constexpr size_t MIN_LETTERS = 4;
constexpr size_t WORD_BYTES = 48;         // a word as stored, with its NUL
constexpr size_t DEFINITION_BYTES = 200;  // about two lines of the UI font, with its NUL

namespace detail {

inline bool isAsciiLetter(const unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

// The UTF-8 punctuation books put round words: curly quotes, dashes, an
// ellipsis, guillemets, a no-break space. Returns its length at `at`, or 0.
inline size_t punctuationAt(const std::string_view s, const size_t at) {
  const auto byte = [&](const size_t i) { return i < s.size() ? static_cast<unsigned char>(s[i]) : 0u; };
  if (byte(at) == 0xC2 && (byte(at + 1) == 0xAB || byte(at + 1) == 0xBB || byte(at + 1) == 0xA0)) return 2;
  if (byte(at) == 0xE2 && byte(at + 1) == 0x80) {
    const unsigned c = byte(at + 2);
    if ((c >= 0x90 && c <= 0x9F) || c == 0xA6) return 3;  // dashes, quotes, ellipsis
  }
  return 0;
}

// A hyphen or dash of U+2010 to U+2015 at `at`: its length, or 0.
inline size_t dashAt(const std::string_view s, const size_t at) {
  return punctuationAt(s, at) == 3 && static_cast<unsigned char>(s[at + 2]) <= 0x95 ? 3 : 0;
}

inline bool isOpeningQuote(const std::string_view mark) {
  return mark == "\"" || mark == "'" || mark == "(" || mark == "\xE2\x80\x9C" || mark == "\xE2\x80\x98" ||
         mark == "\xC2\xAB";
}

// A mark that ends a sentence, with any closing quotes or brackets after it.
inline bool endsSentence(const std::string_view tail) {
  for (size_t i = tail.size(); i > 0; --i) {
    const char c = tail[i - 1];
    if (c == '.' || c == '!' || c == '?') return true;
    if (c != '"' && c != '\'' && c != ')' && c != ']' && static_cast<unsigned char>(c) < 0x80) return false;
  }
  return false;
}

}  // namespace detail

// One word of the page as the dictionary is asked for it: lower case, curly
// apostrophes straight, a possessive "'s" dropped. Empty when the word is
// never noted: under MIN_LETTERS letters, a digit or other mark in it, too long.
inline std::string normalise(std::string_view word) {
  std::string out;
  out.reserve(word.size());
  for (size_t i = 0; i < word.size(); ++i) {
    const auto c = static_cast<unsigned char>(word[i]);
    if (c == 0xE2 && i + 2 < word.size() && static_cast<unsigned char>(word[i + 1]) == 0x80 &&
        static_cast<unsigned char>(word[i + 2]) == 0x99) {
      out.push_back('\'');
      i += 2;
    } else if (detail::isAsciiLetter(c)) {
      out.push_back(static_cast<char>(c | 0x20));
    } else if (c == '\'' || c >= 0x80) {
      out.push_back(static_cast<char>(c));  // other UTF-8 bytes are taken as letters
    } else {
      return std::string();
    }
  }
  if (out.size() >= 2 && out.compare(out.size() - 2, 2, "'s") == 0) out.resize(out.size() - 2);
  const size_t apostrophe = out.find('\'');
  if (apostrophe == 0 || out.rfind('\'') != apostrophe || (!out.empty() && out.back() == '\'')) return std::string();
  size_t letters = 0;
  for (const char c : out) letters += c != '\'' && (static_cast<unsigned char>(c) & 0xC0) != 0x80;
  if (letters < MIN_LETTERS || out.size() >= WORD_BYTES) return std::string();
  return out;
}

// The page's uncommon words, in page order, each once, at most `max`.
// `text` is the page's words (last_line::joinWords: a newline opens each
// paragraph). A capitalised word is a name unless it starts a sentence, a
// paragraph or a quotation; the page's first word starts one only when
// `startsSentence`. Hyphens and dashes split words. `isCommon(word)` is asked
// with `context` for each normalised word; a plural is common when its
// singular is.
using IsCommon = bool (*)(const void* context, std::string_view word);
inline std::vector<std::string> uncommonWords(const std::string_view text, const bool startsSentence,
                                              const IsCommon isCommon, const void* context,
                                              const size_t max = MAX_CANDIDATES) {
  std::vector<std::string> found;
  found.reserve(max);
  bool sentenceStart = startsSentence;
  size_t at = 0;
  while (at < text.size() && found.size() < max) {
    // One token: up to a space, a newline, a hyphen or a dash.
    if (text[at] == ' ' || text[at] == '\n') {
      if (text[at] == '\n') sentenceStart = true;
      ++at;
      continue;
    }
    size_t end = at;
    while (end < text.size() && text[end] != ' ' && text[end] != '\n' && text[end] != '-' &&
           detail::dashAt(text, end) == 0) {
      ++end;
    }
    const std::string_view token = text.substr(at, end - at);
    // A dash or hyphen that ended the token: step over it.
    size_t next = end;
    if (next < text.size() && text[next] == '-') {
      ++next;
    } else {
      next += detail::dashAt(text, next);
    }
    at = next;
    // Marks off both ends.
    size_t first = 0;
    bool quoted = false;
    while (first < token.size()) {
      const size_t mark = detail::punctuationAt(token, first);
      const auto c = static_cast<unsigned char>(token[first]);
      if (mark > 0) {
        quoted = quoted || detail::isOpeningQuote(token.substr(first, mark));
        first += mark;
      } else if (c < 0x80 && !detail::isAsciiLetter(c) && !(c >= '0' && c <= '9')) {
        quoted = quoted || detail::isOpeningQuote(token.substr(first, 1));
        ++first;
      } else {
        break;
      }
    }
    size_t last = token.size();
    while (last > first) {
      const auto c = static_cast<unsigned char>(token[last - 1]);
      if (c >= 0x80) {
        size_t lead = last - 1;
        while (lead > first && (static_cast<unsigned char>(token[lead]) & 0xC0) == 0x80) --lead;
        if (detail::punctuationAt(token, lead) != last - lead) break;
        last = lead;
      } else if (!detail::isAsciiLetter(c) && !(c >= '0' && c <= '9')) {
        --last;
      } else {
        break;
      }
    }
    const std::string_view core = token.substr(first, last - first);
    const bool startHere = sentenceStart || quoted;
    sentenceStart = detail::endsSentence(token.substr(last));
    if (core.empty()) continue;
    const auto lead = static_cast<unsigned char>(core[0]);
    if (lead >= 'A' && lead <= 'Z' && !startHere) continue;  // a name, most likely
    const std::string word = normalise(core);
    if (word.empty() || isCommon(context, word)) continue;
    const bool plural = word.size() > 1 && word.back() == 's' && word[word.size() - 2] != 's';
    if (plural && isCommon(context, std::string_view(word).substr(0, word.size() - 1))) continue;
    bool seen = false;
    for (const auto& w : found) seen = seen || w == word;
    if (!seen) found.push_back(word);
  }
  return found;
}

// A dictionary's definition as one or two plain lines. `plain` is the
// definition as text (HTML already converted, NULs as newlines); headword
// label lines (starting with `marker`) and lines that are only a
// pronunciation or a part of speech are skipped, as is the headword at the
// start of a line. Short lines are joined (with "; " where one does not end
// a sentence) until there is about a line's worth. Cut at a word, with an ellipsis, to fit
// `maxBytes` bytes with its NUL. Empty when nothing is left.
inline std::string shortDefinition(const std::string_view plain, const std::string_view headword, const char marker,
                                   const size_t maxBytes = DEFINITION_BYTES) {
  constexpr size_t ENOUGH = 60;  // bytes that read as a whole definition
  static constexpr const char* LABELS[] = {"noun",    "verb",        "adjective",   "adverb",
                                           "pronoun", "preposition", "conjunction", "interjection",
                                           "n.",      "v.",          "adj.",        "adv."};
  const auto equalsFolded = [](const std::string_view a, const std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
      const auto x = static_cast<unsigned char>(a[i]);
      const auto y = static_cast<unsigned char>(b[i]);
      if ((x >= 'A' && x <= 'Z' ? x | 0x20 : x) != (y >= 'A' && y <= 'Z' ? y | 0x20 : y)) return false;
    }
    return true;
  };
  const auto trim = [](std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
    return s;
  };
  std::string out;
  for (size_t at = 0; at <= plain.size() && out.size() < ENOUGH;) {
    size_t nl = plain.find('\n', at);
    if (nl == std::string_view::npos) nl = plain.size();
    std::string_view line = trim(plain.substr(at, nl - at));
    at = nl + 1;
    if (line.empty() || line.front() == marker) continue;
    // The headword opening the line, as plain-text dictionaries print it.
    if (!headword.empty() && line.size() >= headword.size() &&
        equalsFolded(line.substr(0, headword.size()), headword) &&
        (line.size() == headword.size() || !detail::isAsciiLetter(static_cast<unsigned char>(line[headword.size()])))) {
      line = trim(line.substr(headword.size()));
      while (!line.empty() && (line.front() == ',' || line.front() == ':')) line = trim(line.substr(1));
    }
    // A pronunciation: /.../ or [...], alone or before the text.
    while (!line.empty() && (line.front() == '/' || line.front() == '[')) {
      const char close = line.front() == '/' ? '/' : ']';
      const size_t shut = line.find(close, 1);
      if (shut == std::string_view::npos) {
        line = std::string_view();
        break;
      }
      line = trim(line.substr(shut + 1));
    }
    // A list number: "1." or "1)".
    size_t digits = 0;
    while (digits < line.size() && line[digits] >= '0' && line[digits] <= '9') ++digits;
    if (digits > 0 && digits < line.size() && (line[digits] == '.' || line[digits] == ')')) {
      line = trim(line.substr(digits + 1));
    }
    if (line.empty()) continue;
    bool label = false;
    for (const char* l : LABELS) label = label || equalsFolded(line, l);
    if (label) continue;
    if (!out.empty()) out += out.back() == '.' || out.back() == '!' || out.back() == '?' ? " " : "; ";
    out.append(line.data(), line.size());
  }
  if (maxBytes == 0) return std::string();
  if (out.size() + 1 <= maxBytes) return out;
  static constexpr std::string_view ELLIPSIS = " \xE2\x80\xA6";
  if (maxBytes < ELLIPSIS.size() + 2) return std::string();
  size_t cut = maxBytes - 1 - ELLIPSIS.size();
  while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) --cut;  // on a character
  const size_t space = out.rfind(' ', cut);
  if (space != std::string::npos && space > cut / 2) cut = space;  // and on a word, near enough
  while (cut > 0 && (out[cut - 1] == ' ' || out[cut - 1] == ';' || out[cut - 1] == ',')) --cut;
  out.resize(cut);
  out.append(ELLIPSIS.data(), ELLIPSIS.size());
  return out;
}

// How many of the notes fit, in order, in `room` pixels: each takes its word's
// line, `lines[i]` lines of definition and `gap` below it (not after the last).
inline size_t notesThatFit(const uint8_t* lines, const size_t count, const int lineHeight, const int gap,
                           const int room) {
  int used = 0;
  for (size_t i = 0; i < count; ++i) {
    const int height = (1 + lines[i]) * lineHeight;
    if (used + height > room) return i;
    used += height + gap;
  }
  return count;
}

// A word and its short definition, as panel B lists them.
struct Note {
  char word[WORD_BYTES] = {};
  char definition[DEFINITION_BYTES] = {};
};

inline void copyInto(char* to, const size_t size, const std::string_view from) {
  size_t n = from.size() < size - 1 ? from.size() : size - 1;
  while (n > 0 && n < from.size() && (static_cast<unsigned char>(from[n]) & 0xC0) == 0x80) --n;  // on a character
  std::memcpy(to, from.data(), n);
  to[n] = '\0';
}

// A page: the chapter's layout (the reader's section serial) and the page in it.
struct PageKey {
  uint32_t layout = 0;
  int spine = -1;
  int page = -1;
  bool operator==(const PageKey& o) const { return layout == o.layout && spine == o.spine && page == o.page; }
  bool valid() const { return spine >= 0 && page >= 0; }
};

// One page's notes, worked out.
struct PageNotes {
  PageKey key;
  uint8_t count = 0;
  Note notes[MAX_WORDS];
};

// The last few pages' notes, so turning back shows them at once. Fixed size:
// one block for the whole time Word notes are on.
class PageCache {
 public:
  static constexpr size_t PAGES = 6;

  const PageNotes* find(const PageKey& key) const {
    for (const auto& slot : slots) {
      if (slot.used && slot.notes.key == key) return &slot.notes;
    }
    return nullptr;
  }

  // Keeps `notes`, in place of the page used longest ago.
  void put(const PageNotes& notes) {
    Slot* target = nullptr;
    for (auto& slot : slots) {
      if (slot.used && slot.notes.key == notes.key) target = &slot;
    }
    for (auto& slot : slots) {
      if (!target && !slot.used) target = &slot;
    }
    if (!target) {
      target = &slots[0];
      for (auto& slot : slots) {
        if (slot.stamp < target->stamp) target = &slot;
      }
    }
    target->notes = notes;
    target->used = true;
    target->stamp = ++clock;
  }

  // Marks `key` as just used, so it is kept longest.
  void touch(const PageKey& key) {
    for (auto& slot : slots) {
      if (slot.used && slot.notes.key == key) slot.stamp = ++clock;
    }
  }

  void clear() {
    for (auto& slot : slots) slot.used = false;
  }

 private:
  struct Slot {
    PageNotes notes;
    uint32_t stamp = 0;
    bool used = false;
  };
  Slot slots[PAGES];
  uint32_t clock = 0;
};

}  // namespace gloss
