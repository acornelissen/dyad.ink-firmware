"""A translation of a printf format keeps English's specifiers, in order."""
from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from gen_i18n import load_translations

TRANSLATIONS = str(ROOT / "lib/I18n/translations")

ENGLISH = """_language_name: "English"
_language_code: "EN"
_order: "0"
_bcp47: "en"
STR_LEFT: "%d min left in %s"
STR_PERCENT: "Hide battery %"
"""


def write_languages(directory: Path, other: str) -> None:
    (directory / "english.yaml").write_text(ENGLISH, encoding="utf-8")
    (directory / "other.yaml").write_text(
        '_language_name: "Other"\n_language_code: "XX"\n_order: "1"\n_bcp47: "xx"\n' + other, encoding="utf-8"
    )


class FormatSpecifiersTest(unittest.TestCase):
    def load(self, other: str):
        with tempfile.TemporaryDirectory() as d:
            write_languages(Path(d), other)
            return load_translations(d)

    def test_the_same_specifiers_in_order_pass(self):
        self.load('STR_LEFT: "noch %d Min. in %s"\n')

    def test_a_dropped_specifier_is_refused(self):
        with self.assertRaises(ValueError):
            self.load('STR_LEFT: "noch %d Min."\n')

    def test_a_reordered_specifier_is_refused(self):
        with self.assertRaises(ValueError):
            self.load('STR_LEFT: "in %s noch %d Min."\n')

    def test_an_added_specifier_is_refused(self):
        with self.assertRaises(ValueError):
            self.load('STR_LEFT: "noch %d Min. in %s, %s"\n')

    def test_a_literal_percent_outside_a_format_is_allowed(self):
        # "% d" reads as a specifier, but English has none here, so this is not a format.
        self.load('STR_PERCENT: "Ocultar % de batería"\n')

    def test_the_shipped_translations_pass(self):
        load_translations(TRANSLATIONS)


if __name__ == "__main__":
    unittest.main()
