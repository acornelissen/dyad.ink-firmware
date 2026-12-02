"""The power-button settings show only on boards with a power key.

Compiles CrossPointSettings::hasPowerKey() and the production isHiddenOnDevice()
against the real board profiles (freeink-sdk BoardConfig.h), one device per
build, with small stubs for the runtime probes.

Run: python3 test/test_power_key_settings.py (requires a C++17 compiler).
"""
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
settings_header = (ROOT / "src/CrossPointSettings.h").read_text()
settings_list = (ROOT / "src/SettingsList.h").read_text()


def block(source, signature):
    start = source.index(signature)
    opening = source.index("{", start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


has_power_key = block(settings_header, "static bool hasPowerKey()")
hidden = block(settings_list, "inline bool isHiddenOnDevice(")
names = sorted(set(re.findall(r"StrId::(STR_\w+)", hidden)) |
               {"STR_SHORT_PWR_BTN", "STR_POWER_DOUBLE_CLICK", "STR_PWR_BTN_FOOTNOTE_BACK", "STR_LANGUAGE"})
slide = sorted(set(re.findall(r"CrossPointSettings::(SLIDE_SWITCH_\w+)", hidden)))

program = f"""
#include <BoardConfig.h>
#include <cassert>
#include <cstdio>
#include <cstring>
enum class StrId {{ {", ".join(names)} }};
struct SettingInfo {{ StrId nameId; }};
struct CrossPointSettings {{
  enum {{ {", ".join(slide) or "SLIDE_SWITCH_NONE"} }};
  {has_power_key}
}};
struct {{
  bool present() const {{ return true; }}
  bool hasColorTemperature() const {{ return true; }}
}} Frontlight;
struct {{ bool isAvailable() const {{ return true; }} }} halTiltSensor, halClock;
bool slideSwitchOwnsLight() {{ return false; }}
bool slideSwitchOwns(int) {{ return false; }}
{hidden}
int main(int, char** argv) {{
  const bool expected = std::strcmp(argv[1], "1") == 0;
  assert(CrossPointSettings::hasPowerKey() == expected);
  for (StrId id : {{StrId::STR_SHORT_PWR_BTN, StrId::STR_POWER_DOUBLE_CLICK, StrId::STR_PWR_BTN_FOOTNOTE_BACK}}) {{
    assert(isHiddenOnDevice(SettingInfo{{id}}) == !expected);
  }}
  assert(!isHiddenOnDevice(SettingInfo{{StrId::STR_LANGUAGE}}));
}}
"""

# A GPIO power key, a PMIC key reached through held buttons (Paper Mono), and none.
DEVICES = {
    "X4": True, "X3": True, "X4PRO": True, "EEGO_A4": True, "M5PAPER": True, "LILYGO": True,
    "MURPHY": True, "ONEPAGE": True, "PAPERMONO": True,
    "DYADINK": False,  # the lid wakes it; Sleep is in the quick panel
    "PAPERS3": False,  # its one button reaches only the power latch
}

with tempfile.TemporaryDirectory() as directory:
    source = Path(directory) / "power_key.cpp"
    source.write_text(program)
    for device, has_key in DEVICES.items():
        binary = Path(directory) / device
        subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", f"-DFREEINK_DEVICE_{device}=1",
                        "-I", str(ROOT / "freeink-sdk/libs/hardware/XteinkDetect/test/host/stubs"),
                        "-I", str(ROOT / "freeink-sdk/libs/hardware/BoardConfig/include"),
                        str(source), "-o", str(binary)], check=True)
        subprocess.run([str(binary), "1" if has_key else "0"], check=True)
print("Power key settings checks passed")
