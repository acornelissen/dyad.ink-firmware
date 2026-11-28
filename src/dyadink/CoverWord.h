#pragma once

#include <StreamingJsonParser.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <vector>

#include "Gloss.h"
#include "Mix.h"

// dip-q1f.30: the Word layout. The cover shows one word from the vocabulary
// history (/Vocabulary.txt, one JSON record a line, written by the
// dictionary), large, with its short definition under it, or the book it
// came from. These are the parts with no card or renderer: finding the last
// records, reading one, and choosing the word. The file is on the card, which
// anyone can edit: every read is bounded and every field capped and tidied.
namespace cover_word {

constexpr size_t CHOICES = 8;             // distinct words, newest first, the cover chooses from
constexpr size_t MAX_LINES = 32;          // records read to find them (repeats are skipped)
constexpr uint64_t MAX_SCAN = 64 * 1024;  // bytes read back from the file's end
constexpr uint64_t MAX_LINE = 16 * 1024;  // a longer line is not a record the firmware wrote
constexpr size_t WORD_BYTES = 160;        // VocabularyStore's cap
constexpr size_t TITLE_BYTES = 256;       // likewise
constexpr size_t DEFINITION_BYTES = 2048;
constexpr size_t SHORT_BYTES = 160;     // the short definition the cover shows, with its NUL
constexpr size_t SENTENCE_BYTES = 512;  // VocabularyStore's cap
constexpr size_t NOTE_BYTES = 480;      // the definition panel B shows on opening, with its NUL
constexpr size_t NOTE_ENOUGH = 360;     // bytes of it that make a whole note

// A line of the file: bytes [start, end), its newline left out.
struct Span {
  uint64_t start;
  uint64_t end;
};

// The last lines of a file `size` bytes long, newest first, at most
// `maxLines`, read back no further than `maxScan` bytes from the end. Empty
// lines are skipped; a line cut by the scan's start is left out, and so is
// one longer than MAX_LINE. `readAt(offset, out, n)` reads n bytes; a failed
// read ends the scan with the lines found so far.
template <typename ReadAt>
std::vector<Span> lastLines(const uint64_t size, const size_t maxLines, const uint64_t maxScan, ReadAt readAt) {
  std::vector<Span> out;
  char chunk[256];
  const uint64_t floor = size > maxScan ? size - maxScan : 0;
  uint64_t end = size;  // the end of the line being scanned
  uint64_t pos = size;
  const auto add = [&out](const uint64_t start, const uint64_t stop) {
    if (stop > start && stop - start <= MAX_LINE) out.push_back(Span{start, stop});
  };
  while (pos > floor && out.size() < maxLines) {
    const auto n = static_cast<size_t>(pos - floor < sizeof(chunk) ? pos - floor : sizeof(chunk));
    pos -= n;
    if (!readAt(pos, chunk, n)) return out;
    for (size_t i = n; i-- > 0 && out.size() < maxLines;) {
      if (chunk[i] != '\n') continue;
      add(pos + i + 1, end);
      end = pos + i;
    }
  }
  if (pos == 0 && out.size() < maxLines) add(0, end);  // the file's first line
  return out;
}

// What the cover takes from a record, as stored: untidied.
struct Entry {
  std::string word;  // the dictionary's headword, else the word looked up
  std::string definition;
  std::string title;
  std::string sentence;  // the sentence the word was met in; older records have none
};

namespace detail {
// Takes the record's top-level string fields from the parser's callbacks.
struct Fields {
  int depth = 0;
  bool ended = false;  // the record's object closed
  bool extra = false;  // anything after it
  const char* key = nullptr;
  std::string word, headword, definition, title, sentence;

