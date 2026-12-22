#include <HalMemory.h>
#include <HalStorage.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <new>
#include <string>
#include <vector>

#include "Epub/BookMetadataCache.h"
#include "ZipFile.h"
#include "test/ScopedTempDir.h"

// Counting allocator: heap bytes allocated while `counting` is set and not yet freed.
namespace heap {
bool counting = false;
size_t live = 0;

struct alignas(std::max_align_t) Header {
  size_t size;
  bool counted;
};

void* allocate(const size_t size) {
  auto* header = static_cast<Header*>(std::malloc(sizeof(Header) + size));
  if (!header) return nullptr;
  header->size = size;
  header->counted = counting;
  if (counting) live += size;
  return header + 1;
}

void release(void* p) {
  if (!p) return;
  auto* header = static_cast<Header*>(p) - 1;
  if (header->counted) live -= header->size;
  std::free(header);
}
}  // namespace heap

void* operator new(const size_t size) {
  void* p = heap::allocate(size);
  if (!p) throw std::bad_alloc();
  return p;
}
void* operator new[](const size_t size) { return operator new(size); }
void* operator new(const size_t size, const std::nothrow_t&) noexcept { return heap::allocate(size); }
void* operator new[](const size_t size, const std::nothrow_t&) noexcept { return heap::allocate(size); }
void operator delete(void* p) noexcept { heap::release(p); }
void operator delete[](void* p) noexcept { heap::release(p); }
void operator delete(void* p, size_t) noexcept { heap::release(p); }
void operator delete[](void* p, size_t) noexcept { heap::release(p); }

namespace {

std::string chapterHref(const int i) { return "OEBPS/Text/chapter" + std::to_string(i) + ".xhtml"; }
// Empty chapters, some across the window edge at item 32, give equal running totals.
uint32_t chapterBytes(const int i) {
  return (i % 37 == 5 || (i >= 30 && i < 35)) ? 0 : 1500 + static_cast<uint32_t>(i) * 7919 % 30000;
}

// Writes book.bin through the cache's own writer; returns every chapter's cumulative size.
std::vector<uint32_t> buildBook(const std::string& dir, const int spineCount) {
  zipEntrySizes.clear();
  std::vector<uint32_t> cumulative;
  for (int i = 0; i < spineCount; i++) {
    zipEntrySizes[chapterHref(i)] = chapterBytes(i);
    cumulative.push_back((i > 0 ? cumulative.back() : 0) + chapterBytes(i));
  }
  BookMetadataCache cache(dir);
  EXPECT_TRUE(cache.beginWrite() && cache.beginContentOpfPass());
  for (int i = 0; i < spineCount; i++) cache.createSpineEntry(chapterHref(i));
  EXPECT_TRUE(cache.endContentOpfPass() && cache.beginTocPass());
  for (int i = 0; i < spineCount; i++) cache.createTocEntry("Chapter " + std::to_string(i), chapterHref(i), "", 1);
  EXPECT_TRUE(cache.endTocPass() && cache.endWrite());
  EXPECT_TRUE(cache.buildBookBin("book.epub", {}));
  EXPECT_TRUE(cache.cleanupTmpFiles());
  return cumulative;
}

}  // namespace

// A loaded book must not hold heap per chapter: 5,000 chapters may hold at most 1 KB more than 30.
TEST(BookMetadataCacheHeap, ResidentHeapDoesNotGrowWithSpineCount) {
  size_t resident[2] = {};
  for (const int spineCount : {30, 5000}) {
    const ScopedTempDir tempDir;
    const auto cacheDir = tempDir.path().string();
    const std::vector<uint32_t> cumulative = buildBook(cacheDir, spineCount);
    BookMetadataCache cache(cacheDir);
    heap::live = 0;
    heap::counting = true;
    EXPECT_TRUE(cache.load());
    const size_t loaded = heap::live;
    for (int i = 0; i < spineCount; i++) EXPECT_EQ(cache.getCumulativeSize(i), cumulative[i]) << "spine " << i;
    EXPECT_EQ(heap::live, loaded) << spineCount << " chapters";
    heap::counting = false;
    resident[spineCount == 5000] = loaded;
  }
  EXPECT_LE(resident[1], resident[0] + 1024) << "30 chapters: " << resident[0] << " B";
}

