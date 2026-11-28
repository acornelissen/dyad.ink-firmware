#include <gtest/gtest.h>

#include <cstdlib>
#include <map>
#include <new>

#include "FontCacheManager.h"
#include "FontDecompressor.h"
#include "HalMemory.h"
#include "SdCardFont.h"
#include "TtfEpdFont.h"

namespace {

bool countHeapAllocations = false;
size_t heapAllocationCount = 0;

// TTF fonts are PSRAM-gated and stubbed out on the host (see stubs/TtfEpdFont.h);
// every manager gets an empty map for that slot.
const std::map<int, TtfEpdFont*> kNoTtfFonts;

const SdCardFont::PrewarmCall* findCall(const SdCardFont& font, const uint8_t styleMask) {
  for (int i = 0; i < font.prewarmCallCount; i++) {
    if (font.prewarmCalls[i].styleMask == styleMask) return &font.prewarmCalls[i];
  }
  return nullptr;
}

}  // namespace

void* operator new(const size_t size) {
  if (countHeapAllocations) heapAllocationCount++;
  if (void* allocation = std::malloc(size)) return allocation;
  throw std::bad_alloc();
}

void operator delete(void* allocation) noexcept { std::free(allocation); }

void operator delete(void* allocation, size_t) noexcept { std::free(allocation); }

TEST(FontCacheManagerTest, PrewarmScopeBatchesEachFontAndResolvedStyleSeparately) {
  SdCardFont readerFont;
  SdCardFont fallbackFont;
  const std::map<int, EpdFontFamily> noBuiltinFonts;
  const std::map<int, SdCardFont*> sdFonts{{-17, &readerFont}, {23, &fallbackFont}};
  FontCacheManager manager(noBuiltinFonts, sdFonts, kNoTtfFonts);

  auto scope = manager.createPrewarmScope();
  manager.recordText("A", -17, EpdFontFamily::REGULAR);
  manager.recordText("B", -17, EpdFontFamily::BOLD);
  manager.recordText("C", 23, EpdFontFamily::REGULAR);
  scope.endScanAndPrewarm();

  ASSERT_EQ(2, readerFont.prewarmCallCount);
  const auto* regularCall = findCall(readerFont, 0x01);
  ASSERT_NE(nullptr, regularCall);
  EXPECT_STREQ("A", regularCall->text);
  EXPECT_FALSE(regularCall->accumulate);
  const auto* boldCall = findCall(readerFont, 0x02);
  ASSERT_NE(nullptr, boldCall);
  EXPECT_STREQ("B", boldCall->text);
  EXPECT_FALSE(boldCall->accumulate);

  ASSERT_EQ(1, fallbackFont.prewarmCallCount);
  EXPECT_STREQ("C", fallbackFont.prewarmCalls[0].text);
  EXPECT_EQ(0x01, fallbackFont.prewarmCalls[0].styleMask);
}

TEST(FontCacheManagerTest, PrewarmScopeMergesStylesThatResolveToTheSameSdFontData) {
  SdCardFont font;
  font.resolvedStyles[EpdFontFamily::BOLD] = EpdFontFamily::REGULAR;
  const std::map<int, EpdFontFamily> noBuiltinFonts;
  const std::map<int, SdCardFont*> sdFonts{{7, &font}};
  FontCacheManager manager(noBuiltinFonts, sdFonts, kNoTtfFonts);

  auto scope = manager.createPrewarmScope();
  manager.recordText("A", 7, EpdFontFamily::REGULAR);
  manager.recordText("B", 7, EpdFontFamily::BOLD);
  scope.endScanAndPrewarm();

  ASSERT_EQ(1, font.prewarmCallCount);
  EXPECT_STREQ("AB", font.prewarmCalls[0].text);
  EXPECT_EQ(0x01, font.prewarmCalls[0].styleMask);
}

TEST(FontCacheManagerTest, PrewarmScopeMergesBuiltInStylesThatShareFontData) {
  EpdFontData regularData{reinterpret_cast<const void*>(1)};
  EpdFontData boldData{reinterpret_cast<const void*>(1)};
  const EpdFontFamily family(&regularData, &boldData, &regularData, nullptr);
  const std::map<int, EpdFontFamily> builtinFonts{{5, family}};
  const std::map<int, SdCardFont*> noSdFonts;
  FontDecompressor decompressor;
  FontCacheManager manager(builtinFonts, noSdFonts, kNoTtfFonts);
  manager.setFontDecompressor(&decompressor);

  auto scope = manager.createPrewarmScope();
  manager.recordText("A", 5, EpdFontFamily::REGULAR);
  manager.recordText("B", 5, EpdFontFamily::BOLD);
  manager.recordText("C", 5, EpdFontFamily::ITALIC);
  scope.endScanAndPrewarm();

  ASSERT_EQ(2, decompressor.prewarmCallCount);
  const auto& first = decompressor.prewarmCalls[0];
  const auto& second = decompressor.prewarmCalls[1];
  const auto* regularCall = first.fontData == &regularData ? &first : &second;
  const auto* boldCall = first.fontData == &boldData ? &first : &second;
  EXPECT_STREQ("AC", regularCall->text);
  EXPECT_STREQ("B", boldCall->text);
}

