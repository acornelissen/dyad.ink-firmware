#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

#include "CoverText.h"

// dip-q1f.14: the cover display's "If found" card shows the owner's contact
// details from a text file they put on the card (FILE). The file is
// untrusted: only its start is read, control characters are dropped, and the
// lines and their length are capped to what the cover holds.
namespace if_found {

constexpr const char* FILE = "/if_found.txt";
constexpr size_t MAX_FILE_BYTES = 1024;  // read from the card
constexpr size_t MAX_LINES = 8;
constexpr size_t MAX_LINE_BYTES = 120;

inline std::string tidyLine(const std::string& raw) {
  static constexpr auto tabsAsSpaces = [](const unsigned char c) {
    if (c == '\t') return cover_text::Byte::Space;
    return c >= 0x20 && c != 0x7F ? cover_text::Byte::Keep : cover_text::Byte::Drop;
  };
  return cover_text::tidy(raw, MAX_LINE_BYTES, {tabsAsSpaces, cover_text::Spaces::Trim, cover_text::Ellipsis::None});
}

// The card's lines: one per line of the file, tidied; blank lines at the ends
// dropped and runs of blank lines kept to one.
inline std::vector<std::string> lines(std::string text) {
  cover_text::cutOnCharacter(text, MAX_FILE_BYTES);
  if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) text.erase(0, 3);
  std::vector<std::string> out;
  size_t pos = 0;
  while (pos <= text.size() && out.size() < MAX_LINES + 1) {
    size_t end = text.find('\n', pos);
    if (end == std::string::npos) end = text.size();
    const std::string line = tidyLine(text.substr(pos, end - pos));
    pos = end + 1;
    if (line.empty() && (out.empty() || out.back().empty())) continue;
    out.push_back(line);
  }
  while (!out.empty() && out.back().empty()) out.pop_back();
  if (out.size() > MAX_LINES) out.resize(MAX_LINES);
  while (!out.empty() && out.back().empty()) out.pop_back();
  return out;
}

}  // namespace if_found
