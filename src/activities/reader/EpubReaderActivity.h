#pragma once

#include <BoardConfig.h>
#include <Epub.h>
#include <Epub/FootnoteEntry.h>
#include <Epub/PageLink.h>
#include <Epub/Section.h>
#include <HalMemory.h>

#include <atomic>
#include <memory>
#include <optional>
#include <vector>

#include "BookmarkEntry.h"
#include "BuildAhead.h"
#include "ChapterPosition.h"
#include "ClipSelectionActivity.h"
#include "EpubReaderMenuActivity.h"
#include "LinkNoteTitle.h"
#include "ProgressMapper.h"
#include "ReaderActivity.h"
#include "ReaderToolbarUi.h"
#include "components/OptionPopup.h"
#include "dyadink/ChapterCard.h"
#include "dyadink/CoverDefer.h"
#include "dyadink/CoverWord.h"
#include "dyadink/Gloss.h"
#include "dyadink/GlossSession.h"
#include "dyadink/JumpBack.h"
#include "dyadink/PagePin.h"
#include "dyadink/PressTurn.h"
#include "dyadink/ReaderRecords.h"
#include "dyadink/SpreadLayout.h"
#include "dyadink/TripleClick.h"

class EpubReaderActivity final : public ReaderActivity {
#ifdef BOARD_HAS_PSRAM
  // Reused for this reader's lifetime; never consumes internal RAM.
  HalMemory::PsramBuffer grayPlanes;
  size_t grayPlaneCapacity = 0;
#endif
  std::shared_ptr<Epub> epub;
  std::unique_ptr<Epub::SyncMetadata> vocabularyMetadata;
  std::unique_ptr<Section> section = nullptr;
  int currentSpineIndex = 0;
  int nextPageNumber = 0;
  std::optional<uint16_t> pendingPageJump;
  std::string pendingAnchor;
  int cachedSpineIndex = 0;
  int cachedChapterTotalPageCount = 0;
  std::optional<uint32_t> cachedVisibleTextOffset;
  std::optional<uint32_t> currentPageVisibleOffset;
  std::optional<uint32_t> pendingOffsetJump;
  unsigned long lastPageTurnTime = 0UL;
  unsigned long pageTurnDuration = 0UL;
  int8_t pendingManualTurn = 0;
  // A turn is queued behind the render in progress: set and cleared by the loop with pendingManualTurn.
  // A render may drop optional passes for a page the reader has already turned past.
  std::atomic<bool> turnQueuedInRender{false};
  bool pendingManualTurnTouch = false;
  bool pendingPercentJump = false;
  float pendingSpineProgress = 0.0f;
  bool pendingScreenshot = false;
  bool pendingSyncSaveError = false;
  uint8_t pageLoadRetryCount = 0;
  static constexpr uint8_t MAX_PAGE_LOAD_RETRIES = 3;
  bool automaticPageTurnActive = false;
  bool showBookmarkMessage = false;
  bool showDictionaryMessage = false;
  unsigned long dictionaryMessageTime = 0UL;
  bool showFontDamagedMessage = false;
  unsigned long fontDamagedMessageTime = 0UL;
  bool showClippingMessage = false;
  StrId clippingMessage = StrId::STR_CLIPPING_SAVED;
  unsigned long clippingMessageTime = 0UL;
  bool currentPageBookmarked = false;
  int idlePrewarmSpine = -1;
  int idlePrewarmPage = -1;
  int idlePrewarmOffset = 0;
  // When a prewarm step last left more pages to warm; 0 when none are left.
  unsigned long idlePrewarmMoreMs = 0;
  bool idlePrewarmBackward = false;
  unsigned long lastRenderCompleteMs = 0;

