#pragma once

#include <cstddef>
#include <cstring>
#include <string_view>

// dip-q1f.25: the common English words Word notes leave out, from
// /dictionaries/common-words.txt (scripts/gen_common_words.py). The file is
// read whole into memory and searched where it lies: its first line is MAGIC,
// then "#" comment lines (its source and licence), then one word per line in
// strictly rising byte order. Anyone can edit the card, so parse() checks all
// of that before contains() relies on it.
namespace common_words {

constexpr std::string_view MAGIC = "dyadink-common-words 1";
constexpr size_t MAX_FILE_BYTES = 2 * 1024 * 1024;  // 50,000 words take about 430 KB
constexpr size_t MAX_WORD_BYTES = 47;

enum class Parsed { Ok, NotAList, Damaged };

// The word lines of a parsed file: [words, end), each line ending in '\n'.
struct List {
  const char* words = nullptr;
  const char* end = nullptr;
  size_t count = 0;
};

// Drops every '\r' in place (a file saved with Windows line ends) and
// returns the new size.
inline size_t dropCarriageReturns(char* data, const size_t size) {
  size_t written = 0;
  for (size_t i = 0; i < size; ++i) {
    if (data[i] != '\r') data[written++] = data[i];
  }
  return written;
}

// Byte order, a word before any longer word it starts.
inline int compare(const std::string_view a, const std::string_view b) {
  const size_t n = a.size() < b.size() ? a.size() : b.size();
  const int c = n > 0 ? std::memcmp(a.data(), b.data(), n) : 0;
  if (c != 0) return c;
  return a.size() < b.size() ? -1 : a.size() > b.size() ? 1 : 0;
}

namespace detail {
inline Parsed parseWords(const char* data, const size_t size, List& out) {
  if (!data || size == 0 || data[size - 1] != '\n' || size > MAX_FILE_BYTES) return Parsed::NotAList;
  const char* const end = data + size;
  const auto lineAt = [end](const char* at) {
    const auto* nl = static_cast<const char*>(std::memchr(at, '\n', static_cast<size_t>(end - at)));
    return std::string_view(at, static_cast<size_t>(nl - at));
  };
  const std::string_view first = lineAt(data);
  if (first != MAGIC) return Parsed::NotAList;
  const char* at = data + first.size() + 1;
  while (at < end && *at == '#') at += lineAt(at).size() + 1;
  out.words = at;
  std::string_view previous;
  for (; at < end; at += previous.size() + 1) {
    const std::string_view word = lineAt(at);
    if (word.empty() || word.size() > MAX_WORD_BYTES) return Parsed::Damaged;
    for (const char c : word) {
      if (static_cast<unsigned char>(c) < 0x20) return Parsed::Damaged;
    }
    if (out.count > 0 && compare(previous, word) >= 0) return Parsed::Damaged;
    previous = word;
    ++out.count;
  }
  out.end = end;
  return out.count > 0 ? Parsed::Ok : Parsed::Damaged;
}
}  // namespace detail

// `data` must end in '\n' (the loader adds one). Leaves `out` empty unless Ok.
inline Parsed parse(const char* data, const size_t size, List& out) {
  out = List{};
  const Parsed parsed = detail::parseWords(data, size, out);
  if (parsed != Parsed::Ok) out = List{};
  return parsed;
}

// Binary search over the lines: a probe that lands mid-line steps back to the
// line's start, so no index of the lines is needed.
inline bool contains(const List& list, const std::string_view word) {
  const char* lo = list.words;
  const char* hi = list.end;
  while (lo < hi) {
    const char* mid = lo + (hi - lo) / 2;
    while (mid > lo && mid[-1] != '\n') --mid;
    const auto* nl = static_cast<const char*>(std::memchr(mid, '\n', static_cast<size_t>(list.end - mid)));
    const int c = compare(std::string_view(mid, static_cast<size_t>(nl - mid)), word);
    if (c == 0) return true;
    if (c < 0) {
      lo = nl + 1;
    } else {
      hi = mid;
    }
  }
  return false;
}

}  // namespace common_words
