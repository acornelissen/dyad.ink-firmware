"""dyad.ink's reader saves the Home place, the cover's last line and its
highlight as it closes, each keyed by the book's path. Upstream (#3724)
clears APP_STATE.openEpubPath when a book opens and sets it again only once
the first page is shown, so a reader closed while that page draws found it
empty and saved them under no book: Home lost its place. The reader's own
bookPath is set for its whole life."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
READER_SEAMS = ["src/dyadink/EpubReaderDyadink.cpp", "src/dyadink/XtcReaderDyadink.cpp"]


class ReaderExitPathTest(unittest.TestCase):
    def test_reader_saves_key_on_its_own_book_path(self):
        for name in READER_SEAMS:
            source = (ROOT / name).read_text()
            self.assertNotIn("APP_STATE.openEpubPath", source, name)


if __name__ == "__main__":
    unittest.main()
