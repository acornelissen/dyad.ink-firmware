// One pass over the store folder must find the same leftover temp files that a
// Storage.exists() per store and suffix would: name.tmp or name.part, with
// case ignored as FAT does.
#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "util/StoreRecovery.h"

namespace {

const char* const STORES[] = {"settings.json", "state.json", "opds.json", "opds_tokens.json", "pace.bin"};
constexpr size_t STORE_COUNT = sizeof(STORES) / sizeof(STORES[0]);

// The stores a folder listing says to recover, in store order.
std::vector<std::string> storesToRecover(const std::vector<std::string>& listing) {
  std::vector<bool> found(STORE_COUNT, false);
  for (const std::string& name : listing) {
    const int store = store_recovery::leftoverOf(name.c_str(), STORES, STORE_COUNT);
    if (store >= 0) found[store] = true;
  }
  std::vector<std::string> recover;
  for (size_t i = 0; i < STORE_COUNT; i++) {
    if (found[i]) recover.emplace_back(STORES[i]);
  }
  return recover;
}

using Names = std::vector<std::string>;

TEST(StoreRecovery, ATmpOrPartMarksItsStore) {
  EXPECT_EQ(storesToRecover({"state.json.tmp"}), Names{"state.json"});
  EXPECT_EQ(storesToRecover({"pace.bin.part"}), Names{"pace.bin"});
}

TEST(StoreRecovery, AnOrdinaryFolderNeedsNothing) {
  // The stores themselves and one folder per book.
  EXPECT_TRUE(storesToRecover({"settings.json", "state.json", "epub_1234567", "xtc_99", "pace.bin"}).empty());
  EXPECT_TRUE(storesToRecover({}).empty());
}

TEST(StoreRecovery, CaseIsIgnored) { EXPECT_EQ(storesToRecover({"STATE.JSON.TMP"}), Names{"state.json"}); }

TEST(StoreRecovery, OnlyTheExactSuffixesMatch) {
  EXPECT_TRUE(storesToRecover({"state.json.tmp.bak", "xstate.json.tmp", "state.json.tm", "state.jsontmp",
                               "state.json.parts", ".tmp", "state.json."})
                  .empty());
}

TEST(StoreRecovery, AStoreNamedLikeTheStartOfAnotherIsNotConfused) {
  EXPECT_EQ(storesToRecover({"opds_tokens.json.tmp"}), Names{"opds_tokens.json"});
  EXPECT_EQ(storesToRecover({"opds.json.part"}), Names{"opds.json"});
}

TEST(StoreRecovery, EveryStoreWithATempIsRecoveredOnceInStoreOrder) {
  // Both temps of one store mark it once: its recovery handles both.
  EXPECT_EQ(storesToRecover({"pace.bin.part", "epub_1", "settings.json.part", "settings.json.tmp", "state.json"}),
            (Names{"settings.json", "pace.bin"}));
}

}  // namespace
