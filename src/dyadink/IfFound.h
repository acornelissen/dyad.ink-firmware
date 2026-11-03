#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

// dip-q1f.14: the cover display's "If found" card shows the owner's contact
// details from a text file they put on the card (FILE). The file is
// untrusted: only its start is read, control characters are dropped, and the
// lines and their length are capped to what the cover holds.
namespace if_found {

constexpr const char* FILE = "/if_found.txt";
constexpr size_t MAX_FILE_BYTES = 1024;  // read from the card
constexpr size_t MAX_LINES = 8;
constexpr size_t MAX_LINE_BYTES = 120;

// Cuts `text` to at most `bytes`, backing off to the start of a character so
// no part of one is left at the end.
inline void cutOnCharacter(std::string& text, const size_t bytes) {
  if (text.size() <= bytes) return;
  size_t cut = bytes;
  while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) --cut;
  text.resize(cut);
}

inline std::string tidyLine(const std::string& raw) {
  std::string line;
  for (const char c : raw) {
    const auto u = static_cast<unsigned char>(c);
    if (u == '\t') {
      line.push_back(' ');
    } else if (u >= 0x20 && u != 0x7F) {
      line.push_back(c);
    }
  }
  const size_t first = line.find_first_not_of(' ');
  if (first == std::string::npos) return std::string();
  line = line.substr(first, line.find_last_not_of(' ') - first + 1);
  cutOnCharacter(line, MAX_LINE_BYTES);
  return line.substr(0, line.find_last_not_of(' ') + 1);
}

// The card's lines: one per line of the file, tidied; blank lines at the ends
// dropped and runs of blank lines kept to one.
inline std::vector<std::string> lines(std::string text) {
  cutOnCharacter(text, MAX_FILE_BYTES);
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
