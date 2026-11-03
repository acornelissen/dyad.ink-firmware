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
- **Size.** `ulp_main.bin` is 3956 bytes against
  `CONFIG_ULP_COPROC_RESERVE_MEM=6144`. Its shared variables and the glyph
  atlas live in that reserve too. The app's own RTC variables go to RTC fast
  memory (`CONFIG_ESP32S3_RTCDATA_IN_FAST_MEM=y`).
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
`firmware.bin`.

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
