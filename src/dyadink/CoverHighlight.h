#pragma once

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <string>

#include "CoverText.h"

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
  static constexpr auto whitespace = [](const unsigned char c) {
    return std::isspace(c) ? cover_text::Byte::Space : cover_text::Byte::Keep;
  };
  return cover_text::tidy(text, maxBytes, {whitespace, cover_text::Spaces::Collapse, cover_text::Ellipsis::Add});
}

}  // namespace cover_highlight
