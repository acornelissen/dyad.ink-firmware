// dip-gya: Look up's entry on the panel the selection is not on: which panel
// is which, when the resting selection is looked up, and how the entry is
// fitted to the panel.
#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "dyadink/LookupPeek.h"
#include "dyadink/SpreadLayout.h"

using lookup_peek::EntryOnPanel;
using lookup_peek::layOut;
using lookup_peek::NOTHING_DUE;
using lookup_peek::Panel;
using lookup_peek::Plan;
using lookup_peek::REST_MS;
using lookup_peek::Source;
using lookup_peek::Step;

namespace {

// Every byte 10 px wide, a space 10 px.
int calls = 0;
int measure(const std::string_view run, bool) {
  ++calls;
  return static_cast<int>(run.size()) * 10;
}

std::vector<std::string> texts(const lookup_peek::Layout& layout) {
  std::vector<std::string> out;
  for (const auto& line : layout.lines) out.emplace_back(line.text);
  return out;
}

using Lines = std::vector<std::string>;

}  // namespace

// One pass of the loop: the step the plan asks for, with no key down and the entry's panel idle.
Step pass(Plan& plan, const uint32_t now, const Source source = Source::Ready, const bool keyDown = false,
          const bool busy = false) {
  return plan.next(now, keyDown, source, busy);
}

TEST(LookupPeekPlan, NothingIsDueBeforeASelectionShows) {
  Plan plan;
  EXPECT_EQ(pass(plan, 5000), Step::None);
  EXPECT_EQ(plan.msUntilDue(5000, false), NOTHING_DUE);
}

TEST(LookupPeekPlan, OpenLookUpAndDrawAreSeparatePassesAfterTheRest) {
  Plan plan;
  plan.shown(1000, true);
  EXPECT_EQ(pass(plan, 1000 + REST_MS - 1, Source::Closed), Step::None);
  EXPECT_EQ(pass(plan, 1000 + REST_MS, Source::Closed), Step::Open);
  EXPECT_EQ(plan.msUntilDue(1000 + REST_MS, false), 0u);  // no light sleep between the steps
  EXPECT_EQ(pass(plan, 1000 + REST_MS + 10), Step::LookUp);
  EXPECT_EQ(pass(plan, 1000 + REST_MS + 20), Step::Draw);
  EXPECT_EQ(pass(plan, 1000 + REST_MS + 30), Step::None);
  EXPECT_EQ(plan.msUntilDue(9000, false), NOTHING_DUE);
}

TEST(LookupPeekPlan, AKeyDownHoldsEachStep) {
  Plan plan;
  plan.shown(0, true);
  EXPECT_EQ(pass(plan, REST_MS + 500, Source::Ready, true), Step::None);
  EXPECT_EQ(pass(plan, REST_MS + 600), Step::LookUp);
  EXPECT_EQ(pass(plan, REST_MS + 610, Source::Ready, true), Step::None);
  EXPECT_EQ(pass(plan, REST_MS + 620), Step::Draw);
}

TEST(LookupPeekPlan, ANewSelectionDropsTheEntryLookedUpForTheLast) {
  Plan plan;
  plan.shown(0, true);
  EXPECT_EQ(pass(plan, REST_MS), Step::LookUp);
  plan.shown(REST_MS + 5, true);
  EXPECT_EQ(pass(plan, REST_MS + 10), Step::None);
  EXPECT_EQ(pass(plan, 2 * REST_MS + 5), Step::LookUp);  // its own lookup, not the last one's draw
  EXPECT_EQ(pass(plan, 2 * REST_MS + 15), Step::Draw);
}

TEST(LookupPeekPlan, ANewSelectionStartsTheRestOver) {
  Plan plan;
  plan.shown(0, true);
  plan.shown(300, true);
  EXPECT_EQ(pass(plan, REST_MS), Step::None);
  EXPECT_EQ(pass(plan, 300 + REST_MS), Step::LookUp);
}

TEST(LookupPeekPlan, TheDrawWaitsForPanelBsRefreshWithoutSpinning) {
  Plan plan;
  plan.shown(0, true);
  EXPECT_EQ(pass(plan, REST_MS, Source::Ready, false, true), Step::LookUp);  // the lookup needs no panel
  EXPECT_EQ(pass(plan, REST_MS + 10, Source::Ready, false, true), Step::None);
  EXPECT_EQ(plan.msUntilDue(REST_MS + 10, true), lookup_peek::BUSY_RETRY_MS);
  EXPECT_EQ(pass(plan, REST_MS + 60), Step::Draw);
}

