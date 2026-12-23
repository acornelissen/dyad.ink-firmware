"""dyad.ink's panel B help for settings rows lives in src/dyadink/SettingHelp.cpp
(dip-2hi.3), keyed by each row's persisted key or, for an action row, its name.
Upstream renaming or dropping a row would leave a table entry pointing at
nothing, and the help would silently vanish; these tests catch that, and keep
the help out of upstream's files."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
HELP = (ROOT / "src/dyadink/SettingHelp.cpp").read_text()
SETTINGS_LIST = (ROOT / "src/SettingsList.cpp").read_text()
SETTINGS_ACTIVITY = (ROOT / "src/activities/settings/SettingsActivity.cpp").read_text()
ENGLISH = (ROOT / "lib/I18n/translations/english.yaml").read_text()


def table(name):
    body = re.search(r"constexpr \w+ " + name + r"\[\] = \{(.*?)\n\};", HELP, re.S).group(1)
    return re.findall(r"\{\s*(\"\w+\"|StrId::\w+),\s*StrId::(\w+)\s*\}", body)


ROWS = [(key.strip('"'), help_id) for key, help_id in table("ROWS")]
ACTIONS = [(name.removeprefix("StrId::"), help_id) for name, help_id in table("ACTIONS")]


class SettingHelpTest(unittest.TestCase):
    def test_tables_are_read(self):
        self.assertGreater(len(ROWS), 50)
        self.assertGreater(len(ACTIONS), 10)

    def test_every_row_key_is_a_settings_list_key(self):
        keys = set(re.findall(r'"(\w+)"', SETTINGS_LIST))
        missing = [key for key, _ in ROWS if key not in keys]
        self.assertEqual(missing, [], "no settings row has these keys any more")

    def test_every_action_name_is_an_action_row(self):
        names = set(re.findall(r"addAction\(SettingsSection::\w+,\s*StrId::(\w+)", SETTINGS_ACTIVITY))
        missing = [name for name, _ in ACTIONS if name not in names]
        self.assertEqual(missing, [], "no action row has these names any more")

    def test_each_row_and_action_appears_once(self):
        self.assertEqual(len({key for key, _ in ROWS}), len(ROWS))
        self.assertEqual(len({name for name, _ in ACTIONS}), len(ACTIONS))

    def test_every_help_string_exists_in_english(self):
        ids = [help_id for _, help_id in ROWS + ACTIONS]
        missing = [i for i in ids if not re.search(r"^" + i + r":", ENGLISH, re.M)]
        self.assertEqual(missing, [])

    def test_closing_animation_has_an_option_and_a_help_line_per_kind(self):
        # The stored value is the option's place (cover_flourish::Kind).
        header = (ROOT / "src/dyadink/CoverFlourish.h").read_text()
        kinds = re.search(r"enum Kind : uint8_t \{(.*?)\};", header, re.S).group(1)
        names = [k.split("=")[0].strip() for k in kinds.split(",")]
        self.assertEqual(names[-1], "KIND_COUNT")
        options = re.search(r"STR_COVER_FLOURISH,.*?LABELS<(.*?)>,\s*\"coverFlourish\"", SETTINGS_LIST, re.S).group(1)
        self.assertEqual(len(re.findall(r"StrId::\w+", options)), len(names) - 1)
        choices = re.search(r"FLOURISH_CHOICES\[\] = \{(.*?)\};", HELP, re.S).group(1)
        self.assertEqual(len(re.findall(r"StrId::\w+", choices)), len(names) - 1)

    def test_upstream_files_carry_no_help(self):
        for text in (SETTINGS_LIST, SETTINGS_ACTIVITY):
            self.assertNotIn("withHelp", text)
            self.assertNotIn("helpId", text)


if __name__ == "__main__":
    unittest.main()