TEST(FontCacheManagerTest, PrewarmScopePreservesUniqueMultibyteCodepoints) {
  SdCardFont font;
  const std::map<int, EpdFontFamily> noBuiltinFonts;
  const std::map<int, SdCardFont*> sdFonts{{7, &font}};
  FontCacheManager manager(noBuiltinFonts, sdFonts, kNoTtfFonts);

  auto scope = manager.createPrewarmScope();
  manager.recordText("\xC3\xA9\xE4\xB8\xAD\xF0\x9F\x98\x80\xC3\xA9", 7, EpdFontFamily::REGULAR);
  scope.endScanAndPrewarm();

  ASSERT_EQ(1, font.prewarmCallCount);
  EXPECT_STREQ("\xC3\xA9\xE4\xB8\xAD\xF0\x9F\x98\x80", font.prewarmCalls[0].text);
}

TEST(FontCacheManagerTest, PrewarmScanDoesNotAllocateHeapMemory) {
  SdCardFont font;
  const std::map<int, EpdFontFamily> noBuiltinFonts;
  const std::map<int, SdCardFont*> sdFonts{{7, &font}};
  FontCacheManager manager(noBuiltinFonts, sdFonts, kNoTtfFonts);

  heapAllocationCount = 0;
  countHeapAllocations = true;
  auto scope = manager.createPrewarmScope();
  manager.recordText("Repeated text: \xC3\xA9 \xE4\xB8\xAD \xF0\x9F\x98\x80", 7, EpdFontFamily::REGULAR);
  scope.endScanAndPrewarm();
  countHeapAllocations = false;

  EXPECT_EQ(0U, heapAllocationCount);
}

TEST(FontCacheManagerTest, IncrementalPrewarmRequestsAccumulation) {
  SdCardFont font;
  const std::map<int, EpdFontFamily> noBuiltinFonts;
  const std::map<int, SdCardFont*> sdFonts{{7, &font}};
  FontCacheManager manager(noBuiltinFonts, sdFonts, kNoTtfFonts);
  manager.prewarmCache(7, "title", 1);
  ASSERT_EQ(1, font.prewarmCallCount);
  EXPECT_TRUE(font.prewarmCalls[0].accumulate);
}

namespace {

// One font of each backend, for the persistence tests.
struct AllBackends {
  SdCardFont sdFont;
  TtfEpdFont ttfFont;
  EpdFontData builtinData{reinterpret_cast<const void*>(1)};
  FontDecompressor decompressor;
  std::map<int, EpdFontFamily> builtinFonts{{5, EpdFontFamily(&builtinData, nullptr, nullptr, nullptr)}};
  std::map<int, SdCardFont*> sdFonts{{7, &sdFont}};
  std::map<int, TtfEpdFont*> ttfFonts{{9, &ttfFont}};
  FontCacheManager manager{builtinFonts, sdFonts, ttfFonts};

  explicit AllBackends(const bool persistent) {
    manager.setFontDecompressor(&decompressor);
    manager.setPersistentCaches(persistent);
  }

  int clears() const { return sdFont.clearCacheCount + ttfFont.clearCacheCount + decompressor.clearCacheCount; }

  void renderPage(const char* text) {
    auto scope = manager.createPrewarmScope();
    manager.recordText(text, 5, EpdFontFamily::REGULAR);
    manager.recordText(text, 7, EpdFontFamily::REGULAR);
    manager.recordText(text, 9, EpdFontFamily::REGULAR);
    scope.endScanAndPrewarm();
  }
};

struct PsramGuard {
  explicit PsramGuard(const size_t bytes) { halMemoryTestPsramBytes = bytes; }
  ~PsramGuard() { halMemoryTestPsramBytes = 0; }
};

}  // namespace

TEST(FontCacheManagerTest, CachesPersistWhenTheBoardHasPsram) {
  const std::map<int, EpdFontFamily> noBuiltinFonts;
  const std::map<int, SdCardFont*> noSdFonts;
  {
    FontCacheManager manager(noBuiltinFonts, noSdFonts, kNoTtfFonts);
    EXPECT_FALSE(manager.persistentCaches());
  }
  PsramGuard psram(8 * 1024 * 1024);
  FontCacheManager manager(noBuiltinFonts, noSdFonts, kNoTtfFonts);
  EXPECT_TRUE(manager.persistentCaches());
}

