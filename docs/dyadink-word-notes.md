# Word notes

Word notes put a short definition of each uncommon word on the page beside
it. Panel A shows the page, and panel B lists its uncommon words, each in bold
with one or two lines of definition under it. Nothing has to be selected.

Turn them on in the reader menu: **Word notes**. They show on portrait
spreads, either way up, in place of the next page, like the companion panel
and a pinned page. Only one of the three holds panel B: turning one on turns
the others off. The book is then read one page at a time on panel A.

## What Word notes need

- A dictionary: see [Dictionary](dictionary.md), and choose it in
  **Settings > Reader > Dictionary**.
- The list of common words, `common-words.txt`, in the `dictionaries` folder
  of the SD card, next to the dictionary folders:

  ```text
  /dictionaries/common-words.txt
  /dictionaries/<your dictionary>/<stem>.idx
  ```

  The hidden `/.dictionaries/` folder works too. Copy the file with the web
  file transfer (see [Web server](webserver.md)) or with a card reader. The
  repository keeps it at `sdcard/dictionaries/common-words.txt`.

Without either, panel B says what is missing and what to do. A list copied
later is found on the next page.

## Which words are noted

A word is noted when it is not among the 50,000 most common English word forms
in the list. Words of fewer than four letters, words with digits, and
capitalised words that do not start a sentence (most often names) are left
out. A plural counts as common when its singular is. Each word is noted once,
in page order, and a word with no definition in the dictionary is left out.
Panel B lists up to eight, as many as fit.

Definitions are looked up after the page shows, one word at a time, and a key
press stops the work so the page turns at once. Until the new page's notes are
ready, panel B keeps the last page's. The last six pages' notes are kept, so
turning back shows them at once.

The first time a dictionary is used, it is indexed (see
[Dictionary](dictionary.md)): panel B says so, and the keys wait a few seconds.

## Make the list again

```sh
mise run common-words          # 50,000 words
mise run common-words -- 40000 # another size
```

`scripts/gen_common_words.py` takes the words from the
[wordfreq](https://github.com/rspeer/wordfreq) package's English data. The
file is plain text: the line `dyadink-common-words 1`, comment lines starting
with `#` that name the source and licence, then one lower-case word per line,
sorted by their UTF-8 bytes. The reader refuses a file that is not sorted, or
is over 2 MB.

At 50,000 words the file is about 430 KB. Measured on four public-domain novels
(Emma, Moby-Dick, The Man Who Was Thursday, Alice in Wonderland) in pages of
250 words, it leaves about five words a page to note (90% of pages ten or
fewer). At 40,000 it is about six, with words such as "obliging" and "darted"
among them; at 30,000, eight.

## Licence

The list is derived from wordfreq's data, which is licensed under
[CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). So is the list,
and its header keeps the attribution. wordfreq is by Robyn Speer; its data
includes SUBTLEX (Marc Brysbaert et al., freely available data,
<http://crr.ugent.be/programs-data/subtitle-frequencies>), OpenSubtitles
(<http://www.opensubtitles.org/>), Google Books Ngrams
(<http://books.google.com/ngrams>), Wikipedia, the Leeds Internet Corpus,
ParaCrawl and other sources named in wordfreq's README.