TEST(LookupPeekPlan, TheRestCountsFromTheEndOfTheSelectionPanelsRefresh) {
  Plan plan;
  plan.shown(0, true);
  plan.framePending(100);  // the highlight's panel is still refreshing
  plan.framePending(300);
  EXPECT_EQ(pass(plan, REST_MS), Step::None);
  EXPECT_EQ(plan.msUntilDue(REST_MS, false), 300u);
  EXPECT_EQ(pass(plan, 300 + REST_MS - 1), Step::None);
  EXPECT_EQ(pass(plan, 300 + REST_MS), Step::LookUp);
  plan.framePending(300 + REST_MS + 5);  // after the rest: no effect
  EXPECT_EQ(pass(plan, 300 + REST_MS + 10), Step::Draw);
}

TEST(LookupPeekPlan, ADrawAKeyGotAheadOfIsDoneOnceTheKeyIsUp) {
  Plan plan;
  plan.shown(0, true);
  EXPECT_EQ(pass(plan, REST_MS), Step::LookUp);
  EXPECT_EQ(pass(plan, REST_MS + 10), Step::Draw);
  plan.deferred(REST_MS + 12);  // a key went down before its refresh
  EXPECT_EQ(plan.msUntilDue(REST_MS + 12, false), 0u);
  EXPECT_EQ(pass(plan, REST_MS + 20, Source::Ready, true), Step::None);
  EXPECT_EQ(pass(plan, REST_MS + 30), Step::Draw);  // the result kept, not looked up again
  EXPECT_EQ(pass(plan, REST_MS + 40), Step::None);
  // A fixed message the same way.
  plan.shown(1000, false);
  EXPECT_EQ(pass(plan, 1000 + REST_MS), Step::ShowTooLong);
  plan.deferred(1000 + REST_MS + 2);
  EXPECT_EQ(pass(plan, 1000 + REST_MS + 10), Step::ShowTooLong);
}

TEST(LookupPeekPanels, ReopenedOnPanelBOnlyWhileTheSpreadIsOnScreen) {
  // Page N on panel A: the spread stands, whatever panel A showed before.
  EXPECT_TRUE(lookup_peek::keepsSpread(false, 4, false));
  // Page N on panel B (mirrored, or the word was on the right-hand page):
  // only if panel A still shows the reader's page, not a menu or the
  // definition screen, which would otherwise stay there.
  EXPECT_TRUE(lookup_peek::keepsSpread(false, 5, true));
  EXPECT_FALSE(lookup_peek::keepsSpread(false, 5, false));
  EXPECT_FALSE(lookup_peek::keepsSpread(true, 4, false));
  EXPECT_TRUE(lookup_peek::keepsSpread(true, 5, false));
}

TEST(LookupPeekPlan, ADictionaryWithoutItsIndexIsNotSearched) {
  Plan plan;
  plan.shown(0, true);
  EXPECT_EQ(pass(plan, REST_MS, Source::NeedsIndex), Step::ShowNeedsIndex);
  EXPECT_EQ(pass(plan, REST_MS + 10, Source::NeedsIndex), Step::None);
}

TEST(LookupPeekPlan, ADictionaryThatWouldNotOpenSaysSo) {
  Plan plan;
  plan.shown(0, true);
  EXPECT_EQ(pass(plan, REST_MS, Source::Failed), Step::ShowFailed);
}

TEST(LookupPeekPlan, ASelectionTooLongToLookUpOpensNothing) {
  Plan plan;
  plan.shown(0, false);
  EXPECT_EQ(pass(plan, REST_MS, Source::Closed), Step::ShowTooLong);
}

