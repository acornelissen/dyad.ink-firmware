"""dyad.ink groups its reader menu under headings; other boards keep upstream's list.

reader_menu_groups::arrange (src/dyadink/ReaderMenuGroups.h) sorts the rows and
sets MenuItem::heading; DyadinkReaderMenuGroupsTest runs it on a stand-in for
the menu's row type. This checks what that test cannot: that only dyad.ink calls
it, that a row's heading reaches the list, that the stand-in names the menu's
real actions, that every row the menu can add has a group, and the headings'
English.

Run: python3 test/test_reader_menu_groups.py
"""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
header = (ROOT / "src/activities/reader/EpubReaderMenuActivity.h").read_text()
source = (ROOT / "src/activities/reader/EpubReaderMenuActivity.cpp").read_text()
groups = (ROOT / "src/dyadink/ReaderMenuGroups.h").read_text()
stand_in = (ROOT / "test/dyadink_reader_menu_groups/ReaderMenuGroupsTest.cpp").read_text()
english = (ROOT / "lib/I18n/translations/english.yaml").read_text()

# Only dyad.ink arranges, before the row items are built from the rows.
constructor = source[source.index("EpubReaderMenuActivity::EpubReaderMenuActivity("):]
constructor = constructor[: constructor.index("\n}\n")]
call = re.search(r"#if FREEINK_DEVICE_DYADINK\n\s*reader_menu_groups::arrange\(menuItems\);.*\n#endif",
                 constructor)
assert call, constructor
assert constructor.index(call.group(0)) < constructor.index("buildMenuRowItems();")
assert source.count("reader_menu_groups::") == 1

# A row has no heading unless something gives it one; the list draws the one it has.
assert "StrId heading = StrId::STR_NONE_OPT;" in header
row_items = source[source.index("void EpubReaderMenuActivity::buildMenuRowItems()"):]
row_items = row_items[: row_items.index("\n}\n")]
assert ("if (menuItems[i].heading != StrId::STR_NONE_OPT) item.sectionHeading = I18N.get(menuItems[i].heading);"
        in row_items), row_items


def enum_names(text, opening):
    body = text[text.index(opening) + len(opening):]
    body = body[: body.index("}")]
    return [re.sub(r"//.*", "", line).strip().rstrip(",") for line in body.splitlines()
            if re.sub(r"//.*", "", line).strip()]


# The test's stand-in is the menu's MenuAction, in order, plus its one made-up row.
real = enum_names(header, "enum class MenuAction {")
test = enum_names(stand_in, "enum class Action {")
assert test == real + ["NEW_UPSTREAM_ROW"], (real, test)

# Every row the menu can add lands in a group, never unheaded among them.
added = set(re.findall(r"items\.push_back\(\{MenuAction::(\w+),", source))
placed = set(re.findall(r"Action::(\w+)", groups))
assert added, "buildMenuItems moved"
assert added <= placed, sorted(added - placed)
assert placed <= set(real), sorted(placed - set(real))

# The headings, as Albert worded them (Display is Settings' own Display).
for key, text in (("STR_GROUP_GO_TO", "Go to"), ("STR_GROUP_THIS_PAGE", "This page"),
                  ("STR_GROUP_PANEL_B", "Panel B"), ("STR_CAT_DISPLAY", "Display"),
                  ("STR_GROUP_CONNECT", "Connect"), ("STR_MORE_ACTIONS", "More")):
    assert f'{key}: "{text}"\n' in english, key
    assert f"StrId::{key}" in groups, key
# dip-0mv: the XTC reader menu arranges its rows the same way, and shows them
# in a list that draws each row's heading like the EPUB menu's.
xtc = (ROOT / "src/dyadink/XtcReaderDyadink.cpp").read_text()
assert "reader_menu_groups::arrange(rows);" in xtc
assert xtc.index("reader_menu_groups::arrange(rows);") < xtc.index("std::make_unique<Menu>(")
xtc_menu = (ROOT / "src/dyadink/XtcReaderMenuActivity.cpp").read_text()
assert "item.sectionHeading = I18N.get(" in xtc_menu

print("Reader menu group checks passed")
