"""dip-3wt: the cover's saved highlight and last line are kept against the
book's path in /.crosspoint. Renaming a book in the file browser moves its
cache and bookmarks, so it moves these too, as the reader does when it moves
a finished book to the Read folder. Both go through book_records::moved
(dip-2hi.17), which moves them with cover_info::bookMoved."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "src/activities/home/FileBrowserActivity.cpp"
BOOK_RECORDS = ROOT / "src/dyadink/BookRecords.cpp"


class RenameMovesCoverStateTest(unittest.TestCase):
    def test_rename_calls_book_moved_with_old_and_new_path(self):
        text = SOURCE.read_text()
        rename = text[text.index("void FileBrowserActivity::renameSelectedFile(") :]
        self.assertRegex(rename, r"book_records::moved\(\s*oldPath,\s*newPath\s*\)")

    def test_book_records_move_the_cover_state(self):
        text = BOOK_RECORDS.read_text()
        moved = text[text.index("void moved(") :]
        self.assertRegex(moved, r"cover_info::bookMoved\(\s*fromBookPath,\s*toBookPath\s*\)")


if __name__ == "__main__":
    unittest.main()