  // The page a turn is most likely to land on, rendered into PSRAM
  // while the panel runs the current turn's waveform. Trusted only by the
  // render that directly follows a page turn, so anything else that repaints
  // the page (menus, clippings, settings) drops it.
  struct PagePrerender {
    HalMemory::PsramBuffer bw;
    size_t planeBytes = 0;
    bool valid = false;
    int page = -1;
    uint16_t pageCount = 0;  // highlights saved without text offsets match on the chapter's page count
  };
  PagePrerender pagePrerender;
  // Boards with a panel driver that can leave the waveform time free; false
  // folds the prerender code out of the build.
  static constexpr bool PRERENDER_BUILT = FREEINK_DEVICE_EEGO_A4 || FREEINK_DEVICE_X4PRO || FREEINK_DEVICE_X4CLASSIC;
  // Direction (+1 or -1) of the page turn that the next render follows; 0 for
  // any other repaint, such as a jump. A turn into another chapter reloads the
  // chapter, so only a turn inside the chapter can use the prerendered page.
  int8_t pendingTurnDirection = 0;
  bool ensurePrerenderBuffer(size_t planeBytes);
  void prerenderAdjacentPage(int fontId, int marginLeft, int marginTop, int direction, uint8_t* lsb, uint8_t* msb);
  bool bookmarkRemoved = false;
  std::vector<BookmarkEntry> cachedBookmarks;
  bool recentsEntryRemoved = false;
  unsigned long bookmarkMessageTime = 0UL;
  bool pendingReadFolderMove = false;

  // Toolbar reader menu (SETTINGS.readerMenuStyle == READER_MENU_TOOLBAR): drawn
  // over the page instead of pushing the full-screen list menu. Select opens the
  // Toolbar; its tools open the Contents/Text/More bottom-sheet panels.
  enum class Overlay { None, Toolbar, Contents, Text, More };
  // Written by the loop task and read by the render task, which paints the
  // overlay as soon as it sees it open.
  std::atomic<Overlay> overlay{Overlay::None};
  int focusedTool = 0;  // toolbar tool focus: 0=Contents, 1=Text, 2=More
  int panelIndex = 0;   // selected row within the active panel
  // Panel list navigation: a tap steps one row, a hold jumps PANEL_HOLD_STEP rows in one go
  // (a contents list runs to hundreds of chapters). One jump per hold, not a repeat -- every
  // step repaints the panel, so repeating is bounded by the e-ink refresh anyway and reads as
  // sluggish. True once a hold has jumped, so the release that ends it is swallowed.
  static constexpr unsigned long PANEL_HOLD_MS = 1500;
  static constexpr int PANEL_HOLD_STEP = 10;
  bool panelHoldJumped = false;
  // Whether the panel draws its cursor row. Button boards always do; touch
  // boards only once a button has moved it, so a tapped row is not left inverted.
  bool panelCursorShown = false;
  // FreeInkUI chrome + tap targets for the overlay; created when it opens,
  // released when it closes.
  std::unique_ptr<ReaderToolbarUi> toolbarUi;
  // Modal option picker over the panel (same component the Settings screens
  // use), for enum rows: font size / line spacing / alignment / orientation /
  // auto page turn. Toggle rows stay one-tap toggles, as in Settings.
  OptionPopup overlayPopup;
  // True while a clean-page snapshot (renderer.storeBwBuffer) backs the open
  // overlay, letting panel->toolbar steps restore the page without a full
  // re-render. Discarded on close / whenever the page under the overlay changes.
  bool overlayPageStored = false;
  // Counts the overlay paints renderBook() makes after rendering a page. It
  // tells openOverlay() that the render task painted the overlay it was
  // opening while it waited for the RenderLock.
  std::atomic<uint32_t> overlayPaintsAfterRender{0};
  // A background build step lent the framebuffer: it came back white while the panel still shows the
  // page. Until renderBook() redraws, nothing may be painted straight onto it. Set by the loop task,
  // cleared by the render task.
  std::atomic<bool> pageBufferStale{false};
  // True while a deferred overlay chrome refresh (pushOverlayRefresh) may still
  // be running on the panel. settleOverlayRefresh() must run before the
  // framebuffer is touched or another differential refresh is pushed.
  bool overlayRefreshPending = false;
  void pushOverlayRefresh();
  void settleOverlayRefresh();
  int autoTurnOption = 0;  // current auto page-turn rate index (More panel)
  std::vector<EpubReaderMenuActivity::MenuItem> moreItems;
  EpubReaderMenuActivity::MenuAction selectedMenuAction = EpubReaderMenuActivity::MenuAction::SELECT_CHAPTER;

