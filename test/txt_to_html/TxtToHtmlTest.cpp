#include <gtest/gtest.h>

#include <algorithm>
#include <cstring>
#include <string>
#include <string_view>

#include "Print.h"
#include "TxtToHtml.h"

namespace {

class StringPrint : public Print {
 public:
  std::string str;
  size_t write(uint8_t b) override {
    str.push_back(static_cast<char>(b));
    return 1;
  }
  size_t write(const uint8_t* buffer, size_t size) override {
    str.append(reinterpret_cast<const char*>(buffer), size);
    return size;
  }
};

const std::string kHeader =
    "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
    "<!-- TXT_CACHE_VERSION: 2 -->\n"
    "<!DOCTYPE html>\n<html>\n<head><title>test</title></head>\n<body>\n";
const std::string kFooter = "\n</body>\n</html>\n";

// Feeds `content` through the reader callback, at most one buffer per call, as a file read does.
std::string convert(std::string_view content, std::string_view filename = "test.txt") {
  StringPrint out;
  const auto read = [](void* ctx, uint8_t* buf, size_t size) -> int {
    auto& rest = *static_cast<std::string_view*>(ctx);
    const size_t n = rest.copy(reinterpret_cast<char*>(buf), size);
    rest.remove_prefix(n);
    return static_cast<int>(n);
  };
  EXPECT_TRUE(TxtToHtml::stream(filename, &content, read, out));
  return out.str;
}

TEST(TxtToHtmlTest, LeadingSpacesIndentation) {
  EXPECT_EQ(convert("  two spaces"), kHeader + "&#160;&#160;two spaces" + kFooter);
  EXPECT_EQ(convert("    four spaces"), kHeader + "&#160;&#160;&#160;&#160;four spaces" + kFooter);
  EXPECT_EQ(convert("Line 1\n   three spaces"), kHeader + "Line 1<br />&#160;&#160;&#160;three spaces" + kFooter);
}

TEST(TxtToHtmlTest, MidLineConsecutiveSpaces) {
  EXPECT_EQ(convert("One space"), kHeader + "One space" + kFooter);
  EXPECT_EQ(convert("Two  spaces"), kHeader + "Two&#160; spaces" + kFooter);
  EXPECT_EQ(convert("Three   spaces"), kHeader + "Three&#160;&#160; spaces" + kFooter);
  EXPECT_EQ(convert("Four    spaces"), kHeader + "Four&#160;&#160;&#160; spaces" + kFooter);
}

TEST(TxtToHtmlTest, PreservesCacheVersionTagsForBothFormats) {
  const std::string markdown = convert("text", "test.MD");
  EXPECT_EQ(markdown,
            "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<!-- MD_CACHE_VERSION: 2 -->\n"
            "<!DOCTYPE html>\n<html>\n<head><title>test</title></head>\n<body>\ntext" +
                kFooter);
  EXPECT_NE(markdown.find(TxtToHtml::cacheVersionTag("test.MD")), std::string::npos);
  EXPECT_NE(convert("text").find(TxtToHtml::cacheVersionTag("test.txt")), std::string::npos);
}

// Takes `limit` bytes, then short-writes, like a probe that has what it needs.
class LimitedPrint : public Print {
 public:
  explicit LimitedPrint(size_t limit) : limit(limit) {}
  size_t limit;
  std::string str;
  int writesAfterShort = 0;
  bool shortWritten = false;
  size_t write(uint8_t b) override { return write(&b, 1); }
  size_t write(const uint8_t* buffer, size_t size) override {
    if (shortWritten) ++writesAfterShort;
    const size_t n = std::min(size, limit - str.size());
    str.append(reinterpret_cast<const char*>(buffer), n);
    if (n < size) shortWritten = true;
    return n;
  }
};

struct CountingReader {
  std::string data;
  size_t pos = 0;
  int calls = 0;
};

int countingRead(void* ctx, uint8_t* buf, size_t size) {
  auto* r = static_cast<CountingReader*>(ctx);
  ++r->calls;
  const size_t n = std::min(size, r->data.size() - r->pos);
  memcpy(buf, r->data.data() + r->pos, n);
  r->pos += n;
  return static_cast<int>(n);
}

TEST(TxtToHtmlTest, ShortWriteWithEarlyStopEndsConversionAndSucceeds) {
  CountingReader reader{std::string(256 * 1024, 'a')};
  LimitedPrint out(100);
  EXPECT_TRUE(TxtToHtml::stream("test.txt", &reader, countingRead, out, /*allowEarlyStop=*/true));
  EXPECT_EQ(reader.calls, 1);
  EXPECT_EQ(out.writesAfterShort, 0);
  EXPECT_EQ(out.str, (kHeader + std::string(256 * 1024, 'a')).substr(0, 100));
}

TEST(TxtToHtmlTest, ShortWriteWithoutEarlyStopEndsConversionAndFails) {
  CountingReader reader{std::string(256 * 1024, 'a')};
  LimitedPrint out(100);
  EXPECT_FALSE(TxtToHtml::stream("test.txt", &reader, countingRead, out));
  EXPECT_EQ(reader.calls, 1);
  EXPECT_EQ(out.writesAfterShort, 0);
}

TEST(TxtToHtmlTest, ShortWriteOnFooterWithEarlyStopSucceeds) {
  CountingReader reader{"text"};
  LimitedPrint out(kHeader.size() + 4);
  EXPECT_TRUE(TxtToHtml::stream("test.txt", &reader, countingRead, out, /*allowEarlyStop=*/true));
  EXPECT_EQ(out.str, kHeader + "text");
}

TEST(TxtToHtmlTest, FullSinkWithEarlyStopReadsWholeFile) {
  CountingReader reader{std::string(20000, 'b')};
  StringPrint out;
  EXPECT_TRUE(TxtToHtml::stream("test.txt", &reader, countingRead, out, /*allowEarlyStop=*/true));
  EXPECT_EQ(reader.pos, reader.data.size());
  EXPECT_EQ(out.str, kHeader + std::string(20000, 'b') + kFooter);
}

TEST(TxtToHtmlTest, RepairsEncodingForExpat) {
  // Windows-1252, a stray continuation byte, a cut-off sequence, an overlong
  // form, a surrogate and U+FFFF each become one U+FFFD; valid text is kept.
  const std::string fffd = "\xEF\xBF\xBD";
  EXPECT_EQ(convert("caf\xE9 \x80 \xE2\x82 x \xC0\xAF \xED\xA0\x80 \xEF\xBF\xBF \xE2\x82\xAC"),
            kHeader + "caf" + fffd + " " + fffd + " " + fffd + " x " + fffd + fffd + " " + fffd + " " + fffd +
                " \xE2\x82\xAC" + kFooter);
  EXPECT_EQ(convert("end \xE2\x82"), kHeader + "end " + fffd + kFooter);
}

TEST(TxtToHtmlTest, KeepsSequencesSplitAcrossReads) {
  // The streamer reads 8 KB at a time; put a euro sign across the boundary.
  std::string content(8191, 'a');
  content += "\xE2\x82\xAC";
  const std::string html = convert(content);
  EXPECT_NE(html.find("a\xE2\x82\xAC" + kFooter), std::string::npos);
  EXPECT_EQ(html.find("\xEF\xBF\xBD"), std::string::npos);
}

}  // namespace
