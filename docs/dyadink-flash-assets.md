# dyad.ink 0.2.0 flash assets

Keep the four reading sizes and all interface languages for now. If space
gets tight, assess optional German hyphenation first. Its single table is
larger than the other ten combined. These are linked data sizes. Actual
savings depend on the replacement code, asset format and linker alignment.

Measured on the local `dyadink-release` rebuild at `fbe5a403` (SDK
`7e98b7c5`). The 5,825,872-byte application image leaves 727,728 bytes in
the 6,553,600-byte slot. This excludes the factory bootloader and partition
table. The rebuild differs from the published image in the ELF digest and
checksums only.

## Hyphenation (dip-7cg.82)

| Trie | Bytes |
| --- | ---: |
| German | 206,259 |
| Russian | 33,340 |
| English | 26,943 |
| Swedish | 23,591 |
| Ukrainian | 21,308 |
| Polish | 15,526 |
| Spanish | 13,645 |
| French | 6,984 |
| Italian | 1,551 |
| Finnish | 1,250 |
| Portuguese | 1,061 |
| **Total** | **351,458** |

The registry maps `en` to American patterns and `uk` to Ukrainian
(`lib/Epub/Epub/hyphenation/LanguageRegistry.cpp` and
`licenses/hyphenation.txt`). Keeping English alone would move 324,515
bytes out of flash. British patterns would need a separate source and a
decision about matching regional tags.

The current descriptor points into flash. Loading German in full would
require at least 206,259 bytes of contiguous memory for its data. Before
moving it to SD, compare peak memory and chapter layout time, validate
versions, lengths and trie offsets, and test damaged or missing files.
Keep reading available without the affected patterns. Invalidate cached
pagination when the active patterns change.

## Interface languages (dip-7cg.83)

| Compiled messages | Text bytes | Offset bytes | Total bytes |
| --- | ---: | ---: | ---: |
| English | 30,912 | 2,040 | 32,952 |
| Other 34 languages | 412,360 | 69,360 | 481,720 |
| **All 35** | **443,272** | **71,400** | **514,672** |

`scripts/gen_i18n.py` already supports a build-time subset via
`custom_i18n_builtin_langs`. Each language has 1,020 two-byte offsets.
`lib/I18n/I18n.cpp` uses the high bit for English fallback. The English
text has only 1,855 bytes left under the generator's 32,767-byte limit.
Track that limit independently of overall flash space.

SD packs would need stable message IDs or an exact key-set match, bounds
checks on every offset and string terminator, and a complete English
fallback when a pack is missing, damaged or incompatible. The current
lookup returns pointers into flash. Any loader must keep those pointers
valid across language and card changes.

## Reading fonts (dip-7cg.84)

| Noto Sans size | Bytes across regular, bold, italic and bold italic |
| --- | ---: |
| 12 pt | 138,952 |
| 14 pt | 163,405 |
| 16 pt | 183,903 |
| 18 pt | 209,346 |
| **Total** | **695,606** |

Archivo UI faces account for a separate 318,131 bytes. The 32 shared
tables add 18,602 bytes once across the families. The per-size totals
include glyphs, bitmaps and private tables.

`src/ReaderFontSizes.h` uses all four sizes for scaling. The cover also
uses all four in `src/dyadink/CoverInfo.cpp`. Removing a menu choice
alone would leave references in place. Preserve small and large offline
options. Any reduction needs checks for saved size selection, missing SD
fonts, heading scaling, cover layout, pagination and restored position.

## Reproduce

After building `dyadink-release`, run from the repository root. Adjust
the toolchain path if needed. The linker map places these symbols in
`.flash.rodata`. Count only the named arrays and descriptors. This
excludes padding, lookup code, language metadata and runtime allocations.

```sh
build=.pio/build/dyadink-release
wc -c < "$build/firmware.bin"
mise x -- "$HOME/.platformio/tools/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-nm" \
  -SC -td "$build/firmware.elf" |
awk '
  $3 !~ /^[Dd]$/ { next }
  $4 ~ /_trie_data$/ { print $4, $2+0; sum["tries"] += $2 }
  $4 ~ /^i18n_strings::(STRINGS_|OFFSETS_)/ {
    lang = ($4 ~ /_EN(_DATA)?$/ ? "English" : "other")
    kind = ($4 ~ /OFFSETS_/ ? "offsets" : "text")
    sum[lang " " kind] += $2
  }
  $4 ~ /^notosans_/ { split($4, fields, "_"); sum[fields[2] " pt"] += $2 }
  $4 ~ /^archivo_/ { sum["Archivo"] += $2 }
  $4 ~ /^builtin_font_tables::/ { sum["shared"] += $2 }
  END { for (key in sum) print key, sum[key] }
'
```
