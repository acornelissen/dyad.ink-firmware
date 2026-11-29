"""dip-3wt: the cover's saved highlight and last line are kept against the
book's path in /.crosspoint. Renaming a book in the file browser moves its
cache and bookmarks, so it moves these too (cover_info::bookMoved), as the
reader does when it moves a finished book to the Read folder."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "src/activities/home/FileBrowserActivity.cpp"


class RenameMovesCoverStateTest(unittest.TestCase):
    def test_rename_calls_book_moved_with_old_and_new_path(self):
        text = SOURCE.read_text()
        rename = text[text.index("void FileBrowserActivity::renameSelectedFile(") :]
        self.assertRegex(rename, r"cover_info::bookMoved\(\s*oldPath,\s*newPath\s*\)")


if __name__ == "__main__":
    unittest.main()
