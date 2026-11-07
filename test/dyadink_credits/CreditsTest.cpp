// The About screen's credits carry the MIT notices the firmware is built on.
// MIT asks for the copyright notice and the permission notice in every copy,
// the firmware binary included, so the text on the panel must be the text in
// the licence files, word for word.
#include <gtest/gtest.h>

#include <fstream>
#include <sstream>
#include <string>

#include "dyadink/Credits.h"

namespace {

std::string readFile(const std::string& path) {
  std::ifstream in(path);
  EXPECT_TRUE(in.good()) << path;
  std::stringstream s;
  s << in.rdbuf();
  return s.str();
}

// Runs of whitespace to one space: the panel wraps the text its own way.
std::string squash(const std::string& s) {
  std::string out;
  bool space = false;
  for (const char c : s) {
    if (c == ' ' || c == '\n' || c == '\t' || c == '\r') {
      space = !out.empty();
      continue;
    }
    if (space) out += ' ';
    space = false;
    out += c;
  }
  return out;
}

// From the permission grant to the end of the disclaimer.
std::string permissionNotice(const std::string& licence) {
  const auto start = licence.find("Permission is hereby granted");
  const auto end = licence.find("SOFTWARE.", licence.rfind("OTHER DEALINGS IN THE"));
  EXPECT_NE(start, std::string::npos);
  EXPECT_NE(end, std::string::npos);
  return squash(licence.substr(start, end + 9 - start));
}

std::string shownNotice() {
  std::string s;
  for (const char* p : credits::MIT_NOTICE) s += std::string(p) + "\n\n";
  return squash(s);
}

bool hasCopyright(const char* line) {
  for (const char* c : credits::COPYRIGHTS) {
    if (squash(c) == squash(line)) return true;
  }
  return false;
}

}  // namespace

TEST(Credits, NoticeIsCrossPointsWordForWord) {
  EXPECT_EQ(shownNotice(), permissionNotice(readFile(REPO_ROOT "/LICENSE")));
}

TEST(Credits, NoticeCoversTheSdkAndItsUpstream) {
  // One permission notice serves all three only while their texts match.
  EXPECT_EQ(shownNotice(), permissionNotice(readFile(REPO_ROOT "/freeink-sdk/LICENSE")));
  EXPECT_NE(squash(readFile(REPO_ROOT "/freeink-sdk/NOTICE")).find(shownNotice()), std::string::npos);
}

TEST(Credits, CarriesEachCopyrightLine) {
  EXPECT_TRUE(hasCopyright("Copyright (c) 2025 CrossPoint Reader organization"));
  EXPECT_TRUE(hasCopyright("Copyright (c) 2026 FreeInk"));
  EXPECT_TRUE(hasCopyright("Copyright (c) 2025 Open X4 E-Paper Contributors"));
  // Each is the line its file actually carries.
  for (const char* c : credits::COPYRIGHTS) {
    const std::string line = squash(c);
    const bool found = squash(readFile(REPO_ROOT "/LICENSE")).find(line) != std::string::npos ||
                       squash(readFile(REPO_ROOT "/freeink-sdk/LICENSE")).find(line) != std::string::npos ||
                       squash(readFile(REPO_ROOT "/freeink-sdk/NOTICE")).find(line) != std::string::npos;
    EXPECT_TRUE(found) << line;
  }
}

TEST(Credits, NamesCrossPoint) {
  EXPECT_NE(std::string(credits::HEADING).find("CrossPoint Reader"), std::string::npos);
  EXPECT_NE(std::string(credits::SOURCE).find("github.com/crosspoint-reader/crosspoint-reader"), std::string::npos);
}

namespace {

std::string ofl(const std::string& family) {
  return readFile(REPO_ROOT "/lib/EpdFont/builtinFonts/source/" + family + "/OFL.txt");
}

// The licence after its copyright line, less the rules of dashes.
std::string oflBody(const std::string& file) {
  std::string body;
  std::istringstream in(file.substr(file.find('\n') + 1));
  for (std::string line; std::getline(in, line);) {
    if (line.find_first_not_of("-\r ") == std::string::npos && line.find('-') != std::string::npos) continue;
    body += line + "\n";
  }
  return squash(body);
}

std::string shownOfl() {
  std::string s;
  for (const auto& block : credits::OFL) s += std::string(block.text) + "\n";
  return squash(s);
}

std::string firstLine(const std::string& file) { return squash(file.substr(0, file.find('\n'))); }

}  // namespace

TEST(Credits, FontLicenceIsTheOflWordForWord) {
  EXPECT_EQ(shownOfl(), oflBody(ofl("Archivo")));
  EXPECT_EQ(shownOfl(), oflBody(ofl("NotoSans")));
}

TEST(Credits, EachFontCarriesItsOwnCopyrightLine) {
  ASSERT_EQ(std::size(credits::FONTS), 2u);
  EXPECT_EQ(squash(credits::FONTS[0].copyright), firstLine(ofl("Archivo")));
  EXPECT_EQ(squash(credits::FONTS[1].copyright), firstLine(ofl("NotoSans")));
}
