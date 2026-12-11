"""dyad.ink FW-07: build the RISC-V ULP clock (ulp/) and embed it in the app.

Two pioarduino gaps, both for a RISC-V ULP on an Xtensa chip (ESP32-S3) in an
Arduino build with custom_sdkconfig:

1. Its ULP builder (builder/frameworks/ulp.py) puts the Xtensa toolchain on
   the PATH, not toolchain-riscv32-esp, so CMake cannot find the compiler.
2. That builder runs only in the core-rebuild pass (framework espidf). The app
   is linked in a nested Arduino pass that neither builds nor embeds ulp/, and
   whose include set lacks the RISC-V ULP headers.

So in the core-rebuild pass this only fixes the PATH. In the app pass it runs
the same CMake ULP project that builder runs (ESP-IDF components/ulp/cmake),
embeds ulp_main.bin with IDF's data_file_embed_asm.cmake, and adds the header
path and the symbol linker script (ulp_main.ld, which defines ulp_<symbol>). It
also compiles the shared band code (ulp/clock_band.c) into the app.
"""

import os
import re
import subprocess
from pathlib import Path

Import("env")  # noqa: F821  (SCons)

platform = env.PioPlatform()  # noqa: F821
riscv = platform.get_package_dir("toolchain-riscv32-esp")
if not riscv:
    raise SystemExit("dyadink: toolchain-riscv32-esp is not installed; it builds the RISC-V ULP clock (ulp/)")
env.PrependENVPath("PATH", os.path.join(riscv, "bin"))  # noqa: F821

project = Path(env.subst("$PROJECT_DIR"))  # noqa: F821
if "espidf" in env.subst("$PIOFRAMEWORK") or not (project / "ulp").is_dir():  # noqa: F821
    Return()  # noqa: F821  core-rebuild pass: pioarduino's ULP builder takes it from here

idf = Path(platform.get_package_dir("framework-espidf"))
cmake = Path(platform.get_package_dir("tool-cmake")) / "bin" / "cmake"
ninja_dir = platform.get_package_dir("tool-ninja")
board = env.BoardConfig()  # noqa: F821
mcu = board.get("build.mcu", "esp32s3")
libs = Path(platform.get_package_dir("framework-arduinoespressif32-libs")) / mcu
memory_type = board.get("build.arduino.memory_type", "qio_qspi")
sdkconfig_h = libs / memory_type / "include" / "sdkconfig.h"
if "CONFIG_ULP_COPROC_TYPE_RISCV=y" not in (libs / "sdkconfig").read_text(encoding="utf-8").splitlines():
    # A fresh install still holds the stock core (FSM ULP): this pass rebuilds
    # it and links the app in a nested pass, which runs this script again.
    print("dyadink: core not rebuilt for the RISC-V ULP yet; ULP build deferred to the app pass")
    Return()  # noqa: F821
build = Path(env.subst("$BUILD_DIR")) / "ulp_main"  # noqa: F821
build.mkdir(parents=True, exist_ok=True)
if ninja_dir:
    env.PrependENVPath("PATH", ninja_dir)  # noqa: F821

# IDFULPProject reads the config through sdkconfig.cmake, which the rebuilt
# package does not ship: derive it from the package's sdkconfig.
sdkconfig_cmake = build / "sdkconfig.cmake"
lines = []
for line in (libs / "sdkconfig").read_text(encoding="utf-8").splitlines():
    match = re.match(r"^(CONFIG_[A-Za-z0-9_]+)=(.*)$", line)
    if match:
        lines.append('set(%s "%s")' % (match.group(1), match.group(2).strip('"')))
text = "\n".join(lines) + "\n"
if not sdkconfig_cmake.is_file() or sdkconfig_cmake.read_text(encoding="utf-8") != text:
    sdkconfig_cmake.write_text(text, encoding="utf-8")

