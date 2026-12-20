# The literary clock

The Literary clock cover layout tells the time with a line from a book that
names it: "It was just half-past ten by the hall clock", with the time phrase in
bold and the book and author beneath. The clock band stays under it, so the
exact time and the date still show, and the cover pet stands on the band.

The reader does no typesetting for it. A tool on a computer sets every passage
with the firmware's own fonts and packs the pages into one file on the SD card.
While the reader is closed, the main core wakes at the start of each slot (every
quarter hour), streams that slot's page to the cover display and sleeps again.
A wake does the same work as the hourly rewrite every cover layout already has.
At a 15-minute step that is 96 wakes a day instead of 24.

## Build and install the pack

```sh
mise run literary-clock
```

The task builds the host tool (`test/dyadink_literary_clock/LiteraryClockPack.cpp`,
which needs zlib) and runs it on `scripts/literary_clock/passages.txt`. It
writes to `.pio/literary-clock/`:

- `literary_clock.bin`: the pack. Copy it to the top (root) of the SD card.
- `passages.png`: each passage's page under the clock band at its time.
- `day.png`: every slot of the day at half size.

Then choose Settings > Display > Cover display > Literary clock.

The cover shows a page saying how to add the pack instead when the pack is
missing, is not one this firmware can read, or the reader's clock is not set.

If the next passage cannot be read during a scheduled refresh, the reader
clears the old passage and keeps the clock band. It retries after five minutes,
then hourly until the pack is readable again.

To build with another step, run the tool by hand:

```sh
build/test/dyadink_literary_clock/DyadinkLiteraryClockPack scripts/literary_clock/passages.txt <dir> 30
```

The step must divide the day's 1440 minutes and be at least 15 minutes.
The firmware refuses a pack with a shorter step, as it refuses a damaged one,
because each slot is a wake while the reader is closed.

## Add passages

Add one line to `scripts/literary_clock/passages.txt`:

```text
HH:MM | passage with its {time phrase} in braces | title | author | source URL
```

For a translation, add a sixth field naming the translator. It is kept in the
file for the record; the page shows the title and the author only.

- `HH:MM` is 24-hour time on a slot's start (at the 15-minute step: 00, 15, 30
  or 45 minutes past). The passage fills the slot that starts then and shows
  until the next slot starts.
- The passage has exactly one time phrase in braces. It is set in bold.
- No `|` in any field.
- A page holds about 200 characters of passage. The tool picks the largest of
  four sizes that fits, and says when even the smallest does not.
- Only one passage per slot: the tool keeps the first and names the others.
- Most slots have no passage and show the time in words ("A quarter past ten",
  "in the evening"). That is normal.

The unit tests check that every line of the shipped file parses and fits
(`LiteraryClockPack.ShippedPassagesAllParseAndFit`).

## Licence rule

Only public-domain text goes in the shipped file:

- The author, and the translator of a translation, both died more than 70 years
  ago (public domain in the UK).
- The book was published before 1930 (public domain in the US).
- Copy the passage word for word from the book's Project Gutenberg text, and put
  that book's Gutenberg URL in the source field.

Popular collections of literary-clock quotations quote books still in
copyright; do not copy from them.

## The pack format

The pack is one file, `/literary_clock.bin`. All numbers are little-endian.

| Offset | Size | Field | Rule |
| --- | --- | --- | --- |
| 0 | 4 | magic | `LCLK` |
| 4 | 2 | version | 1 to the firmware's `VERSION` (today 1) |
| 6 | 2 | step | minutes per slot; divides 1440; at least 15 |
| 8 | 2 | slots | exactly 1440 / step |
| 10 | 2 | reserved | 0 |
| 12 | 4 | frame bytes | 22,512, the cover display's (336 x 536, one bit a pixel) |
| 16 | slots x 22,512 | frames | slot 0 (from 00:00) first |

Each frame is the display's 536 rows from the top, 42 bytes a row, the leftmost
pixel in the most significant bit, 1 = white. The rows under the text (from row
394 down) are white: the cover pet walks there and the clock band covers the
bottom 98 rows. The file ends after the last frame; its size must be exactly
16 + slots x 22,512 (2,161,168 bytes at a 15-minute step).

The firmware checks the whole header against the file's size before it reads a
frame. It picks the slot from the local time, never from the file, and reads
that frame at `16 + slot x 22,512`. A wake within 15 seconds of a slot's start
shows that slot. The check, the slot rules and the wake timing are in
`src/dyadink/LiteraryClock.h`.

## Versions

Later firmware keeps reading every earlier version of the pack. A change to
the format raises `VERSION` in `src/dyadink/LiteraryClock.h` and the tool's
output, and `read()` keeps accepting the versions before it. If a change ever
cannot be read the old way, the firmware treats an old pack as not valid. The
cover then shows the how-to page, and the owner rebuilds the pack with
`mise run literary-clock`.

The pages are set when the pack is built, so the wording of the time in words
(English, 12-hour) does not follow the reader's language or clock settings.