// book.bin cut short inside a window: the window answers the total before it, never less.
TEST(BookMetadataCacheSizes, TruncatedWindowFallsBackToTheTotalBeforeIt) {
  const ScopedTempDir tempDir;
  const auto cacheDir = tempDir.path().string();
  const std::vector<uint32_t> cumulative = buildBook(cacheDir, 100);
  const auto path = tempDir.path() / "book.bin";
  std::ifstream in(path, std::ios::binary);
  const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  const size_t href = bytes.find(chapterHref(64));
  ASSERT_NE(href, std::string::npos);
  BookMetadataCache cache(cacheDir);
  ASSERT_TRUE(cache.load());
  EXPECT_EQ(cache.getCumulativeSize(0), cumulative[0]);
  std::filesystem::resize_file(path, href + chapterHref(64).size());  // just before item 64's size
  EXPECT_EQ(cache.getCumulativeSize(63), cumulative[63]);
  EXPECT_EQ(cache.getCumulativeSize(64), cumulative[63]);
  // A lookup into that window tries the refill once and keeps the fallback; the next lookup retries.
  for (int attempt = 0; attempt < 2; attempt++) {
    const int opens = Storage.readOpens;
    EXPECT_EQ(cache.getSpineIndexForSize(cumulative[70]), 95);
    EXPECT_EQ(Storage.readOpens - opens, 1) << "attempt " << attempt;
  }
}

// The lookup answers what a scan of every item answers, for every boundary, and reads at most one window.
TEST(BookMetadataCacheSizes, SpineIndexForSizeMatchesLinearScan) {
  for (const int spineCount : {100, 5000}) {
    const ScopedTempDir tempDir;
    const auto cacheDir = tempDir.path().string();
    const std::vector<uint32_t> cumulative = buildBook(cacheDir, spineCount);
    BookMetadataCache scanned(cacheDir);
    BookMetadataCache cache(cacheDir);
    ASSERT_TRUE(scanned.load() && cache.load());
    std::vector<uint32_t> totals;
    for (int i = 0; i < spineCount; i++) totals.push_back(scanned.getCumulativeSize(i));
    const uint32_t bookSize = cumulative.back();
    std::vector<uint32_t> targets = {0, bookSize - 1, bookSize, bookSize + 1, 0};
    for (const uint32_t total : cumulative) targets.insert(targets.end(), {total - 1, total, total + 1});
    for (const uint32_t size : targets) {
      int expected = -1;
      for (int i = 0; i < spineCount && expected < 0; i++) {
        if (totals[i] >= size) expected = i;
      }
      const int opens = Storage.readOpens;
      EXPECT_EQ(cache.getSpineIndexForSize(size), expected) << spineCount << " items, size " << size;
      EXPECT_LE(Storage.readOpens - opens, 1) << spineCount << " items, size " << size;
    }
  }
}

