"""dyad.ink lists its Controls rows directly under Controls, without upstream's groups.

Upstream sorts Settings > Controls into Power button, Front buttons, Side
buttons and Taps and gestures. dyad.ink (six keys, no power key, no touch) keeps
the one list it had before. The settings screen asks
setting_groups::groupsControls() before it filters rows by group or adds the
group rows; this checks that it does, that the answer is no on dyad.ink and yes
on other boards, that panel B has help for every Controls row dyad.ink shows,
and that the web settings page, which groups Controls too, is flattened by
dyad.ink's stylesheet.

Run: python3 test/test_controls_groups.py (requires a C++17 compiler).
"""
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
activity = (ROOT / "src/activities/settings/SettingsActivity.cpp").read_text()
settings_list = (ROOT / "src/SettingsList.cpp").read_text()
help_source = (ROOT / "src/dyadink/SettingHelp.cpp").read_text()

# The row filter keeps every Controls row when the board does not group them.
include = re.search(r"const auto include = \[this\]\(const SettingInfo& setting\) \{(.*?)\};", activity, re.S)
assert include, "the row filter moved"
assert re.search(r"!setting_groups::groupsControls\(\)\s*\|\|\s*belongsToControlsGroup\(setting, controlsGroup\)",
                 include.group(1)), include.group(1)

# The group rows are added only when the board groups them; the flat list keeps the
# Home button and Remap rows that the screen had before the groups.
controls = activity[activity.index("if (section == SettingsSection::Controls) {"):]
flat = re.search(r"if \(controlsGroup == ControlsGroup::Root && !setting_groups::groupsControls\(\)\) \{(.*?)\n    \}",
                 controls, re.S)
assert flat, "no flat branch ahead of the groups"
assert "SettingAction::HomeButton" in flat.group(1) and "SettingAction::RemapFrontButtons" in flat.group(1)
assert "addGroup" not in flat.group(1)
assert controls.index(flat.group(0)) < controls.index("addGroup(ControlsGroup::Power")

# Panel B explains every Controls row dyad.ink shows (no power key, no touch, no
# Home key, no side layout or menu long-press setting).
DYADINK_CONTROLS = ["frontButtonFollowOrientation", "sideButtonFollowOrientation", "longPressButtonBehavior",
                    "buttonChords", "tiltPageTurn", "backShortToFileBrowser"]
control_keys = set(re.findall(r'"(\w+)",\s*StrId::STR_CAT_CONTROLS', settings_list))
help_keys = set(re.findall(r'\{"(\w+)",\s*StrId::STR_HELP_\w+\}', help_source))
for key in DYADINK_CONTROLS:
    assert key in control_keys, f"{key} is no longer a Controls row"
    assert key in help_keys, f"{key} has no panel B help"

# The web page groups Controls the same way; dyad.ink's stylesheet flattens it again,
# by the markup upstream's page writes.
page = (ROOT / "src/network/html/SettingsPage.html").read_text()
overlay_css = (ROOT / "web-overlays/dyadink/assets/web.css").read_text()
assert "'<section class=\"controls-group\"><h3>'" in page, "the web page's group markup changed"
assert ".web-ui .controls-group h3,\n#row-setting-longPressButtonBehavior {\n  display: none;" in overlay_css
# The stylesheet hides the Front buttons copy of Page turn long press. The Side buttons copy must then
# exist (side orientation is a dyad.ink row), end the list, and pass its value to the hidden copy.
assert "['Side buttons', ['sideButtonLayout', 'sideButtonFollowOrientation']]" in page
assert "if (title === 'Side buttons') keys.push('longPressButtonBehavior');" in page
assert "const suffix = assigned.has(key) ? '-side' : '';" in page, "the second long-press row's id changed"
assert "getControl(key).value = source.value;" in page
assert page.index("'Side buttons'") < page.index("'Taps and gestures'")
assert "sideButtonFollowOrientation" in DYADINK_CONTROLS

program = r"""
#include "dyadink/SettingGroups.h"
#include <cassert>
#include <cstring>
int main(int, char** argv) { assert(setting_groups::groupsControls() == (std::strcmp(argv[1], "1") == 0)); }
"""
with tempfile.TemporaryDirectory() as directory:
    source = Path(directory) / "controls_groups.cpp"
    source.write_text(program)
    # I18n.h needs the generated I18nKeys.h, which a host-only checkout lacks; StrId is all it is needed for.
    (Path(directory) / "I18n.h").write_text("#pragma once\nenum class StrId { STR_NONE_OPT };\n")
    for device, grouped in (("DYADINK", False), ("X4", True), ("X4PRO", True), ("PAPERS3", True)):
        binary = Path(directory) / device
        subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", f"-DFREEINK_DEVICE_{device}=1",
                        "-I", directory, "-I", str(ROOT / "src"),
                        "-I", str(ROOT / "freeink-sdk/libs/hardware/XteinkDetect/test/host/stubs"),
                        "-I", str(ROOT / "freeink-sdk/libs/hardware/BoardConfig/include"),
                        str(source), "-o", str(binary)], check=True)
        subprocess.run([str(binary), "1" if grouped else "0"], check=True)
print("Controls groups checks passed")