components = idf / "components"
includes = [
    sdkconfig_h.parent,
    components / "soc" / mcu / "include",
    components / "soc" / mcu / "register",
    components / "soc" / "include",
    components / "esp_common" / "include",
    components / "hal" / mcu / "include",
    components / "hal" / "include",
    components / "hal" / "platform_port" / "include",
    components / "esp_hw_support" / "include",
    components / "esp_rom" / "include",
    components / "esp_rom" / mcu / "include",
    components / "log" / "include",
    components / "ulp" / "ulp_riscv" / "include",
    components / "ulp" / "ulp_common" / "include",
]
sources = sorted(str(p) for p in (project / "ulp").iterdir() if p.suffix in (".c", ".S"))


def run(cmd):
    result = subprocess.run([str(c) for c in cmd], env=env["ENV"], capture_output=True, text=True)  # noqa: F821
    if result.returncode != 0:
        print(result.stdout)
        print(result.stderr)
        raise SystemExit("dyadink: ULP build failed: " + " ".join(str(c) for c in cmd[:3]))


run([
    cmake,
    "-DCMAKE_GENERATOR=Ninja",
    "-DCMAKE_TOOLCHAIN_FILE=" + str(components / "ulp" / "cmake" / "toolchain-ulp-riscv.cmake"),
    "-DULP_S_SOURCES=" + ";".join(sources),
    "-DULP_APP_NAME=ulp_main",
    "-DCOMPONENT_DIR=" + str(project / "ulp"),
    "-DCOMPONENT_INCLUDES=" + ";".join(str(i) for i in includes),
    "-DIDF_TARGET=" + mcu,
    "-DIDF_PATH=" + str(idf),
    "-DSDKCONFIG_HEADER=" + str(sdkconfig_h),
    "-DSDKCONFIG_CMAKE=" + str(sdkconfig_cmake),
    "-DPYTHON=" + env.subst("$PYTHONEXE"),  # noqa: F821
    "-DADD_PICOLIBC_SPECS=OFF",
    "-DCMAKE_MODULE_PATH=" + str(components / "ulp" / "cmake"),
    "-B", build,
    components / "ulp" / "cmake",
])
run([cmake, "--build", build, "--target", "build"])

# dip-q1f.23: the ULP's stack grows down from the top of its reserve into what
# the image leaves. Its deepest call (__start, main, the pet's pose and a walk)
# takes 260 bytes, read from every function's frame along the call graph (no
# recursion, no indirect calls, no interrupts); nothing checks it at run time,
# so refuse an image that leaves less than that and a 20-byte margin.
STACK_BYTES = 280
reserve = int(re.search(r"#define CONFIG_ULP_COPROC_RESERVE_MEM (\d+)", sdkconfig_h.read_text()).group(1))
sizes = subprocess.run(
    ["riscv32-esp-elf-size", "-A", str(build / "ulp_main.elf")], env=env["ENV"], capture_output=True, text=True  # noqa: F821
).stdout
image_end = max(
    int(fields[2]) + int(fields[1])
    for fields in (line.split() for line in sizes.splitlines())
    if len(fields) == 3 and fields[0] in (".text", ".rodata", ".data", ".bss")
)
if reserve - image_end < STACK_BYTES:
    raise SystemExit(
        "dyadink: the ULP image ends at %d of %d bytes, leaving %d for its stack; it needs %d"
        % (image_end, reserve, reserve - image_end, STACK_BYTES)
    )
# GCC turns plain fill and copy loops into calls to newlib's mem* functions,
# which cost the ULP up to 168 bytes each; ulp/clock_band.c shows how to stop it.
symbols = subprocess.run(
    ["riscv32-esp-elf-nm", str(build / "ulp_main.elf")], env=env["ENV"], capture_output=True, text=True, check=True  # noqa: F821
).stdout
pulled = sorted({f[-1] for f in (l.split() for l in symbols.splitlines()) if f and f[-1] in ("memset", "memcpy", "memmove")})
if pulled:
    raise SystemExit("dyadink: the ULP image links newlib's %s; keep loops from becoming calls" % ", ".join(pulled))