TEST(LookupPeekPlan, AFixedMessageIsDrawnOnceNotAfterEveryRest) {
  Plan plan;
  plan.shown(0, true);
  EXPECT_EQ(pass(plan, REST_MS, Source::NeedsIndex), Step::ShowNeedsIndex);
  plan.shown(1000, true);
  EXPECT_EQ(pass(plan, 1000 + REST_MS, Source::NeedsIndex), Step::None);
  EXPECT_EQ(plan.msUntilDue(1000 + REST_MS, false), NOTHING_DUE);
  // Too long: once, then again only after something else was shown.
  plan.shown(2000, false);
  EXPECT_EQ(pass(plan, 2000 + REST_MS), Step::ShowTooLong);
  plan.shown(3000, false);
  EXPECT_EQ(pass(plan, 3000 + REST_MS), Step::None);
  plan.shown(4000, true);
  EXPECT_EQ(pass(plan, 4000 + REST_MS), Step::LookUp);
  EXPECT_EQ(pass(plan, 4000 + REST_MS + 10), Step::Draw);
  plan.shown(5000, false);
  EXPECT_EQ(pass(plan, 5000 + REST_MS), Step::ShowTooLong);
}

TEST(LookupPeekPlan, AFixedMessageWaitsForPanelB) {
  Plan plan;
  plan.shown(0, false);
  EXPECT_EQ(pass(plan, REST_MS, Source::Ready, false, true), Step::None);
  EXPECT_EQ(pass(plan, REST_MS + 50), Step::ShowTooLong);
}

TEST(LookupPeekPlan, SaysHowSoonTheRestEnds) {
  Plan plan;
  plan.shown(1000, true);
  EXPECT_EQ(plan.msUntilDue(1000, false), REST_MS);
  EXPECT_EQ(plan.msUntilDue(1300, false), REST_MS - 300);
  EXPECT_EQ(plan.msUntilDue(1000 + REST_MS + 50, false), 0u);
}

TEST(LookupPeekPlan, TheRestSurvivesTheClockWrapping) {
  Plan plan;
  plan.shown(UINT32_MAX - 100, true);
  EXPECT_EQ(pass(plan, REST_MS - 102), Step::None);
  EXPECT_EQ(pass(plan, REST_MS - 101), Step::LookUp);
}

TEST(LookupPeekPlan, WhatWasPaintedOverIsShownAgainAtOnce) {
  Plan plan;
  plan.paintedOver(100);  // nothing shown yet: nothing to show again
  EXPECT_EQ(pass(plan, 100), Step::None);
  plan.shown(0, true);
  EXPECT_EQ(pass(plan, REST_MS), Step::LookUp);
  EXPECT_EQ(pass(plan, REST_MS + 10), Step::Draw);
  plan.paintedOver(5000);
  EXPECT_EQ(pass(plan, 5000), Step::LookUp);
  EXPECT_EQ(pass(plan, 5010), Step::Draw);
  plan.shown(6000, false);
  EXPECT_EQ(pass(plan, 6000 + REST_MS), Step::ShowTooLong);
  plan.paintedOver(7000);
  EXPECT_EQ(pass(plan, 7000), Step::ShowTooLong);  // a fixed message too
}

TEST(LookupPeekPlan, PaintedOverDuringARestKeepsTheRest) {
  Plan plan;
  plan.shown(0, true);
  pass(plan, REST_MS);
  pass(plan, REST_MS + 10);
  plan.shown(1000, true);  // a new selection, resting
  plan.paintedOver(1100);
  EXPECT_EQ(pass(plan, 1100), Step::None);
  EXPECT_EQ(pass(plan, 1000 + REST_MS), Step::LookUp);
}

TEST(LookupPeekPanels, EachPageIsPickedOnThePanelTheSpreadShowsItOn) {
  for (const bool staggered : {false, true}) {
    for (const bool mirrored : {false, true}) {
      for (const uint16_t count : {1, 2, 5, 6}) {
        for (uint16_t page = 0; page < count; ++page) {
          auto shown = spread::shownPages(page, count, staggered);
          if (mirrored) shown = spread::mirror(shown);
          if (shown.a >= 0) EXPECT_EQ(lookup_peek::selectionPanel(true, mirrored, shown.a), Panel::A);
          if (shown.b >= 0) EXPECT_EQ(lookup_peek::selectionPanel(true, mirrored, shown.b), Panel::B);
        }
      }
    }
  }
}

TEST(LookupPeekPanels, OffASpreadTheSelectionStaysOnPanelA) {
  for (int page = 0; page < 4; ++page) {
    EXPECT_EQ(lookup_peek::selectionPanel(false, false, page), Panel::A);
    EXPECT_EQ(lookup_peek::selectionPanel(false, true, page), Panel::A);
  }
}