  std::string* target() {
    if (depth != 1 || key == nullptr) return nullptr;
    if (strcmp(key, "word") == 0) return &word;
    if (strcmp(key, "headword") == 0) return &headword;
    if (strcmp(key, "definition") == 0) return &definition;
    if (strcmp(key, "title") == 0) return &title;
    if (strcmp(key, "sentence") == 0) return &sentence;
    return nullptr;
  }
  size_t cap() const {
    if (strcmp(key, "definition") == 0) return DEFINITION_BYTES;
    if (strcmp(key, "title") == 0) return TITLE_BYTES;
    if (strcmp(key, "sentence") == 0) return SENTENCE_BYTES;
    return WORD_BYTES;
  }
  void value(const char* text, const size_t len) {
    if (std::string* to = target()) {
      size_t n = len < cap() ? len : cap();
      while (n < len && n > 0 && (static_cast<unsigned char>(text[n]) & 0xC0) == 0x80) --n;  // on a character
      to->assign(text, n);
    }
    key = nullptr;
  }
  void open() {
    if (ended) extra = true;
    ++depth;
    key = nullptr;
  }
  void close() {
    --depth;
    if (depth == 0) ended = true;
    key = nullptr;
  }

  static Fields& of(void* ctx) { return *static_cast<Fields*>(ctx); }
  static void onKey(void* ctx, const char* text, const size_t len) {
    Fields& f = of(ctx);
    // Keys the cover reads are static: point at the one that matched.
    static constexpr const char* KNOWN[] = {"word", "headword", "definition", "title", "sentence"};
    f.key = nullptr;
    if (f.depth != 1) return;
    for (const char* k : KNOWN) {
      if (std::string_view(text, len) == k) f.key = k;
    }
  }
  static void onString(void* ctx, const char* text, const size_t len) { of(ctx).value(text, len); }
  static void onOther(void* ctx) { of(ctx).key = nullptr; }
  static void onNumber(void* ctx, const char*, size_t) { onOther(ctx); }
  static void onBool(void* ctx, bool) { onOther(ctx); }
  static void onOpen(void* ctx) { of(ctx).open(); }
  static void onClose(void* ctx) { of(ctx).close(); }
};
}  // namespace detail

// Reads the record at `span` into `out`: a whole JSON object with a word or a
// headword. False for anything else (a record cut short, a stray line, no
// memory for the parser). Unknown fields are ignored, so a record with
// fields added later still reads.
template <typename ReadAt>
bool readRecord(const Span& span, ReadAt readAt, Entry& out) {
  detail::Fields fields;
  JsonCallbacks callbacks{&fields,
                          detail::Fields::onKey,
                          detail::Fields::onString,
                          detail::Fields::onNumber,
                          detail::Fields::onBool,
                          detail::Fields::onOther,
                          detail::Fields::onOpen,
                          detail::Fields::onClose,
                          detail::Fields::onOpen,
                          detail::Fields::onClose,
                          detail::Fields::onString};  // a long definition: its start is enough
  // About 2 KB of token buffer: off the stack, freed on return.
  std::unique_ptr<StreamingJsonParser> parser(new (std::nothrow) StreamingJsonParser(callbacks));
  if (!parser) return false;
  char chunk[256];
  for (uint64_t at = span.start; at < span.end && !parser->hasError();) {
    const auto n = static_cast<size_t>(span.end - at < sizeof(chunk) ? span.end - at : sizeof(chunk));
    if (!readAt(at, chunk, n)) return false;
    parser->feed(chunk, n);
    at += n;
  }
  if (parser->hasError() || !fields.ended || fields.extra || fields.depth != 0) return false;
  out.word = fields.headword.empty() ? fields.word : fields.headword;
  out.definition = std::move(fields.definition);
  out.title = std::move(fields.title);
  out.sentence = std::move(fields.sentence);
  return !out.word.empty();
}

// Text from the card made fit to draw: control characters and runs of
// whitespace become one space, the ends are trimmed, and it is cut to
// `maxBytes` on a character.
inline std::string tidy(const std::string_view text, const size_t maxBytes) {
  std::string out;
  for (const char c : text) {
    const auto u = static_cast<unsigned char>(c);
    const bool space = u <= 0x20 || u == 0x7F;
    if (space && (out.empty() || out.back() == ' ')) continue;
    out.push_back(space ? ' ' : c);
  }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  if (out.size() <= maxBytes) return out;
  size_t cut = maxBytes;
  while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) --cut;
  out.resize(cut);
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}