namespace {

// A contents with anchors, nested levels, several entries per chapter and one entry outside the
// spine. Titles are `titleBytes` long so a test can push the entries past the RAM table limit.
void buildBookWithContents(const std::string& dir, const int spineCount, const size_t titleBytes) {
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  zipEntrySizes.clear();
  for (int i = 0; i < spineCount; i++) zipEntrySizes[chapterHref(i)] = chapterBytes(i);
  BookMetadataCache cache(dir);
  ASSERT_TRUE(cache.beginWrite() && cache.beginContentOpfPass());
  for (int i = 0; i < spineCount; i++) cache.createSpineEntry(chapterHref(i));
  ASSERT_TRUE(cache.endContentOpfPass() && cache.beginTocPass());
  for (int i = 0; i < spineCount; i++) {
    std::string title = "Chapter " + std::to_string(i) + " \xC3\xA9";
    title.resize(std::max(title.size(), titleBytes), 'x');
    cache.createTocEntry(title, chapterHref(i), "", 1);
    if (i % 3 == 0) cache.createTocEntry(title + " part", chapterHref(i), "sec" + std::to_string(i), 2);
  }
  cache.createTocEntry("Notes", "OEBPS/Text/missing.xhtml", "n1", 1);
  ASSERT_TRUE(cache.endTocPass() && cache.endWrite());
  ASSERT_TRUE(cache.buildBookBin("book.epub", {"Title", "Author", "en", "", ""}));
  ASSERT_TRUE(cache.cleanupTmpFiles());
}

void expectSameEntries(BookMetadataCache& expected, BookMetadataCache& actual) {
  ASSERT_EQ(actual.getSpineCount(), expected.getSpineCount());
  ASSERT_EQ(actual.getTocCount(), expected.getTocCount());
  for (int i = 0; i < expected.getSpineCount(); i++) {
    const auto want = expected.getSpineEntry(i);
    const auto got = actual.getSpineEntry(i);
    EXPECT_EQ(got.href, want.href) << "spine " << i;
    EXPECT_EQ(got.cumulativeSize, want.cumulativeSize) << "spine " << i;
    EXPECT_EQ(got.tocIndex, want.tocIndex) << "spine " << i;
  }
  for (int i = 0; i < expected.getTocCount(); i++) {
    const auto want = expected.getTocEntry(i);
    const auto got = actual.getTocEntry(i);
    EXPECT_EQ(got.title, want.title) << "toc " << i;
    EXPECT_EQ(got.href, want.href) << "toc " << i;
    EXPECT_EQ(got.anchor, want.anchor) << "toc " << i;
    EXPECT_EQ(got.level, want.level) << "toc " << i;
    EXPECT_EQ(got.spineIndex, want.spineIndex) << "toc " << i;
  }
}

// Sets the PSRAM the cache sees for one test and clears the allocation counters.
struct PsramBoard {
  explicit PsramBoard(const size_t bytes) {
    halMemoryTestPsramBytes = bytes;
    halMemoryTestPsramAllocations = 0;
  }
  ~PsramBoard() { halMemoryTestPsramBytes = 0; }
};

constexpr size_t EIGHT_MB = 8u << 20;

}  // namespace

// With PSRAM every spine and contents entry matches the card's copy, and later lookups no longer
// read the card: overwriting book.bin changes nothing. Closing the book frees the table.
TEST(BookMetadataCacheEntries, PsramTableServesTheSameEntriesAsTheCard) {
  const ScopedTempDir tempDir;
  const auto cacheDir = tempDir.path().string();
  buildBookWithContents(cacheDir, 450, 0);
  BookMetadataCache fromCard(cacheDir);
  ASSERT_TRUE(fromCard.load());
  {
    PsramBoard board(0);
    fromCard.getSpineEntry(0);  // decides now: no PSRAM, so the card
  }
  PsramBoard board(EIGHT_MB);
  {
    auto fromRam = std::make_unique<BookMetadataCache>(cacheDir);
    ASSERT_TRUE(fromRam->load());
    expectSameEntries(fromCard, *fromRam);
    EXPECT_EQ(halMemoryTestPsramAllocations, 1);
    EXPECT_GT(halMemoryTestPsramLive, 0u);
    EXPECT_LE(halMemoryTestPsramLive, std::filesystem::file_size(cacheDir + "/book.bin"));

    // Snapshot what the card says, then wipe it; the RAM copy must still answer the same.
    std::vector<BookMetadataCache::TocEntry> toc;
    for (int i = 0; i < fromCard.getTocCount(); i++) toc.push_back(fromCard.getTocEntry(i));
    const std::string path = cacheDir + "/book.bin";
    const auto size = std::filesystem::file_size(path);
    {
      std::ofstream out(path, std::ios::binary | std::ios::in);
      out.seekp(64);
      out << std::string(size - 64, '\0');
    }
    for (int i = 0; i < static_cast<int>(toc.size()); i++) {
      EXPECT_EQ(fromRam->getTocEntry(i).title, toc[i].title) << "toc " << i;
    }
    EXPECT_EQ(fromRam->getSpineEntry(449).href, chapterHref(449));
    fromRam.reset();
  }
  EXPECT_EQ(halMemoryTestPsramLive, 0u);
}