TEST(LookupPeekPanels, TheEntryGoesToTheOtherPanel) {
  EXPECT_EQ(lookup_peek::other(Panel::A), Panel::B);
  EXPECT_EQ(lookup_peek::other(Panel::B), Panel::A);
}

TEST(LookupPeekPanels, TheEntryIsPaintedOverOnlyByARefreshOfItsOwnPanel) {
  EntryOnPanel entry;
  EXPECT_FALSE(entry.paintedOver(3, 7));  // nothing drawn yet
  entry.drew(Panel::B, 7);
  EXPECT_FALSE(entry.paintedOver(4, 7));  // panel A refreshed: the entry on B is untouched
  EXPECT_TRUE(entry.paintedOver(4, 8));
  EXPECT_FALSE(entry.paintedOver(4, 9));  // once
  entry.drew(Panel::A, 4);
  EXPECT_FALSE(entry.paintedOver(4, 9));
  EXPECT_TRUE(entry.paintedOver(5, 9));
}

// Page N on panel A, N+1 on panel B. The selection crosses from N onto N+1:
// one refresh where it lands, then, after the rest, one where the entry goes.
// The page left behind keeps its highlight until then.
TEST(LookupPeekPanels, ACrossingCostsTwoRefreshes) {
  Plan plan;
  EntryOnPanel entry;
  uint32_t refreshes[2] = {0, 0};  // panel A's, panel B's
  const auto index = [](const Panel p) { return p == Panel::A ? 0 : 1; };
  const auto frame = [&](const int page) {
    const Panel panel = lookup_peek::selectionPanel(true, false, page);
    ++refreshes[index(panel)];
    return panel;
  };
  Panel selection = frame(0);
  EXPECT_EQ(selection, Panel::A);
  plan.shown(0, true);
  EXPECT_EQ(pass(plan, REST_MS), Step::LookUp);
  EXPECT_EQ(pass(plan, REST_MS + 10), Step::Draw);
  ++refreshes[index(lookup_peek::other(selection))];
  entry.drew(lookup_peek::other(selection), refreshes[1]);
  const uint32_t before[2] = {refreshes[0], refreshes[1]};

  selection = frame(1);
  EXPECT_EQ(selection, Panel::B);
  plan.shown(1000, true);
  ASSERT_TRUE(entry.paintedOver(refreshes[0], refreshes[1]));
  plan.paintedOver(1010);
  EXPECT_EQ(pass(plan, 1010), Step::None);  // the new word rests first
  EXPECT_EQ(pass(plan, 1000 + REST_MS), Step::LookUp);
  EXPECT_EQ(pass(plan, 1000 + REST_MS + 10), Step::Draw);
  const Panel entryPanel = lookup_peek::other(selection);
  EXPECT_EQ(entryPanel, Panel::A);  // where page N was
  ++refreshes[index(entryPanel)];
  EXPECT_EQ(refreshes[0] - before[0], 1u);
  EXPECT_EQ(refreshes[1] - before[1], 1u);

  // On past N+1: N+2 is on panel A again, as reading on would show it.
  EXPECT_EQ(lookup_peek::selectionPanel(true, false, 2), Panel::A);
}

TEST(LookupPeekLayout, WrapsWordsToTheWidth) {
  const auto layout = layOut("aa bb cc", 50, 10, 10, measure);
  EXPECT_EQ(texts(layout), (Lines{"aa bb", "cc"}));
  EXPECT_FALSE(layout.cut);
}

TEST(LookupPeekLayout, AMarkedLineIsBoldWithoutItsMarker) {
  const auto layout = layOut("\x01head\nthe body", 200, 10, 10, measure);
  EXPECT_EQ(texts(layout), (Lines{"head", "the body"}));
  EXPECT_TRUE(layout.lines[0].bold);
  EXPECT_FALSE(layout.lines[1].bold);
}

TEST(LookupPeekLayout, BlankLinesBecomeOneHalfLineGap) {
  const auto layout = layOut("\n\nfirst\n\n\n  \nsecond\n", 200, 10, 10, measure);
  EXPECT_EQ(texts(layout), (Lines{"first", "second"}));
  EXPECT_FALSE(layout.lines[0].gapBefore);
  EXPECT_TRUE(layout.lines[1].gapBefore);
  EXPECT_FALSE(layout.cut);
}

