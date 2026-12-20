"""Both local moves must notify every book-path listener after a successful move."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
BROWSER = ROOT / "src/activities/home/FileBrowserActivity.cpp"
READER = ROOT / "src/activities/reader/EpubReaderActivity.cpp"
CACHE = ROOT / "src/util/BookCacheUtils.cpp"
BOOK_RECORDS = ROOT / "src/dyadink/BookRecords.cpp"


def function(path, signature):
    text = path.read_text()
    start = text.index(signature)
    return text[start : text.index("\n}", start)]


class RenameMovesCoverStateTest(unittest.TestCase):
    def test_rename_notifies_after_the_move(self):
        rename = function(BROWSER, "void FileBrowserActivity::renameSelectedFile(")
        self.assertIn("bookMoved(oldPath, newPath, oldCachePath, newCachePath);", rename)
        self.assertLess(rename.index("ClippingStore::moveBook("), rename.index("bookMoved("))

    def test_finished_book_keeps_the_old_cache_if_only_the_book_moved(self):
        move = function(READER, "void moveFinishedBookToReadFolder(")
        self.assertIn("bookMoved(srcPath, dstPath, oldCachePath, cacheMoved ? newCachePath : oldCachePath);", move)
        self.assertLess(move.index("ClippingStore::moveBook("), move.index("bookMoved("))

    def test_local_moves_update_all_listeners(self):
        moved = function(CACHE, "void bookMoved(")
        self.assertIn("sleepImageChanged(newPath.c_str());", moved)
        self.assertIn("RECENT_BOOKS.updatePath(oldPath, newPath, oldCachePath, newCachePath);", moved)
        self.assertIn("book_records::moved(oldPath, newPath);", moved)
        self.assertIn("syncEngine::sleepBookMoved(oldPath, newPath);", moved)
        self.assertRegex(moved, r"if \(APP_STATE.openEpubPath == oldPath\) \{\s*APP_STATE.openEpubPath = newPath;")

    def test_book_records_move_the_cover_state(self):
        moved = function(BOOK_RECORDS, "void moved(")
        self.assertRegex(moved, r"cover_info::bookMoved\(\s*fromBookPath,\s*toBookPath\s*\)")


if __name__ == "__main__":
    unittest.main()
