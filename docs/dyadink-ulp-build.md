# Building the dyad.ink env: core rebuild and RISC-V ULP

The `dyadink` env rebuilds the Arduino core (pioarduino's hybrid build, through
`custom_sdkconfig`) so that the RISC-V ULP is selected and RTC slow memory is
left to it. `ulp/` is the cover display clock (FW-07). `scripts/dyadink_ulp.py`
builds it and embeds it in the app. These notes are the traps found so far
(dip-7cg.20).

## How the build fits together

- **Two passes.** The core-rebuild pass (framework `espidf`) runs pioarduino's
  ULP builder; `dyadink_ulp.py` only puts `toolchain-riscv32-esp` on the PATH
  there. The app pass (framework `arduino`) neither builds nor embeds `ulp/`,
  so the script runs IDF's ULP CMake project itself, embeds `ulp_main.bin` and
  adds `ulp_main.ld`, which defines the `ulp_<symbol>` addresses.
- **Deferred on a fresh install.** Until the shared libs package has been
  rebuilt with `CONFIG_ULP_COPROC_TYPE_RISCV=y`, the script prints "core not
  rebuilt for the RISC-V ULP yet" and skips the ULP. The next pass picks it up.
- **Size.** RTC slow memory is 8192 bytes. ESP-IDF keeps 32 of them for its
  sleep sub-mode counts (`.rtc.force_slow`), so the reserve is at most
  `CONFIG_ULP_COPROC_RESERVE_MEM=8160`; the setting's own limit, 8176,
  overflows `rtc_slow_seg` by 16 bytes. The image (code, the glyph atlas and
  the shared variables, with the cover pet's page strip and poses,
  dip-q1f.23) ends at 7348 bytes, leaving 812 for the stack. The build
  prints the figure ("ULP image N of 8160 bytes"). Three things keep it
  small: the glyph atlas stores each distinct row once and each glyph as
  two-bit row codes (`scripts/gen_clock_atlas.py`); the ULP holds only the
  chosen pet's traits row, which the main core copies in with its poses, so
  a new pet costs it nothing; and `ulp/clock_band.c` stops GCC calling
  newlib's `memset`, 168 bytes, for its line fills (`scripts/dyadink_ulp.py`
  refuses an image that links `memset`, `memcpy` or `memmove`). The app's own
  RTC variables go to RTC fast memory (`CONFIG_ESP32S3_RTCDATA_IN_FAST_MEM=y`).
- **Stack.** The ULP's stack grows down from the top of the reserve into what
  the image leaves, and nothing checks it at run time: an overflow would
  corrupt the clock's variables first. `scripts/dyadink_ulp.py` refuses an
  image that leaves less than `STACK_BYTES` (280). The deepest call is 260
  bytes: `__start` 20, `main` 128, `pet_pose_with` 80, `walk_end` 32, with no
  recursion, indirect calls or interrupts. Re-measure after changing `ulp/` by
  reading the `addi sp,sp,-N` at the top of each function in
  `riscv32-esp-elf-objdump -d .pio/build/dyadink/ulp_main/ulp_main.elf`,
  along the deepest call chain.
- **Identity.** The firmware recognises a running ULP by an FNV-1a hash of
  `ulp_main.bin` (dip-7cg.34). Any change to `ulp/` makes the next boot after
  an update halt the old program and load the new one. No version to bump.

## Traps

### A stale core after a change to `custom_sdkconfig`

The hybrid build caches the rebuilt core in the shared package
`~/.platformio/packages/framework-arduinoespressif32-libs/esp32s3/`, keyed by
`sdkconfig.crosspoint` there. The SCons cache (`build_cache_dir = .cache`) keys
`memory.ld` without `sdkconfig.h`. Either can hand back a core or linker script
built under another sdkconfig.

The usual sign is a link failure such as `rtc_slow_seg overflowed by 1748
bytes`, with `ld/memory.ld` aliasing `rtc_data_location` to `rtc_slow_seg`. A
build that "succeeds" can also be hiding it, because a cache hit only retrieves
`firmware.bin`. Worse, a stale `memory.ld` can link cleanly into a broken
image: on 2026-11-07 local builds kept a 6144-byte reserve after it went up,
and placed ESP-IDF's `.rtc.force_slow` at `0x50001800`, inside the ULP's
7876-byte image, while CI (a clean core) refused to link. The build now
checks every link: `scripts/dyadink_ulp.py` fails it when any app section in
RTC slow memory starts below `0x50000000` plus the reserve, and otherwise
prints "no app data inside the ULP's RTC slow reserve".

To force a clean core:

1. Rename `esp32s3/sdkconfig.crosspoint` in the libs package (to `.bak`, say).
   Emptying `PLATFORMIO_BUILD_CACHE_DIR` alone was not enough.
2. Build `dyadink`. The first build after a core rebuild can fail with
   `No module named SCons.Tool.FortranCommon`. A plain retry links.

Any plain Arduino build on this machine (a bring-up probe, another S3
project) reinstalls the shared libs and brings this back.

### Building `dyadink` and another S3 env locally

The hybrid build writes its core into the shared `esp32s3` libs package, so
building `dyadink` and another S3 env (an X4 Pro, say) in turn swaps the core
each time, slowly, with the trap above in reach. Build `dyadink` locally and
leave the other S3 boards to CI. `mise run build:all` builds `default` (C3) and
`dyadink`, which do not share the package.

The same holds for two worktrees whose `dyadink` envs differ in
`custom_sdkconfig` or `board_build.arduino.memory_type` (an experiment with
another cache size or flash mode, say): each build swaps the shared core under
the other. Build them one at a time, and rebuild `main` afterwards so its core
is back before you flash it.

### Upstream S3 envs that rebuild the core

An upstream S3 env that rebuilds the core (sticky) would meet `ulp/` with the
FSM ULP and fail. None is in this fork's CI, and the fork is not upstreamed, so
this is left as it is.

## CI

- Every run rebuilds the core. The hybrid build keys on `sdkconfig.defaults` in
  the project, which a fresh checkout lacks, and the SCons cache lives in the
  project, which CI does not cache. So the stale-core trap is local only, and a
  `dyadink` build takes about 25 minutes.
- The build job frees runner disk space first: the core rebuild and the RISC-V
  toolchain ran the stock runner out of disk.
