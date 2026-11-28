#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <cstdint>
#include <string>

#include "CoverWord.h"

// FW-04 Book info: the open book's title, author and progress as the cover
// display's frame, on white, with the clock band over its bottom rows. In the
// Book info layout, the day it will be finished too (dip-q1f.37).
namespace cover_info {

// Draws the page for APP_STATE.openEpubPath into a frame file and names it in
// outPath. False when no book is open or the draw or write fails. Takes the
// render lock: panel A's renderer draws it, into scratch, not its framebuffer.
bool buildFrame(std::string& outPath);

// dip-q1f.23: Book info's progress bar as last drawn, in page rows and
// columns: the cover pet's floor in that layout. False when the last Book
// info page had no bar (no progress known), or none was drawn since power-on.
struct Bar {
  int top;      // the bar's top row
  int left;     // its left end
  int reached;  // the column its fill reaches
};
bool progressBar(Bar& out);

// dip-q1f.37: the page rows of the finish forecast on the Book info page at
// `framePath`, when its words no longer hold on `today` ("Done tomorrow" a day
// later), for a rewrite of the frame to leave white. False when there are
// none to hide.
bool staleForecastRows(const std::string& framePath, int32_t today, int& firstRow, int& rows);
// dip-q1f.35: the same rows whether or not the words still hold, for the
// cover's dust to keep clear of. False when the page has no forecast.
bool forecastRows(const std::string& framePath, int& firstRow, int& rows);

// dip-q1f.11 Highlight: one of the open book's highlights, under its title, as
// the cover display's frame. Falls back to Book info when none is saved for
// the open book.
bool buildHighlightFrame(std::string& outPath);
// dip-q1f.36: whether a highlight is saved for the open book, so the
// Highlight layout has a page of its own to show.
bool hasHighlight();

// dip-q1f.14 If found: the owner's contact details from if_found::FILE on the
// card, under a heading, as the cover display's frame; how to add them when
// the file is missing or empty. Needs no open book.
bool buildIfFoundFrame(std::string& outPath);

// dip-q1f.39: how to install the literary clock, as the cover display's
// frame when its pack is missing or not valid, or the clock is not set.
bool buildLiteraryClockHowTo(std::string& outPath);

// dip-7cg.26: the dyad.ink lockup on white, centred above the clock band
// when the layout has one, as the cover display's frame when there is no book
// to show. Needs no open book.
constexpr char LOGO_PATH[] = "/.crosspoint/cover_logo.bin";
bool buildLogoFrame(std::string& outPath);

// dip-q1f.34: the typographic jacket (JacketPattern.h, JacketType.h) for a
// book with no cover that decodes, written to outPath as a cover frame.
// bookPath names it when it has no title. Needs no open book; takes the
// render lock.
bool buildJacketFrame(const std::string& title, const std::string& author, const std::string& bookPath,
                      const std::string& outPath);

// dip-q1f.15: the charging screen's words, drawn in the reader's language
// into a sheet at CHARGING_LABELS_PATH (charging_page's label bands), for the
// charger's wakes to draw the screen from without the renderer.
constexpr char CHARGING_LABELS_PATH[] = "/.crosspoint/cover_charging.bin";
bool buildChargingLabels();

// dip-q1f.33: the open book's colophon, when its record (in the book's cache
// directory) says the reader left it finished at its end, as the cover
// display's frame at COLOPHON_PATH, above the pet's rows and the band. False
// when none is due. Leaves no progress bar, so in Book info too the pet
// stands on the band.
constexpr char COLOPHON_PATH[] = "/.crosspoint/cover_colophon.bin";
bool buildColophonFrame(std::string& outPath);

// A book moved from `from` to `to` (Move finished books to Read folder): its
// saved highlight and last line follow it.
void bookMoved(const std::string& from, const std::string& to);

// Keeps `text` (a highlight's text) for `bookPath`; empty text removes the
// saved one. Book and highlight text are untrusted: tidied and capped.
void saveHighlight(const std::string& bookPath, const std::string& text);
// dip-q1f.9 Last line read: the last sentence read before the reader's place,
// under the book's title, as the cover display's frame. Falls back to Book
// info when no line was saved for the open book (a chapter's first page).
bool buildLastLineFrame(std::string& outPath);
// dip-q1f.36: whether a line is saved for the open book.
bool hasLastLine();

// dip-q1f.30 Word: one word from the vocabulary history (VocabularyStore),
// large, with its short definition under it, or the book it came from when
// the record has none, as the cover display's frame. Chosen afresh each time
// (cover_word::pick), so with several words the same one never shows twice
// running. False when the history holds no word: the layout then shows the
// book's cover. Needs no open book; takes the render lock.
bool buildWordFrame(std::string& outPath);

// The record of the word buildWordFrame last drew (cover_word::find), for
// panel B on opening. False when none was drawn since power-on, or its
// record is no longer near the end of the history.
bool shownWord(cover_word::Entry& out);

// The frame the text layouts (Book info, Highlight, If found, Last line,
// Word) draw into.
constexpr char FRAME_PATH[] = "/.crosspoint/cover_info.bin";

// Keeps the line for `bookPath` (the reader saves it each time it closes, the
// way to sleep included); an empty line removes it. Book text is untrusted:
// the line is capped.
void saveLastLine(const std::string& bookPath, const std::string& line);

}  // namespace cover_info

#endif