TEST(FontCacheManagerTest, WithoutPersistenceEachScopeClearsOnEntryAndExitAndReplaces) {
  AllBackends fonts(false);
  {
    auto scope = fonts.manager.createPrewarmScope();
    EXPECT_EQ(3, fonts.clears());
    fonts.manager.recordText("ab", 5, EpdFontFamily::REGULAR);
    fonts.manager.recordText("ab", 7, EpdFontFamily::REGULAR);
    fonts.manager.recordText("ab", 9, EpdFontFamily::REGULAR);
    scope.endScanAndPrewarm();
    EXPECT_EQ(3, fonts.clears());
  }
  EXPECT_EQ(6, fonts.clears());
  ASSERT_EQ(1, fonts.decompressor.prewarmCallCount);
  EXPECT_FALSE(fonts.decompressor.prewarmCalls[0].merge);
  ASSERT_EQ(1, fonts.sdFont.prewarmCallCount);
  EXPECT_FALSE(fonts.sdFont.prewarmCalls[0].accumulate);
  ASSERT_EQ(1, fonts.ttfFont.prewarmCallCount);
  EXPECT_TRUE(fonts.ttfFont.prewarmCalls[0].build);
}

TEST(FontCacheManagerTest, PersistentScopesNeverClearAndOnlyAdd) {
  AllBackends fonts(true);
  fonts.renderPage("ab");
  fonts.renderPage("abc");  // a later page: each backend adds what it lacks
  EXPECT_EQ(0, fonts.clears());
  ASSERT_EQ(2, fonts.decompressor.prewarmCallCount);
  ASSERT_EQ(2, fonts.sdFont.prewarmCallCount);
  ASSERT_EQ(2, fonts.ttfFont.prewarmCallCount);
  for (int i = 0; i < 2; i++) {
    EXPECT_TRUE(fonts.decompressor.prewarmCalls[i].merge);
    EXPECT_TRUE(fonts.sdFont.prewarmCalls[i].accumulate);
    // TrueType's build() keeps the face's glyphs across scopes and adds the page's.
    EXPECT_TRUE(fonts.ttfFont.prewarmCalls[i].build);
  }
  EXPECT_STREQ("abc", fonts.sdFont.prewarmCalls[1].text);
}

TEST(FontCacheManagerTest, PersistentWholeSetPrewarmsAddInstead) {
  AllBackends fonts(true);
  fonts.manager.prewarmCache(7, "ab", 0x01, /*accumulate=*/false);
  fonts.manager.prewarmCache(9, "ab", 0x01, /*accumulate=*/false);
  ASSERT_EQ(1, fonts.sdFont.prewarmCallCount);
  EXPECT_TRUE(fonts.sdFont.prewarmCalls[0].accumulate);
  ASSERT_EQ(1, fonts.ttfFont.prewarmCallCount);
  EXPECT_TRUE(fonts.ttfFont.prewarmCalls[0].build);  // build() adds to the face; addCoverage() never flushes it
}

TEST(FontCacheManagerTest, PersistentCachesStillEmptyOnRequest) {
  AllBackends fonts(true);
  fonts.renderPage("ab");
  fonts.manager.clearCache();  // the memory manager's eviction sink
  EXPECT_EQ(3, fonts.clears());
  fonts.manager.releaseSdFontCaches();  // heap-critical transitions
  EXPECT_EQ(4, fonts.clears());         // the decompressor's cache is cleared again
  EXPECT_EQ(1, fonts.sdFont.releaseCount);
  EXPECT_EQ(1, fonts.ttfFont.releaseCount);
}

TEST(FontCacheManagerTest, ReleaseCallbackFiresOnReleaseSdFontCaches) {
  const std::map<int, EpdFontFamily> noBuiltinFonts;
  const std::map<int, SdCardFont*> noSdFonts;
  FontCacheManager manager(noBuiltinFonts, noSdFonts, kNoTtfFonts);

  int callbackCallCount = 0;
  manager.setReleaseCallback([](void* ctx) { (*static_cast<int*>(ctx))++; }, &callbackCallCount);

  manager.releaseSdFontCaches();
  EXPECT_EQ(1, callbackCallCount);
}

TEST(FontCacheManagerTest, IdleLookaheadDefaultsToOneForNonTtfFonts) {
  const std::map<int, EpdFontFamily> noBuiltinFonts;
  const std::map<int, SdCardFont*> noSdFonts;
  FontCacheManager manager(noBuiltinFonts, noSdFonts, kNoTtfFonts);

  EXPECT_EQ(1, manager.getIdleLookaheadPages(7));
}

TEST(FontCacheManagerTest, ReleaseForHeapKeepsPersistentCachesAndEmptiesOthers) {
  const std::map<int, EpdFontFamily> noBuiltinFonts;
  const std::map<int, SdCardFont*> noSdFonts;
  FontCacheManager manager(noBuiltinFonts, noSdFonts, kNoTtfFonts);
  int released = 0;
  manager.setReleaseCallback([](void* ctx) { (*static_cast<int*>(ctx))++; }, &released);
  manager.setPersistentCaches(true);
  manager.releaseCachesForHeap();
  EXPECT_EQ(released, 0);  // in PSRAM: emptying them frees none of the caller's heap
  manager.setPersistentCaches(false);
  manager.releaseCachesForHeap();
  EXPECT_EQ(released, 1);
  manager.setPersistentCaches(true);
  manager.releaseSdFontCaches();  // an explicit release still empties them
  EXPECT_EQ(released, 2);
}
