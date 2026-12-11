"""dyad.ink's English overrides replace English text only for keys English has."""
from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from gen_i18n import load_translations, parse_yaml_file

TRANSLATIONS = str(ROOT / "lib/I18n/translations")
DYADINK = ROOT / "lib/I18n/overrides/dyadink-english.yaml"


class EnglishOverridesTest(unittest.TestCase):
    def test_overrides_replace_english_and_untranslated_languages(self):
        codes, _, _, _, strings, _ = load_translations(TRANSLATIONS, english_overrides=str(DYADINK))
        self.assertEqual(strings["STR_SLEEP_SCREEN"][codes.index("EN")], "Sleep screen")

    def test_without_overrides_english_is_unchanged(self):
        codes, _, _, _, strings, _ = load_translations(TRANSLATIONS)
        self.assertEqual(strings["STR_SLEEP_SCREEN"][codes.index("EN")], "Sleep Screen")

    def test_an_override_that_changes_a_printf_format_is_refused(self):
        with tempfile.NamedTemporaryFile("w", suffix=".yaml", delete=False) as f:
            f.write('STR_PLUGIN_UNINSTALL_CONFIRM: "Uninstall it?"\n')
        with self.assertRaises(ValueError):
            load_translations(TRANSLATIONS, english_overrides=f.name)

    def test_an_unknown_key_is_refused(self):
        with tempfile.NamedTemporaryFile("w", suffix=".yaml", delete=False) as f:
            f.write('STR_NOT_A_REAL_KEY: "x"\n')
        with self.assertRaises(ValueError):
            load_translations(TRANSLATIONS, english_overrides=f.name)

    # dyad.ink's copy fixes beyond case: UK spelling, an ellipsis, a plainer
    # legend, a low battery warning that says what to do, About's credits,
    # "Card" for the card in Browse files, Clear Reading Cache naming what goes
    # with the layout (positions and dyad.ink's reading records).
    COPY_FIXES = {
        "STR_LONG_PRESS_BEHAVIOR",
        "STR_SYNC_BEHAVIOR",
        "STR_ADD_HIDDEN_NETWORK",
        "STR_NETWORK_LEGEND",
        "STR_BATTERY_LOW",
        "STR_HELP_ABOUT",
        "STR_SD_CARD",
        "STR_HELP_CLEAR_READING_CACHE",
    }

    def test_dyadink_overrides_only_change_case(self):
        english = parse_yaml_file(str(ROOT / "lib/I18n/translations/english.yaml"))
        for key, value in parse_yaml_file(str(DYADINK)).items():
            if key.startswith("_") or key in self.COPY_FIXES:
                continue
            with self.subTest(key=key):
                self.assertEqual(value.lower(), english[key].lower())


if __name__ == "__main__":
    unittest.main()