print("dyadink: ULP image %d of %d bytes, %d left for its stack" % (image_end, reserve, reserve - image_end))
embedded = build / "ulp_main.bin.S"
run([
    cmake, "-DDATA_FILE=" + str(build / "ulp_main.bin"), "-DSOURCE_FILE=" + str(embedded), "-DFILE_TYPE=BINARY",
    "-P", idf / "tools" / "cmake" / "scripts" / "data_file_embed_asm.cmake",
])

env.Append(CPPPATH=[str(build), str(components / "ulp" / "ulp_riscv" / "include")])  # noqa: F821
env.Append(LINKFLAGS=["-T", str(build / "ulp_main.ld")])  # noqa: F821
env.BuildSources(str(build / "obj"), str(build), src_filter="+<ulp_main.bin.S>")  # noqa: F821
# The main core draws the same band while awake: compile the shared band code
# (ulp/clock_band.c) and the cover pet (ulp/pet.c) into the app too.
env.Append(CPPPATH=[str(project / "ulp")])  # noqa: F821
env.BuildSources(str(build / "band"), str(project / "ulp"), src_filter="+<clock_band.c> +<pet.c>")  # noqa: F821


# A stale core or linker script can link the app's RTC slow data inside the
# ULP's reserve, where the app then overwrites the running program; on
# 2026-11-07 local builds did, while CI refused to link (docs/dyadink-ulp-build.md).
# So check the linked image: RTC slow memory starts at 0x50000000, and the
# ULP owns its first `reserve` bytes.
RTC_SLOW_START, RTC_SLOW_END = 0x50000000, 0x50002000


def rtc_slow_intruders(section_table, reserve_bytes):
    """Sections from `objdump -h` that lie in RTC slow memory below the reserve's end."""
    found = []
    for fields in (line.split() for line in section_table.splitlines()):
        if len(fields) < 4 or not fields[0].isdigit():
            continue
        name, size, vma = fields[1], int(fields[2], 16), int(fields[3], 16)
        if size and RTC_SLOW_START <= vma < RTC_SLOW_END and vma < RTC_SLOW_START + reserve_bytes:
            found.append("%s at 0x%08x" % (name, vma))
    return found


def check_rtc_slow(target, source, env):  # noqa: ARG001 (SCons action signature)
    objdump = re.sub(r"g(cc|\+\+)$", "objdump", env.subst("$CC"))
    table = subprocess.run([objdump, "-h", str(target[0])], env=env["ENV"], capture_output=True, text=True, check=True)
    intruders = rtc_slow_intruders(table.stdout, reserve)
    if intruders:
        print(
            "dyadink: %s inside the ULP's %d-byte RTC slow reserve (0x%08x..0x%08x): a stale core or linker"
            " script; rebuild the core (docs/dyadink-ulp-build.md)"
            % (", ".join(intruders), reserve, RTC_SLOW_START, RTC_SLOW_START + reserve)
        )
        return 1
    print("dyadink: no app data inside the ULP's RTC slow reserve")
    return 0


# On the size check and the upload as well as the link: a build-cache hit
# retrieves firmware.elf without linking, so a link action alone would skip it.
rtc_slow_check = env.VerboseAction(check_rtc_slow, "Checking RTC slow memory against the ULP reserve")  # noqa: F821
env.AddPostAction("$BUILD_DIR/${PROGNAME}.elf", rtc_slow_check)  # noqa: F821
for alias in ("checkprogsize", "upload"):
    env.AddPreAction(alias, env.VerboseAction(  # noqa: F821
        lambda target, source, env: check_rtc_slow([env.subst("$BUILD_DIR/${PROGNAME}.elf")], source, env),
        "Checking RTC slow memory against the ULP reserve"))