// Entries over the limit stay on the card, read exactly as without PSRAM.
TEST(BookMetadataCacheEntries, OverTheLimitStaysOnTheCard) {
  const ScopedTempDir tempDir;
  const auto cacheDir = tempDir.path().string();
  buildBookWithContents(cacheDir, 2000, 200);
  ASSERT_GT(std::filesystem::file_size(cacheDir + "/book.bin"), BookMetadataCache::ENTRY_TABLE_MAX_BYTES + 1024);
  BookMetadataCache fromCard(cacheDir);
  ASSERT_TRUE(fromCard.load());
  PsramBoard board(EIGHT_MB);
  BookMetadataCache large(cacheDir);
  ASSERT_TRUE(large.load());
  expectSameEntries(fromCard, large);
  EXPECT_EQ(halMemoryTestPsramAllocations, 0);
  EXPECT_EQ(halMemoryTestPsramLive, 0u);
}

// A board without PSRAM never asks for the table and keeps reading the card.
TEST(BookMetadataCacheEntries, WithoutPsramTheTableIsNeverAllocated) {
  const ScopedTempDir tempDir;
  const auto cacheDir = tempDir.path().string();
  buildBookWithContents(cacheDir, 120, 0);
  PsramBoard board(0);
  BookMetadataCache cache(cacheDir);
  ASSERT_TRUE(cache.load());
  for (int i = 0; i < cache.getSpineCount(); i++) EXPECT_EQ(cache.getSpineEntry(i).href, chapterHref(i));
  for (int i = 0; i < cache.getTocCount(); i++) cache.getTocEntry(i);
  EXPECT_EQ(halMemoryTestPsramAllocations, 0);
  EXPECT_EQ(halMemoryTestPsramLive, 0u);
}

