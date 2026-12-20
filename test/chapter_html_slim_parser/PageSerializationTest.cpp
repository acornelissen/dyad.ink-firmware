#include <BufferedFile.h>
#include <Epub/Page.h>
#include <Epub/SectionFileVersion.h>
#include <GfxRenderer.h>
#include <HalMemory.h>
#include <expat.h>
#include <gtest/gtest.h>

#include <array>
#include <climits>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "Epub/ParsedText.h"
#include "Epub/ReaderRenderSpec.h"
#include "Epub/css/CssParser.h"
#include "Epub/css/CssStyle.h"
#include "test/ScopedTempDir.h"

// completePageFn is private; opened up as in ChapterHtmlSlimParserTest.cpp, after
// everything the header includes.
#define class struct
#define private public
#include "Epub/parsers/ChapterHtmlSlimParser.h"
#undef private
#undef class

namespace {

std::string readBytes(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// Serializes `page` through a writer over `buffer` (null: unbuffered) and returns the
// number of file writes it took.
int writePage(const Page& page, const std::filesystem::path& path, uint8_t* buffer, const size_t capacity) {
  HalFile file;
  EXPECT_TRUE(file.open(path.c_str(), "wb"));
  const int before = HalFileTest::writes;
  serialization::BufferedFileWriter out(file, buffer, capacity);
  EXPECT_TRUE(page.serialize(out));
  EXPECT_TRUE(out.flush());
  EXPECT_EQ(out.position(), file.position());
  return HalFileTest::writes - before;
}

// Reads one page back and checks that it consumed the whole file.
std::unique_ptr<Page> readPage(const std::filesystem::path& path) {
  HalFile file;
  EXPECT_TRUE(file.open(path.c_str(), "rb"));
  auto page = Page::deserialize(file);
  EXPECT_EQ(file.position(), file.size());
  return page;
}

std::string serializedBlock(const TextBlock& block, const std::filesystem::path& path) {
  {
    HalFile out;
    EXPECT_TRUE(out.open(path.c_str(), "wb"));
    EXPECT_TRUE(block.serialize(out));
  }
  return readBytes(path);
}

std::unique_ptr<TextBlock> readBlock(const std::string& bytes, const std::filesystem::path& path) {
  {
    std::ofstream out(path, std::ios::binary);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  }
  HalFile in;
  EXPECT_TRUE(in.open(path.c_str(), "rb"));
  return TextBlock::deserialize(in);
}

template <typename T>
void putPod(std::string& bytes, const size_t offset, const T value) {
  ASSERT_LE(offset + sizeof(T), bytes.size());
  std::memcpy(&bytes[offset], &value, sizeof(T));
}

const std::vector<EpdFontFamily::Style> kRegular3 = {EpdFontFamily::REGULAR, EpdFontFamily::REGULAR,
                                                     EpdFontFamily::REGULAR};

// Bytes of a TextBlock without focus, display, ruby or word fonts: the header (wordCount,
// flags, textBytes, paragraphStartWord), 13 arena bytes per word plus the text, the
// 28-byte BlockStyle and the word-font flag.
size_t plainBlockBytes(const size_t words, const size_t textBytes) { return 7 + 13 * words + textBytes + 28 + 1; }

// A shaped word as the renderer stores it: arbitrary bytes that are not the logical text.
const std::string kShaped = "\xF3\xBE\x80\x80\xF3\xB0\x80\x96";

// A page holding every element type the format knows, with every optional TextBlock part.
std::unique_ptr<Page> pageWithEveryElement() {
  auto page = std::make_unique<Page>();

  BlockStyle style;
  style.alignment = CssTextAlign::Center;
  style.textAlignDefined = true;
  style.marginTop = 3;
  style.marginLeft = -2;
  style.paddingRight = 5;
  style.textIndent = 16;
  style.textIndentDefined = true;
  style.isRtl = false;
  style.directionDefined = true;
  style.characterSpacing = -1;
  style.fontId = 77;
  const std::vector<std::string> words = {"\xE6\xBC\xA2", "plain", "\xE0\xA6\x95\xE0\xA6\xBF", "Focused"};
  auto rich = std::make_unique<TextBlock>(
      words, std::vector<int16_t>{0, 30, 80, 120},
      std::vector<EpdFontFamily::Style>{EpdFontFamily::REGULAR, EpdFontFamily::ITALIC, EpdFontFamily::BOLD,
                                        EpdFontFamily::UNDERLINE},
      std::vector<uint8_t>{0, 0, 0, 3}, std::vector<uint16_t>{0, 0, 0, 21}, style,
      std::vector<std::string>{"\xE3\x81\x8B\xE3\x82\x93", "", "", "gloss"}, std::vector<TextBlock::LinkSpan>{},
      std::vector<TextBlock::SourceRange>{{0, 1}, {2, 7}, {8, 10}, {11, 18}}, 1,
      std::vector<std::string>{"", "", kShaped, ""});
  const uint8_t slots[] = {0, 1, 2 | TextBlock::SMALL_CAPS_SLOT_FLAG, 0};
  const int32_t fonts[TextBlock::MAX_WORD_FONTS] = {11, 12, 0};
  EXPECT_TRUE(rich->valid());
  EXPECT_TRUE(rich->setWordFonts(slots, fonts));
  page->elements.push_back(std::make_unique<PageLine>(std::move(rich), 4, 10));

  auto plain =
      std::make_unique<TextBlock>(std::vector<std::string>{"no", "ruby", "here"}, std::vector<int16_t>{0, 20, 60},
                                  kRegular3, std::vector<uint8_t>{}, std::vector<uint16_t>{});
  page->elements.push_back(std::make_unique<PageLine>(std::move(plain), 4, 40));

  page->elements.push_back(std::make_unique<PageImage>(
      std::make_unique<ImageBlock>("/.crosspoint/epub_1/img_3_0.bmp", "OEBPS/images/a.png", 120, 80), 10, 60));
  page->elements.push_back(std::make_unique<PageHorizontalRule>(300, 2, 5, 150));
  page->elements.push_back(std::make_unique<PageDropCap>(42, 512, EpdFontFamily::BOLD,
                                                         "\xE2\x80\x9C"
                                                         "A",
                                                         0, 200));
  const CssBorderSide sides[4] = {
      {2, CssBorderStyle::Solid}, {3, CssBorderStyle::Double}, {0, CssBorderStyle::None}, {1, CssBorderStyle::Dashed}};
  page->elements.push_back(std::make_unique<PageBorderBox>(400, 220, sides, true, 3, 6));

  page->addFootnote("1", "notes.xhtml#n1");
  page->addFootnote("2", "notes.xhtml#n2");
  EXPECT_TRUE(page->addLink("chapter2.xhtml#top", 10, 20, 30, 12));
  return page;
}

}  // namespace

TEST(PageSerialization, EveryElementTypeRoundTripsAndBufferingKeepsTheBytes) {
  const ScopedTempDir tempDir;
  const auto page = pageWithEveryElement();

  const auto unbufferedPath = tempDir.path() / "unbuffered.bin";
  const int unbufferedWrites = writePage(*page, unbufferedPath, nullptr, 0);
  const std::string bytes = readBytes(unbufferedPath);
  ASSERT_LT(bytes.size(), 4096u);

  // A buffer smaller than some single fields (the 256-byte hrefs) still writes the same bytes.
  uint8_t small[64];
  const auto smallPath = tempDir.path() / "small.bin";
  const int smallWrites = writePage(*page, smallPath, small, sizeof(small));
  EXPECT_EQ(readBytes(smallPath), bytes);
  EXPECT_LT(smallWrites, unbufferedWrites);

  // A page that fits the buffer reaches the file in one write.
  std::vector<uint8_t> pageBuffer(4096);
  const auto bufferedPath = tempDir.path() / "buffered.bin";
  EXPECT_EQ(writePage(*page, bufferedPath, pageBuffer.data(), pageBuffer.size()), 1);
  EXPECT_EQ(readBytes(bufferedPath), bytes);
  EXPECT_GT(unbufferedWrites, 50);

  const auto cached = readPage(bufferedPath);
  ASSERT_NE(cached, nullptr);
  ASSERT_EQ(cached->elements.size(), page->elements.size());
  for (size_t i = 0; i < page->elements.size(); ++i) {
    EXPECT_EQ(cached->elements[i]->getTag(), page->elements[i]->getTag()) << i;
    EXPECT_EQ(cached->elements[i]->xPos, page->elements[i]->xPos) << i;
    EXPECT_EQ(cached->elements[i]->yPos, page->elements[i]->yPos) << i;
  }

  const auto& original = *static_cast<const PageLine&>(*page->elements[0]).getBlock();
  const auto& rich = *static_cast<const PageLine&>(*cached->elements[0]).getBlock();
  ASSERT_EQ(rich.wordCount(), 4);
  for (uint16_t i = 0; i < 4; ++i) {
    EXPECT_STREQ(rich.wordText(i), original.wordText(i));
    EXPECT_STREQ(rich.displayForm(i), original.displayForm(i));
    EXPECT_EQ(rich.wordXpos(i), original.wordXpos(i));
    EXPECT_EQ(rich.wordStyle(i), original.wordStyle(i));
    EXPECT_EQ(rich.focusBoundary(i), original.focusBoundary(i));
    EXPECT_EQ(rich.focusSplitX(i), original.focusSplitX(i));
    EXPECT_EQ(rich.wordFontId(i, 1), original.wordFontId(i, 1));
    EXPECT_EQ(rich.wordSourceRange(i).start, original.wordSourceRange(i).start);
    EXPECT_EQ(rich.wordSourceRange(i).end, original.wordSourceRange(i).end);
    EXPECT_EQ(rich.wordStartsParagraph(i), original.wordStartsParagraph(i));
  }
  EXPECT_TRUE(rich.wordHasSmallCaps(2));
  EXPECT_EQ(rich.getRubyTexts(), original.getRubyTexts());
  EXPECT_EQ(rich.getBlockStyle().fontId, 77);
  EXPECT_EQ(rich.getBlockStyle().characterSpacing, -1);
  EXPECT_FALSE(static_cast<const PageLine&>(*cached->elements[1]).getBlock()->hasRuby());

  const auto& image = static_cast<const PageImage&>(*cached->elements[2]).getImageBlock();
  EXPECT_EQ(image.getImagePath(), "/.crosspoint/epub_1/img_3_0.bmp");
  EXPECT_EQ(image.getWidth(), 120);
  EXPECT_EQ(image.getHeight(), 80);
  EXPECT_STREQ(static_cast<const PageDropCap&>(*cached->elements[4]).getText(),
               "\xE2\x80\x9C"
               "A");

  ASSERT_EQ(cached->footnotes.size(), 2u);
  EXPECT_STREQ(cached->footnotes[1].number, "2");
  EXPECT_STREQ(cached->footnotes[1].href, "notes.xhtml#n2");
  ASSERT_EQ(cached->links.size(), 1u);
  EXPECT_STREQ(cached->links[0].href, "chapter2.xhtml#top");
  EXPECT_EQ(cached->links[0].height, 12);

  // Symmetric: the page read back writes exactly the bytes it was read from, so no field of
  // the rule, drop cap or border box (which have no getters) was dropped or misread.
  const auto againPath = tempDir.path() / "again.bin";
  writePage(*cached, againPath, nullptr, 0);
  EXPECT_EQ(readBytes(againPath), bytes);
}

TEST(PageSerialization, LineWithoutRubyCarriesNoRubyBytes) {
  const ScopedTempDir tempDir;
  const std::vector<std::string> words = {"a", "bb", "ccc"};
  const TextBlock bare(words, {0, 10, 30}, kRegular3, {}, {});
  // Layout hands over a ruby vector for every line, ruby or not.
  const TextBlock emptyRuby(words, {0, 10, 30}, kRegular3, {}, {}, BlockStyle(), {"", "", ""});

  const std::string bytes = serializedBlock(bare, tempDir.path() / "bare.bin");
  EXPECT_EQ(bytes.size(), plainBlockBytes(3, 2 + 3 + 4));
  EXPECT_EQ(serializedBlock(emptyRuby, tempDir.path() / "empty-ruby.bin"), bytes);
  const auto restored = readBlock(bytes, tempDir.path() / "read.bin");
  ASSERT_NE(restored, nullptr);
  EXPECT_FALSE(restored->hasRuby());
  EXPECT_TRUE(restored->getRubyTexts().empty());
}

TEST(PageSerialization, RubyIsStoredOnlyForAnnotatedWords) {
  const ScopedTempDir tempDir;
  const std::vector<std::string> words = {"a", "bb", "ccc", "d"};
  const std::vector<EpdFontFamily::Style> styles(4, EpdFontFamily::REGULAR);
  const TextBlock block(words, {0, 10, 30, 60}, styles, {}, {}, BlockStyle(), {"", "xy", "", "z"});

  const std::string bytes = serializedBlock(block, tempDir.path() / "ruby.bin");
  // The count, then (index, length-prefixed text) for the two annotated words only.
  EXPECT_EQ(bytes.size(), plainBlockBytes(4, 2 + 3 + 4 + 2) + 2 + (2 + 4 + 2) + (2 + 4 + 1));
  const auto restored = readBlock(bytes, tempDir.path() / "read.bin");
  ASSERT_NE(restored, nullptr);
  EXPECT_TRUE(restored->hasRuby());
  EXPECT_EQ(restored->getRubyTexts(), (std::vector<std::string>{"", "xy", "", "z"}));
  for (uint16_t i = 0; i < 4; ++i) EXPECT_STREQ(restored->wordText(i), words[i].c_str());
}

TEST(PageSerialization, RubyLongerThanTheLimitIsLeftOut) {
  const ScopedTempDir tempDir;
  const std::string atLimit(TextBlock::MAX_RUBY_BYTES, 'r');
  const std::string tooLong(TextBlock::MAX_RUBY_BYTES + 1, 'r');
  const TextBlock block({"a", "b"}, {0, 10}, {EpdFontFamily::REGULAR, EpdFontFamily::REGULAR}, {}, {}, BlockStyle(),
                        {atLimit, tooLong});
  const auto restored = readBlock(serializedBlock(block, tempDir.path() / "long.bin"), tempDir.path() / "read.bin");
  ASSERT_NE(restored, nullptr);
  EXPECT_EQ(restored->getRubyTexts(), (std::vector<std::string>{atLimit, ""}));
}

TEST(PageSerialization, RejectsCorruptRubyEntries) {
  const ScopedTempDir tempDir;
  const TextBlock block({"a", "b", "c"}, {0, 10, 20}, kRegular3, {}, {}, BlockStyle(), {"x", "", "yz"});
  const std::string good = serializedBlock(block, tempDir.path() / "good.bin");
  ASSERT_NE(readBlock(good, tempDir.path() / "check.bin"), nullptr);

  // Header 7 bytes, arena 13 * 3 + 6 text bytes, then the ruby count and entries.
  const size_t count = 7 + 13 * 3 + 6;
  const size_t firstIndex = count + 2;
  const size_t firstLength = firstIndex + 2;
  const size_t secondIndex = firstLength + 4 + 1;
  const auto rejects = [&](const std::string& bytes) {
    return readBlock(bytes, tempDir.path() / "bad.bin") == nullptr;
  };

  std::string bad = good;
  putPod<uint16_t>(bad, count, 0);
  EXPECT_TRUE(rejects(bad)) << "zero count";
  bad = good;
  putPod<uint16_t>(bad, count, 4);
  EXPECT_TRUE(rejects(bad)) << "more entries than words";
  bad = good;
  putPod<uint16_t>(bad, firstIndex, 3);
  EXPECT_TRUE(rejects(bad)) << "index past the last word";
  bad = good;
  putPod<uint16_t>(bad, secondIndex, 0);
  EXPECT_TRUE(rejects(bad)) << "index not increasing";
  bad = good;
  putPod<uint32_t>(bad, firstLength, TextBlock::MAX_RUBY_BYTES + 1);
  EXPECT_TRUE(rejects(bad)) << "text over the limit";
  bad = good;
  putPod<uint32_t>(bad, firstLength, 0);
  EXPECT_TRUE(rejects(bad)) << "empty text";
  EXPECT_TRUE(rejects(good.substr(0, secondIndex + 3))) << "truncated";

  // An empty line cannot carry ruby.
  const TextBlock empty({}, {}, {}, {}, {});
  std::string emptyBytes = serializedBlock(empty, tempDir.path() / "empty.bin");
  emptyBytes[2] |= 4;
  EXPECT_TRUE(rejects(emptyBytes)) << "ruby flag on an empty line";
}

TEST(SectionFileVersion, OlderFinalAndPartialFilesAreNotReadable) {
  EXPECT_TRUE(isReadableSectionFileVersion(SECTION_FILE_VERSION));
  EXPECT_TRUE(isReadableSectionFileVersion(SECTION_FILE_PARTIAL_VERSION));
  EXPECT_FALSE(isReadableSectionFileVersion(SECTION_FILE_INCOMPLETE_VERSION));
  // Version 77 stored a ruby length for every word; its partial files carried 205.
  EXPECT_FALSE(isReadableSectionFileVersion(77));
  EXPECT_FALSE(isReadableSectionFileVersion(205));
  for (int version = 28; version < SECTION_FILE_VERSION; ++version) {
    EXPECT_FALSE(isReadableSectionFileVersion(static_cast<uint8_t>(version))) << version;
    EXPECT_FALSE(isReadableSectionFileVersion(static_cast<uint8_t>(0xFE - (version - 28)))) << "partial " << version;
  }
  // A partial version never collides with a finalized one.
  EXPECT_GT(SECTION_FILE_PARTIAL_VERSION, SECTION_FILE_VERSION);
}

// Pages laid out from a chapter with ruby read back from the cache exactly as laid out.
TEST(PageSerialization, CachedPagesMatchTheLaidOutPages) {
  const ScopedTempDir tempDir;
  std::string html = "<?xml version=\"1.0\" encoding=\"utf-8\"?><html><body>";
  for (int i = 0; i < 40; ++i) {
    html += "<p>Paragraph " + std::to_string(i) +
            " has <ruby>base<rp>(</rp><rt>reading</rt><rp>)</rp></ruby> text, <b>bold</b> words and "
            "<ruby>\xE6\xBC\xA2<rt>\xE3\x81\x8B\xE3\x82\x93</rt></ruby> so that it wraps across the page.</p>";
  }
  html += "</body></html>";
  const auto htmlPath = (tempDir.path() / "ruby.xhtml").string();
  {
    std::ofstream out(htmlPath, std::ios::binary);
    out << html;
  }

  GfxRenderer renderer;
  CssParser cssParser{"/tmp"};
  ChapterHtmlSlimParser parser{nullptr,
                               htmlPath,
                               renderer,
                               0,
                               1.0f,
                               false,
                               0,
                               static_cast<uint16_t>(renderer.getScreenWidth()),
                               static_cast<uint16_t>(renderer.getScreenHeight()),
                               false,
                               false,
                               {},
                               true,
                               "",
                               "",
                               0,
                               {},
                               nullptr,
                               &cssParser};
  std::vector<uint8_t> pageBuffer(4096);
  const auto pagePath = tempDir.path() / "page.bin";
  unsigned pages = 0;
  unsigned rubyLines = 0;
  parser.completePageFn = [&](std::unique_ptr<Page> page, auto, auto, auto) {
    ++pages;
    writePage(*page, pagePath, pageBuffer.data(), pageBuffer.size());
    const auto cached = readPage(pagePath);
    ASSERT_NE(cached, nullptr);
    ASSERT_EQ(cached->elements.size(), page->elements.size());
    for (size_t e = 0; e < page->elements.size(); ++e) {
      ASSERT_EQ(cached->elements[e]->getTag(), page->elements[e]->getTag());
      EXPECT_EQ(cached->elements[e]->xPos, page->elements[e]->xPos);
      EXPECT_EQ(cached->elements[e]->yPos, page->elements[e]->yPos);
      if (page->elements[e]->getTag() != TAG_PageLine) continue;
      const auto& laidOut = *static_cast<const PageLine&>(*page->elements[e]).getBlock();
      const auto& read = *static_cast<const PageLine&>(*cached->elements[e]).getBlock();
      ASSERT_EQ(read.wordCount(), laidOut.wordCount());
      for (uint16_t i = 0; i < laidOut.wordCount(); ++i) {
        EXPECT_STREQ(read.wordText(i), laidOut.wordText(i));
        EXPECT_EQ(read.wordXpos(i), laidOut.wordXpos(i));
        EXPECT_EQ(read.wordStyle(i), laidOut.wordStyle(i));
      }
      EXPECT_EQ(read.getRubyTexts(), laidOut.getRubyTexts());
      rubyLines += read.hasRuby();
    }
  };
  ASSERT_TRUE(parser.parseAndBuildPages());
  EXPECT_GT(pages, 1u);
  EXPECT_GE(rubyLines, 40u);
}
