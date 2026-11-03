#pragma once

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <string>

// dip-q1f.11: the cover display's Highlight layout shows one of the open
// book's highlights, picked at random each time the reader closes.
namespace cover_highlight {

constexpr size_t MAX_BYTES = 300;  // text the cover shows

// Which of `count` highlights (count > 0), from a random value.
constexpr uint32_t pick(const uint32_t count, const uint32_t random) { return random % count; }

// The highlight as one paragraph: whitespace runs collapsed to a space and the
// ends trimmed; longer than `maxBytes`, cut on a character boundary behind an
// ellipsis.
inline std::string tidy(const std::string& text, const size_t maxBytes) {
  std::string out;
  out.reserve(text.size());
  for (const char c : text) {
    const bool space = std::isspace(static_cast<unsigned char>(c));
    if (space && (out.empty() || out.back() == ' ')) continue;
    out.push_back(space ? ' ' : c);
  }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  if (out.size() <= maxBytes) return out;
  size_t cut = maxBytes;
  while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) --cut;
  out.resize(cut);
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out + "\xE2\x80\xA6";
}

}  // namespace cover_highlight
