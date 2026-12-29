# dyad.ink firmware

<p align="center">
  <img src="docs/images/hero.png" alt="dyad.ink home screen: both panels showing date, reading progress and library" width="720">
</p>

Firmware for [dyad.ink](https://dyad.ink), a dual-panel e-ink reader: two 4.26" frontlit SSD1677
panels across a 180 degree hinge, a Sharp memory LCD on the cover, an
ESP32-S3, and buttons only. A book opens as a spread, like a printed book.

**It is a fork of [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader),**
the open-source e-reader firmware built by the CrossPoint community. The
reader engine, the library, sync, the web file transfer and most of what you
use every day are their work. dyad.ink adds the second panel, the cover
display, the hardware underneath and a reading layer on top. Thank you to
everyone who made CrossPoint.

The hardware (schematics, boards, case and the product spec) lives in
[acornelissen/dyad.ink](https://github.com/acornelissen/dyad.ink). Its
`docs/spec.md` section 6 is the firmware spec. The project site,
[dyad.ink](https://dyad.ink), shows where the build stands, and the same
reader runs on jailbroken Kindles through
[dyad.ink for Kindle](https://kindle.dyad.ink).

**Hardware compatibility** Releases are for Rev A only. Both of its panels
share GPIO16 for reset. On Rev B, GPIO48 resets panel B, so it has its own
build, `dyadink-b`, which has not run on a board yet. Each revision refuses the
other's image from microSD or Wi-Fi. Flashing over USB has no such check: match
the build to the board yourself.

## Start here

- **Install or update Rev A** · [USB web installer](https://install.dyad.ink/) · [Wi-Fi and microSD instructions](#updates)
- **Use the reader** · [Guides](docs/) · [Word notes](docs/dyadink-word-notes.md) · [Literary clock](docs/dyadink-literary-clock.md)
- **Explore the code** · [Repository layout](#repository-layout) · [Build requirements](#building) · [Hardware and cases](https://github.com/acornelissen/dyad.ink/tree/main/hardware/rev-a)

## What dyad.ink adds

### Two panels

- Spreads: the left page on panel A, the next on panel B. Each chapter opens
  on panel A (`src/dyadink/SpreadLayout.h`).
- Running heads: the book title over the left page, the chapter over the
  right, with the status bar split across the spread.
- Display > Pages > Chapter edge mark shows progress down the outside edge
  of the page, even with the footer hidden. It starts off.
- Text settings preview the current EPUB page on the facing panel. If the
  page has no usable text, the preview uses a sample instead.
- Book search flags skipped chapters or a result limit above the hits.
- Footnotes open on the facing panel while the page stays put.
- Look up: while you pick a word on one panel, the other shows its dictionary
  entry once the highlight rests. On a spread each page stays on its own
  panel as the highlight moves across. You can also move back into the
  previous spread within the same chapter.
- The companion panel: a chapter map and the chapter's highlights on panel B
  while you read one page at a time on panel A.
- Comics and manga (XTC) paired across both panels, so two-page art meets at
  the hinge.
- A chapter card at a chapter's end: time spent, highlights made, the next
  chapter's length.
- Menus on panel A, with panel B explaining the focused setting or showing the
  selected book.

### The cover display

- A clock kept by the RISC-V ULP through deep sleep, woken each minute by the
  RV-3032's pulse, with the date beneath (`ulp/`, `src/dyadink/CoverClock.cpp`).
- The open book's cover, its details, a random highlight or the last sentence
  you read. A book with no cover image gets a jacket made from its title and
  author.
- A literary clock: the time told by a line from a book that names it,
  changed every quarter hour while the reader is closed (see
  [Literary clock](#literary-clock)).
- Battery and progress beside the clock, the time to full while charging, and
  an "If found" card read from the SD card.
- A short animation it can play as the lid closes, chosen in Settings > Display
  (`src/dyadink/CoverFlourish.h`).
- Optional dust and cobwebs that gather on the cover after days without reading
  (`src/dyadink/CoverDust.cpp`).
- An optional cover pet (Howard the duck, Bernard the cat or Benny the bookworm)
  that stands on the clock band over the cover, keeps its own hours and is fed
  by reading. Chosen in Settings > Display, with its card on panel B; while
  one is chosen it also turns up somewhere on the home screen, and the home's
  rows on panel B gain one for its card (`ulp/pet.c`, `src/dyadink/CoverPet.cpp`,
  `src/dyadink/HomePet.cpp`, art in `scripts/pets/`).

### Power and hardware

- Light sleep while idle, with the frontlight kept lit (`src/dyadink/IdleSleep.cpp`).
- The lid: once shut for a second it sleeps the board and keeps a dated bookmark;
  a quick peek leaves it awake.
- File Transfer and Calibre Wireless stay awake during transfers. With the
  lid closed, they sleep after three minutes without input or a client request.
  With it open, the idle timeout is at least ten minutes unless disabled.
  File Transfer shows the address, latest transfer result and idle sleep
  warnings on the facing panel. Updates wait until the transfer is quiet.
- Low battery: a warning at 10%, a clean shutdown when empty.
- A frontlight that warms through the evening.

### Buttons and UI

- The Dyadell theme, set in Archivo, with on-screen hints beside the buttons
  they label.
- Hold MENU and SELECT for 1.5 seconds to open the quick panel. Its light
  controls show the on/off state, brightness and warmth together.
- Open book Home lists Plugins and saved OPDS catalogues separately.
- Reading pace, time left in the chapter, a daily reading goal and streak.
- A way back after any jump: contents, links, bookmarks, search.

### Updates

- **First install or recovery** · Connect Rev A with a USB-C data cable and open the [web installer](https://install.dyad.ink/) in desktop Chrome or Edge. Keep it plugged in until the installer finishes. USB rewrites the bootloader and selects the first app slot.
- **Wi-Fi** · From 0.3.0, choose Settings > System > Check for updates. Pick a network, check the version and confirm. Checks only run when you ask. The reader verifies a signed Rev A release, writes the unused slot and checks its contents before switching.
- **microSD** · Copy the [release .bin](https://github.com/acornelissen/dyad.ink-firmware/releases/latest) to the card and choose Settings > System > SD card firmware update. Use this or USB once if you're on 0.2.x. Avoid Check for updates on 0.2.0.

- The SD updater accepts only images tagged for dyad.ink
  (`src/network/FirmwareBoardTag.h`). That stops a build for another board
  from driving the wrong pins. It is not a lock: the hardware stays open, and
  you can flash your own build over USB at any time.
- A Wi-Fi or SD update that cannot draw its first screen is undone: the bootloader goes
  back to the firmware it replaced (`src/dyadink/UpdateRollback.h`).
- A Wi-Fi or SD update replaces the firmware, not the bootloader. The flash has run in
  QIO mode since 9c2f1cb6 (29 November 2026); a board last flashed over USB
  before that needs one USB flash to get the QIO bootloader and its speed.

## Building

**Source builds require access to the private FreeInk SDK fork.** To browse the public code, clone without `--recursive`. To update an existing reader, use the [prebuilt release](https://github.com/acornelissen/dyad.ink-firmware/releases/latest). The commands below assume SDK access.

[mise](https://mise.jdx.dev) installs the toolchain (Python, uv, pioarduino,
clang-format) and runs the tasks.

```sh
git clone --recursive https://github.com/acornelissen/dyad.ink-firmware
cd dyad.ink-firmware
mise install

mise run build          # the dyadink env, the bench build for Rev A
mise run build:rev-b    # the dyadink-b env, the bench build for Rev B
mise run build:release  # the dyadink-release env, checked for bench code
mise run build:all      # all three, and CrossPoint's default (C3) env, as CI builds
mise run test           # the host tests (CMake and GoogleTest in test/)
```

Flash over USB-C:

```sh
mise exec -- pio run -e dyadink -t upload
```

The `dyadink` env rebuilds the Arduino core once (then caches it) to select
the RISC-V ULP. If the build goes wrong there, read
[docs/dyadink-ulp-build.md](docs/dyadink-ulp-build.md) first.

Generated files have their own tasks; never edit them by hand:

| Task | Regenerates |
| --- | --- |
| `mise run clock-atlas` | the cover clock's digits, and the date and band glyphs |
| `mise run logo` | the dyad.ink wordmark |
| `mise run fonts:dyadell` | Dyadell's Archivo UI faces |
| `mise run literary-clock` | the literary clock's pack and contact sheets, in `.pio/literary-clock/` (not checked in) |

### Literary clock

The Literary clock cover layout reads a pack file built on a computer from
`scripts/literary_clock/passages.txt`:

```sh
mise run literary-clock
```

Copy `.pio/literary-clock/literary_clock.bin` to the top of the SD card, then
choose Settings > Display > Cover display > Literary clock. Look at
`passages.png` and `day.png` beside it to see the pages. Without the pack, the
cover says how to add it. The format, the rules for adding passages and their
licence are in [docs/dyadink-literary-clock.md](docs/dyadink-literary-clock.md).

## Releases

dyad.ink numbers its releases on its own, from `[dyadink] version` in
`platformio.ini`; CrossPoint's version is separate. A bench build reports
`<version>-dev`.

After CI passes, push a stable tag such as `v0.3.0` matching that version.
The release workflow builds the tagged commit and stages a draft with the
app binary, licence notices, browser bundle and `rev-a.ota`. Only the signing
step in the tag-restricted `stable-signing` environment uses
`DYADINK_SIGNING_KEY`. The reader pins its P-256 public key in
`src/dyadink/UpdateKey.h`. Losing the signing key requires a USB or SD update
to trust a replacement. USB and SD remain open to your own builds.

Run `mise run build:release`, download the draft assets to a directory and run
`mise exec -- test/dyadink_update/check.sh DIRECTORY` before publishing.
Check the web bundle against the app, publish the draft as latest and check
the [installer deployment](installer/). The reader checks
GitHub directly and only offers newer stable versions.

## The bench

The `dyadink` env is the bench build (`DYADINK_BENCH`): it takes key presses
over USB serial and returns screenshots of both panels, so a change can be
checked on the glass from the host. `dyadink-release` leaves it out, and
`scripts/check_release_image.sh` fails a release image that carries it.

```sh
mise run bench -- home tap DOWN wait 1500 spread /tmp/home.png
mise run bench -- settings 1 shot b /tmp/panel-b.png
```

The steps are listed at the top of `scripts/bench_drive.py`. Opening the port
can reset the board, so keep a walk in one run. The board acts on the real
library: a stray SELECT opens a book. Wrap a walk in `save` and `restore` to
put the settings and recent books back afterwards:

```sh
mise run bench -- save settings 3 tap CONFIRM shot a /tmp/a.png restore
```

`save` and `restore` cover the settings and the recent list, not a book's own
reading position, which lives in the book's cache folder: turn back after a
walk that turns pages. A bench key press goes through the input layer but
closes no key contact, so anything that reacts to a key held down (a
background chapter layout pausing, a new cover's art giving way) needs a real
key to test.

The board deep-sleeps after 10 minutes idle, on USB too, and USB serial goes
with it. Press a key to wake it before flashing.

## Repository layout

| Path | What |
| --- | --- |
| [src/dyadink](src/dyadink/) | Both panels, the cover display, power and reading features |
| [ulp](ulp/) | RISC-V code that keeps the cover clock running in deep sleep |
| [src](src/) and [lib](lib/) | Shared CrossPoint code and device-specific integration |
| `freeink-sdk/` | Private submodule with the board profile and drivers |
| [English overrides](lib/I18n/overrides/dyadink-english.yaml) | Reader interface wording |
| [test](test/) | Host tests, including `dyadink_*` |
| [scripts](scripts/) | Build tools, generators and bench driver |
| [docs](docs/) | Reader guides, build notes and CrossPoint references |

## Working on it

- Shared code must still build for CrossPoint's own boards: run
  `mise run build:all` before you push.
- Keep dyad.ink changes behind `FREEINK_DEVICE_DYADINK`, so the fork can keep
  merging from CrossPoint (the `upstream` remote, its `develop` branch).
- Format with `mise exec -- clang-format -i <files>`. Leave the SDK and the
  generated headers alone: the formatter reflows them.
- The last common CrossPoint revision before the history cleanup was
  `60d3c8bb`, now `8c7c7a1e` here. For the next sync, compare against that
  pair or cherry-pick individual upstream changes. Keep local agent files
  out of merges.

## Documentation

- [USER_GUIDE.md](USER_GUIDE.md): CrossPoint's user guide. Most of it applies;
  the buttons and the two panels differ. Use the [dyad.ink update instructions](#updates) for USB, Wi-Fi or microSD.
- [docs/crosspoint-readme.md](docs/crosspoint-readme.md): CrossPoint's own
  README, kept for its internals notes (the SD card cache, the RAM budget).
- [docs/](docs/): CrossPoint's guides to the web server, dictionaries, fonts,
  plugins and translations.

## Translations wanted

dyad.ink speaks every language CrossPoint does, but only CrossPoint's own
strings are translated. Everything dyad.ink adds (the help on panel B, the
Home page, the cover display, its messages) is English only so far. Pick
another language and those parts still show in English.

If you can help, add the missing keys to your language's file in
`lib/I18n/translations/`. Every key in `english.yaml` that your language's
file lacks falls back to English, so the difference between the two is the
work. A translation of a string CrossPoint shares helps more people upstream,
in [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader)
itself; dyad.ink picks it up from there. Credits go in
[docs/translators.md](docs/translators.md).

## Credits and licences

- **CrossPoint Reader:** MIT, Copyright (c) 2025 CrossPoint Reader
  organization ([LICENSE](LICENSE)). This repository is released under it.
- **FreeInk SDK:** MIT, Copyright (c) 2026 FreeInk, derived from the OpenX4
  E-Paper Community SDK, MIT, Copyright (c) 2025 Open X4 E-Paper Contributors
  (see the licence notices attached to [each release](https://github.com/acornelissen/dyad.ink-firmware/releases)).
- **Fonts:** the firmware draws with Archivo (Copyright 2020 The Archivo
  Project Authors) and Noto Sans (Copyright 2022 The Noto Project Authors),
  both under the SIL Open Font License 1.1. The generated font headers are
  Modified Versions under that licence, not MIT. The licence texts sit beside
  the sources in `lib/EpdFont/builtinFonts/source/`.

On the device, Settings > System > About credits CrossPoint on panel B and
carries these notices in full on the pages after. A host test
(`test/dyadink_credits`) holds that text to the licence files word for word.

Other third-party code in the build (ESP-IDF, the Arduino core, NimBLE,
JPEGDEC, AnimatedGIF, wolfSSL and more) comes with its own licence. Each
release carries those notices in `dyadink-<version>-licenses.txt`, which
`scripts/build_release_license.py` writes from the libraries and packages the
release build installed (see [licenses/README.md](licenses/README.md)). The
device's About screen shows only the CrossPoint, FreeInk and font notices, not
the full list.