// The word as compared for repeats: ASCII letters folded to lower case.
inline uint32_t wordKey(const std::string_view word) {
  uint32_t h = 2166136261u;  // FNV-1a
  for (const char c : word) {
    const auto u = static_cast<unsigned char>(c);
    h = (h ^ (u >= 'A' && u <= 'Z' ? u | 0x20 : u)) * 16777619u;
  }
  return hash_mix::mix(h) | 1;  // never 0, which stands for none
}

// The definition as the cover shows it: Word notes' short definition
// (gloss::shortDefinition), tidied. The export already turned the
// dictionary's headword markers into spaces.
inline std::string shortDefinition(const Entry& entry) {
  return tidy(gloss::shortDefinition(entry.definition, entry.word, '\0', SHORT_BYTES), SHORT_BYTES);
}

// Which of `count` words, newest first, the cover shows, from a random value:
// the newer the likelier (weights count, count - 1, ..., 1), so a word just
// met comes up most and older ones come back now and then; never `lastShown`
// (an index, or -1) again when there is another to show.
inline size_t pick(const size_t count, const int lastShown, const uint32_t random) {
  if (count <= 1) return 0;
  uint32_t total = 0;
  for (size_t i = 0; i < count; ++i) total += static_cast<int>(i) == lastShown ? 0 : static_cast<uint32_t>(count - i);
  uint32_t r = random % total;
  for (size_t i = 0; i < count; ++i) {
    if (static_cast<int>(i) == lastShown) continue;
    const auto weight = static_cast<uint32_t>(count - i);
    if (r < weight) return i;
    r -= weight;
  }
  return 0;  // not reached
}

// The words the cover chooses from: the newest CHOICES distinct ones (case
// folded) in a vocabulary file `size` bytes long, newest first, each ready to
// draw: the word tidied, the definition cut to its short form as it is read
// (so only one record's whole definition is held at a time), the title
// tidied. Records that do not read are skipped.
template <typename ReadAt>
std::vector<Entry> recent(const uint64_t size, ReadAt readAt) {
  std::vector<Entry> out;
  std::vector<uint32_t> keys;
  for (const Span& span : lastLines(size, MAX_LINES, MAX_SCAN, readAt)) {
    if (out.size() >= CHOICES) break;
    Entry entry;
    if (!readRecord(span, readAt, entry)) continue;
    entry.word = tidy(entry.word, WORD_BYTES);
    if (entry.word.empty()) continue;
    const uint32_t key = wordKey(entry.word);
    bool seen = false;
    for (const uint32_t k : keys) seen = seen || k == key;
    if (seen) continue;
    keys.push_back(key);
    entry.definition = shortDefinition(entry);
    entry.title = tidy(entry.title, TITLE_BYTES);
    entry.sentence.clear();  // the cover does not show it
    out.push_back(std::move(entry));
  }
  return out;
}

// The record the cover showed, as panel B shows it on opening: the newest
// with the word `key` (wordKey), which is the one recent() offered. Its
// definition is cut to a few lines rather than one, its sentence tidied.
// False when no record in reach has the word.
template <typename ReadAt>
bool find(const uint64_t size, ReadAt readAt, const uint32_t key, Entry& out) {
  for (const Span& span : lastLines(size, MAX_LINES, MAX_SCAN, readAt)) {
    Entry entry;
    if (!readRecord(span, readAt, entry)) continue;
    entry.word = tidy(entry.word, WORD_BYTES);
    if (entry.word.empty() || wordKey(entry.word) != key) continue;
    entry.definition =
        tidy(gloss::shortDefinition(entry.definition, entry.word, '\0', NOTE_BYTES, NOTE_ENOUGH), NOTE_BYTES);
    entry.title = tidy(entry.title, TITLE_BYTES);
    entry.sentence = tidy(entry.sentence, SENTENCE_BYTES);
    out = std::move(entry);
    return true;
  }
  return false;
}

}  // namespace cover_word