  // Footnote support
  std::vector<FootnoteEntry> currentPageFootnotes;
  std::vector<PageLink> currentPageLinks;
  int currentPageLinkMarginLeft = 0;
  int currentPageLinkMarginTop = 0;
  struct SavedPosition {
    int spineIndex;
    int pageNumber;
  };
  static constexpr int MAX_FOOTNOTE_DEPTH = 3;
  SavedPosition savedPositions[MAX_FOOTNOTE_DEPTH] = {};
  int footnoteDepth = 0;
  // The back-stack outlives the reader (sleep, home) in links.bin so Back
  // still returns to where a followed link was tapped.
  void saveLinkStack() const;
  void loadLinkStack();

  uint16_t buildViewportWidth = 0;
  uint16_t buildViewportHeight = 0;
  bool partialRebuildStartFailed = false;

  int lastSavedSpineIndex = -1;
  int lastSavedPage = -1;
  int lastSavedPageCount = -1;
  // The last save was the end-of-book position.
  bool lastSavedAtEnd = false;
  // Chapter title shown in the status bar, cached per spine item.
  mutable int statusTitleSpine = -1;
  mutable std::string statusTitle;

  static constexpr int BUILD_PAGES_PER_CHUNK = 8;
  static constexpr int BACKGROUND_BUILD_PAGES_PER_TICK = 2;
  static constexpr size_t BACKGROUND_BUILD_MIN_FREE_HEAP = 32 * 1024;
  static constexpr size_t BACKGROUND_BUILD_MIN_MAX_ALLOC = 16 * 1024;
  // Requires the render lock; heap admission is checked separately by the build tick.
  bool backgroundBuildWanted() const;
  bool buildTickHeapGate();
  bool buildHeapPaused = false;
  // One bounded build step on the loop task, in a frame whose input did nothing. Lays out about
  // BACKGROUND_BUILD_PAGES_PER_TICK pages (one 1 KB parse step may add more) and hands the loop
  // back as soon as a button is down, so a short press is seen before more pages are built.
  // Returns true if a repaint was requested (caller should skip idle prewarm for this frame).
  bool backgroundBuildTick();
  void idlePrewarmTick();
  bool anyButtonPressed() const;
  // A key is down, a touch is held or a turn is queued: idle work waits.
  bool idleInputBusy() const;
  // A background build failed in this spine. The error would likely recur, so from then on the
  // spine is built only as far as the reader goes; pages from earlier build steps stay readable.
  int backgroundBuildFailedSpine = -1;
  // Bluetooth page turner: every chapter build stops the radio until the chapter is built and its
  // page is shown. False: the radio still holds or is taking the heap, and the build must not run.
  std::atomic<bool> radioReleasedForBuild{false};
  bool makeRoomForChapterBuild();
  static constexpr uint32_t BUILD_ROOM_WAIT_MS = 5000;
  static constexpr uint32_t BUILD_ROOM_STEP_MS = 50;
  // Build ahead (BuildAhead.h): the chapter next to this one, laid out while the reader is idle.
  // PSRAM boards only. Read and changed under the render lock: the loop's idle frames step it, and
  // renderBook() drops it before it opens a section, so it never runs beside the reader's own build.
  struct BuildAhead {
    std::unique_ptr<Section> section;  // destroyed mid-build, it keeps its pages as a partial file
    int spine = -1;
    uint32_t layout = 0;  // readerRenderSpecSignature it is laid out for
    unsigned long startedMs = 0;
    unsigned long workMs = 0;  // time spent starting and stepping it
    bool paused = false;
    unsigned long moreMs = 0;  // when a step last left pages to lay out; 0 when none
  };
  BuildAhead buildAhead;
  // Set by the loop's tick when a build ahead opens, cleared wherever it ends. Lets the loop skip the
  // render lock when none is open: only the loop opens one.
  std::atomic<bool> buildAheadOpen{false};
  build_ahead::QuietTimer buildAheadQuiet;
  build_ahead::Plan buildAheadPlan;
  // Keeps the reader's internal RAM for its next page while the build's small blocks land there.
  static constexpr size_t BUILD_AHEAD_MIN_INTERNAL_FREE = 48 * 1024;
  // One idle loop frame, once this chapter is built and its next pages are warm.
  void buildAheadTick();
  bool buildAheadHeapLow() const;
  // Under the render lock. The section's destructor keeps the pages laid out so far. The quiet timer
  // belongs to the loop alone.
  void dropBuildAhead(const char* why);
  // Every child screen of the reader starts here: a build ahead ends first, as the child may lay
  // out chapters itself (the contact sheet) or clear the book's cache.
  void startActivityForResult(std::unique_ptr<Activity>&& activity, ActivityResultHandler resultHandler);
  bool inputOverPage() const override { return overlay != Overlay::None || ReaderActivity::inputOverPage(); }
  // "Connecting Bluetooth…" or "Bluetooth failed" in place of the status bar title.
  mutable LinkNoteTitle linkNoteTitle;
  static constexpr size_t RENDER_MIN_FREE_HEAP = 24 * 1024;
  static constexpr int PARTIAL_REBUILD_START_MARGIN = 15;
  static constexpr int BUILD_POPUP_PAGE_THRESHOLD = 20;
  static constexpr size_t BUILD_POPUP_BYTE_THRESHOLD = 96 * 1024;
  static constexpr unsigned long BUILD_POPUP_DEADLINE_MS = 1000;
  bool buildPopupPending = false;
  void showBuildPopup(GfxRenderer& renderer, int& pagesUntilFullRefresh);
  bool applyDeferredReposition();
  void clearDeferredReposition();
  bool pageTurnLocked(bool isForward);  // Caller holds RenderLock.
  void rememberCurrentContentOffset();
  bool saveProgress(int spineIndex, int currentPage, int pageCount);
  void jumpToPercent(int percent);
  void onReaderMenuConfirm(EpubReaderMenuActivity::MenuAction action);
  int currentTocIndex() const;
  // Live section position, or the values cached before a child screen
  // released the section.
  ChapterPosition chapterPosition() const;
  int bookPercentFor(const ChapterPosition& position) const;
  std::unique_ptr<Activity> makeTextSettings();
  void openReaderMenu();
  // Toolbar reader menu (see Overlay above).
  bool usesToolbarMenu() const;
  void openOverlay(Overlay target);
  void closeOverlayToPage();
  void discardOverlayPage();
  void handleOverlayInput();
  void renderOverlay();
  std::string currentChapterTitle() const;
  // Text panel rows (font, size, line spacing, alignment, focus reading).
  std::string textRowName(int row) const;
  std::string textRowValue(int row) const;
  void showTextRowPopup(int row);
  // Persist + re-paginate + re-render under the open panel (live preview).
  void applyTextSettingLive();
  void paintOverlayPopup();
  // Persist the reader text settings, (re)load the selected SD font, and
  // re-paginate the current chapter so changes apply without re-opening the book.
  void applyReaderTextSettings();
  // More panel rows.
  void buildMoreActions();
  std::string moreRowName(int row) const;
  std::string moreRowValue(int row) const;
  void activateMoreRow(int row);
  void openFootnoteSelect(bool reopenMenuOnCancel);
  // Whether the visible page, or on a spread either visible page, cites notes.
  bool hasFootnotes() const;
  void openDictionaryWordSelect();
  // Selection to restore when returning from a dictionary lookup.
  ClipSelectionActivity::Selection pendingLookupSelection;
  ClipSelectionActivity::Selection lookupReturnSelection;
  void startClipSelection(int initialX = -1, int initialY = -1,
                          ClipSelectionActivity::Mode mode = ClipSelectionActivity::Mode::Clip);
  int clippingAtPoint(const Page& page, int x, int y) const;
  void openClippings();
  void applyProgressChange(const ProgressChangeResult& progress);
  bool launchKOReaderSync();
  unsigned long confirmLongPressThreshold() const;
  void toggleAutoPageTurn(uint8_t selectedPageTurnOption);
  void loadCachedBookmarks();
  void addBookmark();
  // A bookmark for the page shown (the render lock held, or the loop's own).
  BookmarkEntry bookmarkEntryHere(int currentPage, int pageCount) const;
  void updateBookmarkFlag();