TEST(LookupPeekLayout, StopsWhereTheRoomEndsAndSaysItWasCut) {
  const auto layout = layOut("one\ntwo\nthree\nfour", 200, 10, 3, measure);
  EXPECT_EQ(texts(layout), (Lines{"one", "two", "three"}));
  EXPECT_TRUE(layout.cut);
  EXPECT_FALSE(layOut("one\ntwo\nthree", 200, 10, 3, measure).cut);
}

TEST(LookupPeekLayout, AGapTakesHalfALine) {
  // Room for 3 lines: "a", then a gap and "b" (2.5 lines), and no room for a gap and "c".
  const auto layout = layOut("a\n\nb\n\nc", 200, 10, 3, measure);
  EXPECT_EQ(texts(layout), (Lines{"a", "b"}));
  EXPECT_TRUE(layout.cut);
}

TEST(LookupPeekLayout, AWordWiderThanTheLineIsCutBetweenCodepoints) {
  // "é" is two bytes, 20 px here: a 50 px line holds two.
  const auto layout = layOut("\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9", 50, 10, 10, measure);
  EXPECT_EQ(texts(layout), (Lines{"\xC3\xA9\xC3\xA9", "\xC3\xA9\xC3\xA9", "\xC3\xA9"}));
}

TEST(LookupPeekLayout, AnOverWideWordKeepsTheLongestPrefixThatFits) {
  EXPECT_EQ(texts(layOut("abcdefghijk", 55, 10, 10, measure)), (Lines{"abcde", "fghij", "k"}));
  EXPECT_EQ(texts(layOut("abcdef", 5, 10, 10, measure)), (Lines{"a", "b", "c", "d", "e", "f"}));  // one at least
}

TEST(LookupPeekLayout, LongTextIsCutAtACodepointAndMarkedCut) {
  std::string text;
  for (int i = 0; i < 2000; ++i) text += "\xC3\xA9";  // 4000 bytes
  const size_t kept = lookup_peek::utf8Prefix(text, lookup_peek::MAX_TEXT_BYTES);
  EXPECT_LE(kept, lookup_peek::MAX_TEXT_BYTES);
  EXPECT_EQ(kept % 2, 0u);
  EXPECT_EQ(lookup_peek::utf8Prefix("abc", 10), 3u);

  std::string words;
  while (words.size() < 4000) words += "word ";
  const auto layout = layOut(words, 100000, 10, 1000, measure);
  EXPECT_TRUE(layout.cut);
  ASSERT_EQ(layout.lines.size(), 1u);
  EXPECT_LE(layout.lines[0].text.size(), lookup_peek::MAX_TEXT_BYTES);
}

TEST(LookupPeekLayout, TextWithNoSpacesCostsBoundedMeasuring) {
  // A definition in Chinese or Japanese has no spaces: fitting it must not
  // measure every prefix of the whole text.
  const std::string text(lookup_peek::MAX_TEXT_BYTES, 'x');
  calls = 0;
  const auto layout = layOut(text, 50, 10, 25, measure);
  EXPECT_EQ(layout.lines.size(), 25u);
  EXPECT_TRUE(layout.cut);
  // A binary search for each line's cut: a handful of measures a line.
  EXPECT_LT(calls, 25 * 12);
}

TEST(LookupPeekLayout, NothingToShowIsNoLines) {
  const auto layout = layOut("  \n \n", 200, 10, 10, measure);
  EXPECT_TRUE(layout.lines.empty());
  EXPECT_FALSE(layout.cut);
}

TEST(LookupWindow, IncludesVisiblePagesAndTwoBeforeThem) {
  EXPECT_EQ(lookup_peek::firstPage(0, 1, false), 0);
  EXPECT_EQ(lookup_peek::firstPage(1, 7, false), 0);
  EXPECT_EQ(lookup_peek::firstPage(4, 9, false), 2);
  EXPECT_EQ(lookup_peek::firstPage(5, 9, false), 2);
  EXPECT_EQ(lookup_peek::firstPage(5, 9, true), 3);  // visible pages 5 and 6
  EXPECT_EQ(lookup_peek::firstPage(5, 6, true), 2);  // page 4 stays on A
  EXPECT_EQ(lookup_peek::firstPage(6, 7, true), 3);  // page 5 stays on B
}
