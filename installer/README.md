# [Install dyad.ink Rev A](https://install.dyad.ink/)

The [Pages workflow](../.github/workflows/installer.yml) follows the latest stable
GitHub release. It checks the signed app against the SD binary and the USB
bundle, pins the three boot files separately, then tests the installer.
Review any bootloader, partition table or initial slot changes before changing
the hashes in [build.py](build.py).

From the repository root, with the release assets downloaded to `build/assets`:

```sh
mise exec -- python -m installer.build build/assets v0.3.0
mise x node@22 -- node --test installer/test.mjs
mise exec -- python -m http.server 8853 --bind 127.0.0.1 -d build/installer
```

Open [the local installer](http://127.0.0.1:8853/). Tests use a simulated
serial port. The browser loads a local [esptool-js bundle](public/licences.txt)
and checks each file against the HTTPS manifest. The reader's ESP32-S3 ID
cannot tell Rev A and Rev B apart. Confirm the physical revision before flashing.