  void navigateToHref(const std::string& href, bool savePosition = false);
  void restoreSavedPosition();

  void renderContents(std::unique_ptr<Page> page, int orientedMarginTop, int orientedMarginRight,
                      int orientedMarginBottom, int orientedMarginLeft);
  bool drawClippingHighlights(const Page& page, int fontId, int orientedMarginTop, int orientedMarginLeft,
                              int pageIndex = -1) const;
  // `spreadRight`: the bar is for panel B's page of a spread (dip-7cg.30).
  void renderStatusBar(bool spreadRight = false) const;
  // The pages the next forward turn brings on screen, for the idle glyph
  // prewarm: writes up to two page indices and returns how many.
  int nextTurnPages(int (&pages)[2]) const;
  // How far a forward turn moves within the section: 1, or 2 for a spread.
  int pagesPerForwardTurn() const;
  // Drops queued turns unturned: a menu, the toolbar or a selection takes the keys.
  void clearQueuedTurns();
#if FREEINK_DEVICE_DYADINK
  // nextTurnPages() in a spread: the pages its next turn adds to the panels.
  int nextSpreadPages(int (&pages)[2]) const;
  // Queued turns were dropped unturned (cancelled, or a chapter load timed out):
  // a render that skipped its grey for them is drawn again, at once or with
  // the next spread render (`redrawNow` false, as under a menu).
  void queuedTurnsDropped(bool redrawNow = true);
  // pagesPerForwardTurn() in a spread: 1 when the panels turn one at a time.
  int spreadPagesPerTurn() const;
  // Draws panel B's page of the spread (spreadPages.b) with this renderer and
  // copies it to panel B (FW-02); a blank panel B for spread::NONE.
  void renderSpreadRightPage(int orientedMarginTop, int orientedMarginLeft);
  // dip-2hi.9: chapter_card::shows() with this chapter's state.
  bool chapterCardShows(bool secondPanelFree, int firstPage) const;
  // dip-2hi.9: a mirrored spread with no page for panel A: draws and refreshes
  // both panels and returns true; false for any other render.
  bool renderSpreadPanelAWithoutPage(int orientedMarginTop, int orientedMarginLeft);
  // pageTurnLocked()'s spread part: true when it turned within the chapter.
  // Caller holds RenderLock.
  bool spreadPageTurn(bool isForwardTurn);
  void prepareSpread(const ReaderRenderSpec& renderSpec, int orientedMarginTop, int orientedMarginLeft);
  // dip-2hi.14: how many embedded fonts stay loaded; set when the book opens and on each render.
  void applyFontBudget();
  // Text anti-aliasing on the panels of a spread whose B/W refreshes
  // dual_panel::startPanels() began: panel A's grey pass, then panel B's, its
  // planes drawn by this renderer into the same buffers (dip-7cg.11).
  // `left` is panel A's page, or null when `panels` leaves panel A out.
  void renderSpreadGrayscale(Page* left, uint8_t panels, bool textAntiAliasing, bool imagesInGrey, int fontId,
                             int orientedMarginTop, int orientedMarginLeft);
  // Spread images get the grey pass, as on a single page, when the panels can
  // run it; otherwise both panels dither them in the B/W pass.
  bool spreadImagesInGrey() const;
  // dip-q1f.1: the panels to refresh for this render, as a dual_panel mask (see
  // spread::panelsToRefresh). `imagesDrawn`: both framebuffers hold this
  // render's final image, so an unchanged one can be left alone.
  uint8_t spreadPanelsToRefresh(bool forced, bool imagesDrawn) const;
  // Notes what a staggered spread render left on the panels it refreshed.
  void recordSpreadShown(uint8_t panels);
  bool spreadRightHasImages = false;      // the last renderSpreadRightPage() page
  std::unique_ptr<Page> spreadRightPage;  // that page, kept for the grey pass of the same render
  int spreadRightPageIndex = -1;
  // dip-q1f.9: keeps the last sentence before the reading place for the cover.
  void saveLastLineForCover() const;
  void saveHomePlace() const;
  std::string lastLineHere() const;
  std::string typographySample() const;
  // Takes lastLineReleased while the page can be read, when the cover may show it.
  void keepLastLineForRelease();
  // The line for the place, taken when the section was released for a child screen.
  std::optional<std::string> lastLineReleased;
  std::optional<uint32_t> spreadRightVisibleOffset;  // its text offset, for progress and bookmarks
  std::vector<FootnoteEntry> spreadRightFootnotes;   // the notes it cites (dip-q1f.3)
  // dip-q1f.3: the notes on both visible pages, on panel B beside the page.
  // openNotesPanel() asks for them; loop() redraws the spread, then
  // startNotesPanel() opens them.
  void openNotesPanel();
  void startNotesPanel();
  std::vector<FootnoteEntry> pendingNotes;
  unsigned long pendingNotesSince = 0;
  bool pendingNotesRedrawAsked = false;
  // How long the notes wait for a redraw something else asked for.
  static constexpr unsigned long NOTES_REDRAW_GRACE_MS = 300;
  static constexpr unsigned long NOTES_WAIT_MAX_MS = 2000;
  uint32_t pageShownARefreshes = 0;  // panel A's refresh count when the page last showed
  // dip-q1f.27: the first image on the spread, taken as the reader menu opens
  // (empty for none), and the loupe that enlarges it.
  std::string loupeImagePath;
  void noteLoupeImage();
  void openLoupe();
  // dip-7cg.76.23: the book's cover on the cover display, once its first page is up; a cover
  // still to build waits for the reader to rest. True when it ran.
  cover_defer::Gate coverDefer;
  bool coverDisplayTick();
  spread::Shown spreadPages{0, spread::NONE};  // this render's pages, panel A and panel B
  // Staggered, panel A can show the page after the reading position: renderBook()
  // holds the reading position here while section->currentPage is panel A's.
  int spreadReadingPage = -1;
  // What the last spread render refreshed, and each panel's refresh count after
  // it: a panel whose count has moved since was drawn over by something else.
  struct SpreadShown {
    bool valid = false;
    uint32_t sectionSerial = 0;
    int spine = -1;
    int a = spread::NONE;
    int b = spread::NONE;
    uint32_t refreshesA = 0;
    uint32_t refreshesB = 0;
    uint32_t imageA = 0;  // spread::frameHash of what each panel shows
    uint32_t imageB = 0;
  };
  SpreadShown spreadShown;
  bool spreadTurnPending = false;   // set by pageTurn(), taken by the next render
  bool spreadRenderIsTurn = false;  // this render follows a turn
  // This render skipped its grey for a queued turn (set by the render task).
  std::atomic<bool> spreadGreySkipped{false};
  // The next render redraws both panels: the turn a grey was skipped for never came.
  std::atomic<bool> spreadRedrawOwed{false};
  int pagesUntilFullRefreshB = 0;  // panel B's cleanup count; panel A's is pagesUntilFullRefresh
  // dip-q1f.5: panel B shows the companion (chapter map, highlights) and the
  // book is read one page at a time on panel A.
  bool companionShown = false;
  // dip-q1f.11: picks a highlight for the cover display's Highlight layout.
  void saveCoverHighlight() const;
  void drawCompanion() const;
  // dip-q1f.22: the card on panel B when a chapter ends on panel A, and the
  // reading time counted in the chapter for it.
  void drawChapterCard() const;
  bool contentsChapterEndsHere() const;
  int contentsChapterKey() const;
  chapter_card::ChapterTime chapterTime;
  // One page per turn: staggered turns, or panel B held.
  bool spreadOnePage() const;
  // The companion shows only on portrait spreads (dip-q1f.8).
  bool companionActive() const;
  // Panel B held by the companion, a pinned page or Word notes, one at a time:
  // panel A reads one page at a time and carries the whole status bar.
  bool panelBHeld() const;
  // dip-gya: panel A still shows the reader's spread page: nothing has refreshed
  // it since (not the reader menu, nor the definition screen Look up returns from).
  bool panelAShowsSpread() const;
  // Running heads and a status bar on each panel: a spread with a page on each,
  // or the page a pin is taking from one.
  bool spreadBarsShown() const;
  void drawChapterEdge(bool panelB, int page, int count) const;
  void toggleCompanion();
  // dip-q1f.24: a page pinned to panel B, kept as a black and white copy of
  // its panel's framebuffer in PSRAM for this reader's life. Allocated when
  // asked for; the next render draws the page into it (pinRequest, then None).
  HalMemory::PsramBuffer pinFrame;
  page_pin::Pick pinRequest = page_pin::Pick::None;
  bool pinFromHeld = false;  // the request was made with panel B held (dip-q1f.41)
  spread::Orientation pinOrientation = spread::Orientation::Portrait;
  uint32_t pinSerial = 0;     // panel B's redraw key for this pin
  bool pinCapturing = false;  // the pinned page is being drawn, with its spread's bars
  bool pagePinned() const;    // a pin held, kept in this orientation
  void pinOrUnpinPage();      // the menu's pin row
  void requestPin(page_pin::Pick pick);
  void takePinnedPage(int orientedMarginLeft);
  void showPinnedPage();  // end of each render: panel B shows it, or it is dropped
  void dropPin();         // under the render lock
  StrId pinRowLabel() const;
  bool pinRowAsks() const;
  // dip-q1f.30: the word the cover showed when the lid opened on it, on
  // panel B beside the first page, ahead of the companion, a pin or Word
  // notes, until the reading position moves or one of them is turned on.
  // `wakeWordHeld` is read and cleared by the loop; the record and where it
  // was drawn belong to onEnter and the renders.
  std::unique_ptr<cover_word::Entry> wakeWord;
  std::atomic<bool> wakeWordHeld{false};
  gloss::PageKey wakeWordAt;
  bool wakeWordActive() const;
  void takeWakeWord();
  void drawWakeWord() const;
  // dip-q1f.25: Word notes, the page's uncommon words defined on panel B.
  // Portrait spreads only, as the companion.
  bool glossShown = false;
  bool glossActive() const;
  void toggleWordNotes();
  void dropWordNotes();  // under the render lock
  // While Word notes are on: the list, the dictionary and the pages done.
  std::unique_ptr<gloss_panel::Session, gloss_panel::SessionDeleter> glossSession;
  // The page panel A shows with Word notes, set by the render that drew it.
  gloss::PageKey glossPage;
  // Panel B's Word notes in renderSpreadRightPage(), into panel A's framebuffer.
  void drawGlossInRender();
  // One bounded step of Word notes' work after the page shows, in a loop
  // frame whose input did nothing. True when it did some.
  bool glossTick();
  // The words of `page` as text (last_line::joinWords), and whether it opens a paragraph.
  static std::string pageText(const Page& page, bool* startsParagraph);
  // The previous chapter's last page, when it is laid out in full at this layout.
  std::unique_ptr<Page> previousChapterLastPage() const;
  // dip-q1f.3: the footnote action shows the notes on panel B, beside the page.
  bool notesBesidePage() const;
  // dip-2hi.11: the pace, reading log, week, pet stats and colophon record.
  reader_records::Records records;
  reader_records::Settings recordSettings() const;
  void loadRecords();
  void saveRecords();
  colophon::Place colophonPlace() const;
  std::string spreadTimeLeft;
  uint32_t lastReaderLoopMs = 0;
  std::atomic<bool> paceRestartPending{false};  // set by the render task
  // A gap between the reader's loops longer than this means another screen ran.
  static constexpr uint32_t PACE_AWAY_MS = 1500;
  // dip-q1f.2, idle-panel cleanup in whole spreads: panel A's cleanups skipped
  // since it last cleaned up, and whether a grey image left it ghosting.
  int spreadCleanupsSkippedA = 0;
  bool spreadCleanAPending = false;
  bool spreadOpening = false;  // no spread drawn since the book opened (spread::openingStartsFast)
  // Whether this reader has rendered a spread yet, and panel A's refresh count
  // after the last one: anything else that refreshes panel A moves it.
  bool spreadARendered = false;
  uint32_t spreadARefreshesAtRender = 0;
  // dip-q1f.18: a bookmark with the date and time as the lid closes.
  void saveClosingBookmark();
  // dip-q1f.16: button chords, and the way back from the last jump.
  jump_back::Tracker jumpBack;
  // The page the reader moved itself to after a re-layout: shown, it is not a jump.
  int jumpBackRepositionedSpine = -1;
  int jumpBackRepositionedPage = -1;
  void noteShownForJumpBack(int pageCount);
  bool onButtonChord(ButtonChord chord) override;
  bool takesButtonChords() const override { return !inputOverPage() && !isAtEndOfBook(); }
  // dip-7cg.76.4: a page key that turns on release has its turn's pages loaded
  // as it goes down. Once per loop frame, before the frame's input is acted on.
  void preparePressTurn();
  // The page this render would read from the card, if the press loaded it.
  std::unique_ptr<Page> takeTurnPage(int page);
  press_turn::Tracker pressTurn;
  // Up to a spread's two pages, the same the turn's render reads anyway: held
  // from the press to the next render, a dropped press, or onExit.
  press_turn::Prepared<Page> turnPages;
  int turnPagesTaken = 0;  // by this render, for its log line
  // dip-q1f.26: a triple click of a page key opens the contact sheet and
  // undoes the clicks' turns. What a turn changes, as it was before the first.
  struct TurnUndo {
    int spine = 0;
    int page = 0;
    int pageCount = 0;       // section->pageCount
    int estimatedPages = 0;  // section->estimatedTotalPages(), as progress saves it
    std::optional<uint32_t> textOffset;
    int lastSavedSpine = -1;
    int lastSavedPage = -1;
    int lastSavedPageCount = -1;
    jump_back::Tracker jumpBack;
    reader_records::Snapshot records;
    chapter_card::ChapterTime chapterTime;
    ReaderSession session;
  };
  triple_click::Detector tripleClick;
  triple_click::Keeper<TurnUndo> turnUndo;
  // Once per loop frame, before the frame's turns: true when it opened the sheet.
  bool contactSheetClick();
  // At the top of every turn: the copy, if the clicks want one. Caller holds RenderLock.
  void keepTurnUndo();
  void openContactSheet();
  // First page of a full lookup window, or no override for the ordinary word cap.
  std::optional<int> lookupWindowStart(uint16_t page, uint16_t count) const;
#else
  std::optional<int> lookupWindowStart(uint16_t, uint16_t) const { return std::nullopt; }
#endif
  // Where the page's text starts below the viewable top: the screen margin,
  // and on a dyad.ink spread the running heads (dip-7cg.30).
  int textTop(int viewableTop) const;
  bool headsAtTop() const;
  uint32_t sectionSerial = 0;  // bumped for every new Section: a re-layout
  void applyOrientation(uint8_t orientation);
  void applyInitialOrientation() override;
  // The orientation the current layout was built for. The control center's
  // orientation tile can move SETTINGS.orientation while this reader sits on
  // the activity stack, and Pop restores it without onEnter(), so the drift has
  // to be noticed here rather than assumed away.
  uint8_t appliedOrientation = 0;