// A contents entry that points past the end of book.bin keeps the whole book on the card.
TEST(BookMetadataCacheEntries, EntryOutsideTheFileStaysOnTheCard) {
  const ScopedTempDir tempDir;
  const auto cacheDir = tempDir.path().string();
  buildBookWithContents(cacheDir, 40, 0);
  const std::string path = cacheDir + "/book.bin";
  BookMetadataCache probe(cacheDir);
  ASSERT_TRUE(probe.load());
  const int lastToc = probe.getSpineCount() + probe.getTocCount() - 1;
  const std::string firstTitle = probe.getTocEntry(0).title;
  {
    // Header: version byte, then the LUT offset.
    std::ifstream in(path, std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    uint32_t lutOffset;
    memcpy(&lutOffset, bytes.data() + 1, sizeof(lutOffset));
    std::fstream out(path, std::ios::binary | std::ios::in | std::ios::out);
    out.seekp(lutOffset + sizeof(uint32_t) * lastToc);
    const uint32_t pastTheEnd = static_cast<uint32_t>(bytes.size()) - 2;
    out.write(reinterpret_cast<const char*>(&pastTheEnd), sizeof(pastTheEnd));
  }
  PsramBoard board(EIGHT_MB);
  BookMetadataCache cache(cacheDir);
  ASSERT_TRUE(cache.load());
  EXPECT_EQ(cache.getSpineEntry(0).href, chapterHref(0));
  EXPECT_EQ(cache.getTocEntry(0).title, firstTitle);
  EXPECT_EQ(halMemoryTestPsramAllocations, 1);
  EXPECT_EQ(halMemoryTestPsramLive, 0u);
}

TEST(BookMetadataCacheSizes, CachedProgressReadsOnlyRequiredSpines) {
  for (const int count : {30, 5000}) {
    const ScopedTempDir tempDir;
    const auto dir = tempDir.path().string();
    const auto cumulative = buildBook(dir, count);
    uint32_t before = 0, through = 0, total = 0, first = 0;
    for (const int spine : {0, 5, count - 1, count}) {
      uint16_t spineCount = 0;
      ASSERT_TRUE(BookMetadataCache::readProgressSizes(dir, spine, before, through, total, first, &spineCount));
      EXPECT_EQ(spineCount, count);
      EXPECT_EQ(first, cumulative.front());
      EXPECT_EQ(total, cumulative.back());
      EXPECT_EQ(before, spine ? cumulative[spine - 1] : 0);
      EXPECT_EQ(through, cumulative[std::min(spine, count - 1)]);
    }
    EXPECT_FALSE(BookMetadataCache::readProgressSizes(dir, count + 1, before, through, total, first));
    std::filesystem::resize_file(tempDir.path() / "book.bin", 8);
    EXPECT_FALSE(BookMetadataCache::readProgressSizes(dir, 0, before, through, total, first));
  }
}

// A nav title with soft hyphens (Calibre adds them to every HTML file) is stored without them.
TEST(BookMetadataCacheToc, TitleIsStoredWithoutSoftHyphens) {
  const ScopedTempDir tempDir;
  zipEntrySizes.clear();
  zipEntrySizes[chapterHref(0)] = 1000;
  BookMetadataCache cache(tempDir.path().string());
  ASSERT_TRUE(cache.beginWrite() && cache.beginContentOpfPass());
  cache.createSpineEntry(chapterHref(0));
  ASSERT_TRUE(cache.endContentOpfPass() && cache.beginTocPass());
  cache.createTocEntry(
      "\xC2\xAD"
      "Ca\xC2\xADp\xC3\xADtu\xC2\xADlo 1\xC2\xAD"
      // A soft hyphen between a letter and its combining mark must not stop them composing.
      " caf"
      "e\xC2\xAD\xCC\x81",
      chapterHref(0), "", 1);
  ASSERT_TRUE(cache.endTocPass() && cache.endWrite());
  ASSERT_TRUE(cache.buildBookBin("book.epub", {}));
  ASSERT_TRUE(cache.load());
  EXPECT_EQ(cache.getTocEntry(0).title, "Cap\xC3\xADtulo 1 caf\xC3\xA9");
}

// Books with 400 or more spine items find a TOC entry's chapter through the hash index.
TEST(BookMetadataCacheToc, EntriesPointAtTheirSpineItemWithAndWithoutTheIndex) {
  for (const int spineCount : {30, 1000}) {
    const ScopedTempDir tempDir;
    BookMetadataCache cache(tempDir.path().string());
    ASSERT_TRUE(cache.beginWrite() && cache.beginContentOpfPass());
    for (int i = 0; i < spineCount; i++) cache.createSpineEntry(chapterHref(i));
    ASSERT_TRUE(cache.endContentOpfPass() && cache.beginTocPass());
    for (int i = spineCount - 1; i >= 0; i--) cache.createTocEntry("Chapter", chapterHref(i), "", 1);
    cache.createTocEntry("Missing", "OEBPS/Text/missing.xhtml", "", 1);
    ASSERT_TRUE(cache.endTocPass() && cache.endWrite());
    ASSERT_TRUE(cache.buildBookBin("book.epub", {}));
    ASSERT_TRUE(cache.load());
    for (int i = 0; i < spineCount; i++) {
      EXPECT_EQ(cache.getTocEntry(i).spineIndex, spineCount - 1 - i) << spineCount << " chapters, entry " << i;
    }
    EXPECT_EQ(cache.getTocEntry(spineCount).spineIndex, -1) << spineCount << " chapters";
  }
}
