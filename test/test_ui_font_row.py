"""dyad.ink offers no UI font row until panel B can take the font too.

Upstream's UI font (Display > UI font) rebinds the UI font slots of the main
renderer only; dyad.ink's panel B draws with its own renderer, so a chosen font
would show on panel A's menus and not on panel B. The settings screen asks
setting_groups::offersUiFont() before adding the row; this checks that it does,
and that the answer is no on dyad.ink and yes on other boards.

Run: python3 test/test_ui_font_row.py (requires a C++17 compiler).
"""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
activity = (ROOT / "src/activities/settings/SettingsActivity.cpp").read_text()

lines = activity.splitlines()
at = next(i for i, line in enumerate(lines) if "addAction" in line and "SettingAction::UiFont)" in line)
assert "setting_groups::offersUiFont()" in lines[at] + lines[at - 1], lines[at - 1 : at + 1]

program = r"""
#include "dyadink/SettingGroups.h"
#include <cassert>
#include <cstring>
int main(int, char** argv) { assert(setting_groups::offersUiFont() == (std::strcmp(argv[1], "1") == 0)); }
"""
with tempfile.TemporaryDirectory() as directory:
    source = Path(directory) / "ui_font.cpp"
    source.write_text(program)
    for device, offered in (("DYADINK", False), ("X4", True), ("X4PRO", True)):
        binary = Path(directory) / device
        subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", f"-DFREEINK_DEVICE_{device}=1",
                        "-I", str(ROOT / "src"), "-I", str(ROOT / "lib/I18n"),
                        "-I", str(ROOT / "freeink-sdk/libs/hardware/XteinkDetect/test/host/stubs"),
                        "-I", str(ROOT / "freeink-sdk/libs/hardware/BoardConfig/include"),
                        str(source), "-o", str(binary)], check=True)
        subprocess.run([str(binary), "1" if offered else "0"], check=True)
print("UI font row checks passed")