  // Modal shown when a protected book refuses to open (loan expired /
  // date unverified); OK exits, "Sync time" (when offered) verifies the
  // clock over Wi-Fi and reopens the book.
  OptionPopup loadFailurePopup;
  // Protection error captured by loadBook() for handleLoadFailure(); the
  // failed Epub itself does not outlive loadBook().
  std::string loadProtectionError;

  bool loadBook() override;
  bool handleLoadFailure() override;
  // Wi-Fi join + SNTP for a loan whose date could not be verified, then a
  // clean re-open of the book.
  void beginLoanTimeSync();
  std::string getBookTitle() const override { return epub ? epub->getTitle() : ""; }
  std::string getBookAuthor() const override { return epub ? epub->getAuthor() : ""; }
  std::string getBookThumbBmpPath() const override { return epub ? epub->getThumbBmpPath() : ""; }
  int getProgressBasisPoints() const override;
  // On the book's last page, with its chapter fully laid out (a partial layout's page total is an estimate).
  bool onLastPageOfBook() const;
  // The book percent at the end of the current page: as the status bar and toolbar show it.
  int pageEndPercent() const;
  void renderBook() override;
  void onEndOfBookRendered() override;

 public:
  explicit EpubReaderActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string bookPath,
                              bool allowFastInitialRefresh)
      : ReaderActivity("EpubReader", renderer, mappedInput, std::move(bookPath), allowFastInitialRefresh) {}
  ~EpubReaderActivity() override;

  void loop() override;
  void prepareForSleep() override;
  void render(RenderLock&& lock) override;
  void onEnter() override;
  void onExit() override;

  bool pageTurn(bool isForward) override;
  bool skipPages(int amount) override;
  bool remoteShortcut(bool readerMenu) override;
  bool isAtEndOfBook() const override;
  void onReturnFromEndOfBook() override;

  bool skipLoopDelay() override;
  uint32_t msUntilTimedChange() const override;
  // Auto page turn is reading without input, so it must not trip the sleep timeout.
  bool preventAutoSleep() override { return automaticPageTurnActive; }

  ScreenshotInfo getScreenshotInfo() const override;
  CrossPointPosition getCurrentPosition() const;
};
