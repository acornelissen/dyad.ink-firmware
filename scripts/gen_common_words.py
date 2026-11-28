"""Generate sdcard/dictionaries/common-words.txt for Word notes (dip-q1f.25).

Word notes, on panel B, define the words on the page that are not in this list.
The list holds the most common English word forms of four or more letters, from
the wordfreq package's English data, lower case and sorted by their UTF-8
bytes, so the reader can binary-search it in memory.

The file is plain text. Its first line is the format and version,
"dyadink-common-words 1"; the lines starting with "#" after it are the source
and licence, which must travel with the file (CC BY-SA 4.0); then one word per
line. Copy it to /dictionaries/ on the SD card.

Usage: mise run common-words [N]
"""

import importlib.metadata
import re
import sys
import unicodedata
from pathlib import Path

from wordfreq import top_n_list

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "sdcard/dictionaries/common-words.txt"
MAGIC = "dyadink-common-words 1"
DEFAULT_COUNT = 50000
MIN_LETTERS = 4  # the reader skips shorter words, so the list leaves them out
MAX_BYTES = 47  # the reader's longest word line
# Letters, with at most one apostrophe inside ("couldn't", "o'clock").
WORD = re.compile(r"^[^\W\d_]+(?:'[^\W\d_]+)?$")


def words(count: int) -> list[str]:
    kept: list[str] = []
    seen: set[str] = set()
    # wordfreq ranks every token; letters-only forms are most of its top ones.
    for raw in top_n_list("en", count * 3, wordlist="best"):
        word = unicodedata.normalize("NFC", raw)
        letters = sum(1 for c in word if c != "'")
        if word != word.lower() or not WORD.match(word) or letters < MIN_LETTERS:
            continue
        if len(word.encode()) > MAX_BYTES or word in seen:
            continue
        seen.add(word)
        kept.append(word)
        if len(kept) == count:
            return kept
    sys.exit(f"wordfreq gave only {len(kept)} words of the {count} asked for")


def main() -> None:
    count = int(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT_COUNT
    version = importlib.metadata.version("wordfreq")
    chosen = sorted(words(count), key=lambda w: w.encode())
    header = [
        MAGIC,
        f"# The {count} most common English word forms of {MIN_LETTERS} or more letters,",
        f"# from wordfreq {version} by Robyn Speer (https://github.com/rspeer/wordfreq).",
        "# Made by scripts/gen_common_words.py for dyad.ink Word notes.",
        "# Licence: CC BY-SA 4.0, https://creativecommons.org/licenses/by-sa/4.0/",
        "# wordfreq's data includes SUBTLEX (Marc Brysbaert et al., freely available",
        "# data, http://crr.ugent.be/programs-data/subtitle-frequencies), OpenSubtitles",
        "# (http://www.opensubtitles.org/), Google Books Ngrams",
        "# (http://books.google.com/ngrams), Wikipedia, the Leeds Internet Corpus,",
        "# ParaCrawl, NewsCrawl, GlobalVoices, OSCAR, Twitter and Reddit.",
    ]
    OUT.parent.mkdir(parents=True, exist_ok=True)
    text = "\n".join(header + chosen) + "\n"
    OUT.write_bytes(text.encode())
    print(f"{OUT.relative_to(ROOT)}: {count} words, {len(text.encode())} bytes")


if __name__ == "__main__":
    main()
