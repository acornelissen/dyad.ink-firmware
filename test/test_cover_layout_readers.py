"""dip-q1f.36: with the rotating deck, the cover display can show another
layout than the one chosen in settings. Code that means "what the cover
shows" asks cover_deck::shownLayout(); code that decides what to keep for a
layout (a highlight, the last line, the pace) asks cover_deck::layoutInUse().
Only the deck itself, the settings list and the bench log read the setting.
This test catches a new direct read, from this branch or a merged one."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"

# The setting as a member: SETTINGS.coverLayout, a pointer to it, its
# declaration. The quoted key "coverLayout" (help, groups, the quick panel's
# picker) names the row, not the value.
READ = re.compile(r'(?<!")\bcoverLayout\b(?!")')

ALLOWED = {
    "CrossPointSettings.h",  # its declaration
    "SettingsList.cpp",  # the setting's row
    "dyadink/CoverDeckPlace.cpp",  # the deck, which owns the layout shown
}


def code(text):
    """The text without its // comments."""
    return re.sub(r"//[^\n]*", "", text)


def without_bench_log(text):
    """CoverClock.cpp without describe(), the bench log, which prints both."""
    return re.sub(r"\nvoid describe\(.*?\n}\n", "\n", text, flags=re.S)


class CoverLayoutReadersTest(unittest.TestCase):
    def test_bench_log_is_found(self):
        clock = (SRC / "dyadink/CoverClock.cpp").read_text()
        self.assertIn("void describe(", clock)
        self.assertNotEqual(without_bench_log(clock), clock)

    def test_the_setting_is_read_only_by_the_deck(self):
        found = []
        for path in sorted(SRC.rglob("*")):
            if path.suffix not in (".cpp", ".h"):
                continue
            name = path.relative_to(SRC).as_posix()
            if name in ALLOWED:
                continue
            text = code(path.read_text(errors="replace"))
            if name == "dyadink/CoverClock.cpp":
                text = without_bench_log(text)
            for number, line in enumerate(text.splitlines(), 1):
                if READ.search(line):
                    found.append(f"src/{name}:{number}: {line.strip()}")
        self.assertEqual(
            found,
            [],
            "read the cover's layout through cover_deck::shownLayout() (what the "
            "cover shows) or cover_deck::layoutInUse() (what is kept for a layout), "
            "not the setting",
        )


if __name__ == "__main__":
    unittest.main()
