// Rev A only. Offsets and write limits follow partitions.csv in dyad.ink-firmware.
// No URL or address in a release can extend the allowed set of writes.
const layout = [
  ['bootloader.bin', 0, 0x8000],
  ['partitions.bin', 0x8000, 0xc00],
  ['boot_app0.bin', 0xe000, 0x2000],
  ['firmware.bin', 0x10000, 0x640000],
];

export class InstallError extends Error {}

export function validateRelease(release) {
  const parts = release?.parts;
  if (release?.target !== 'dyadink-rev-a' || typeof release.version !== 'string' ||
      !/^\d{1,5}\.\d{1,5}\.\d{1,5}$/.test(release.version) ||
      !Array.isArray(parts) || parts.length !== layout.length) {
    throw new InstallError('No compatible Rev A release found.');
  }

  return layout.map(([file, offset, limit]) => {
    const part = parts.find(p => p?.file === file);
    if (!part || part.offset !== offset || !Number.isSafeInteger(part.size) ||
        (file !== 'firmware.bin' && part.size !== limit) ||
        part.size < 32 || part.size > limit || typeof part.sha256 !== 'string' ||
        !/^[a-f0-9]{64}$/.test(part.sha256)) {
      throw new InstallError('Unexpected firmware layout. Nothing was written.');
    }
    return part;
  });
}

async function download(file, limit) {
  const response = await fetch(file, {
    mode: 'same-origin', redirect: 'error', cache: 'no-store', signal: AbortSignal.timeout(90000),
  });
  if (!response.ok || !response.body) throw new InstallError('Download failed. Check your connection and try again.');
  const reader = response.body.getReader();
  const bytes = new Uint8Array(limit);
  let size = 0;
  while (true) {
    const {done, value} = await reader.read();
    if (done) return bytes.subarray(0, size);
    if (value.length > limit - size) {
      await reader.cancel();
      throw new InstallError('Unexpected download size. Nothing was written.');
    }
    bytes.set(value, size);
    size += value.length;
  }
}

export async function getRelease() {
  const release = JSON.parse(new TextDecoder().decode(await download('release.json', 4096)));
  validateRelease(release);
  return release;
}

export async function prepare(release) {
  return Promise.all(validateRelease(release).map(async part => {
    const data = await download(part.file, part.size);
    const digest = new Uint8Array(await crypto.subtle.digest('SHA-256', data));
    const hash = Array.from(digest, b => b.toString(16).padStart(2, '0')).join('');
    if (data.length !== part.size || hash !== part.sha256) {
      throw new InstallError('Firmware check failed. Reload the page and try again.');
    }
    if (part.file === 'bootloader.bin' || part.file === 'firmware.bin') {
      // ESP image header magic and little-endian chip ID.
      if (data[0] !== 0xe9 || data[12] !== 9 || data[13] !== 0) {
        throw new InstallError('Expected ESP32-S3 firmware. Nothing was written.');
      }
    }
    if (part.file === 'firmware.bin') {
      const tags = new TextDecoder('latin1').decode(data).match(/CROSSPOINT-BOARD-V1:[^;]{1,24};/g);
      if (!tags || !tags.every(tag => tag === 'CROSSPOINT-BOARD-V1:dyadink;')) {
        throw new InstallError('Expected dyad.ink Rev A firmware. Nothing was written.');
      }
    }
    return {address: part.offset, data};
  }));
}

export async function flash(loader, images, progress) {
  // Check the ROM before running esptool's temporary RAM stub.
  await loader.detectChip();
  if (loader.chip.CHIP_NAME !== 'ESP32-S3' || loader.secureDownloadMode) {
    throw new InstallError('Expected an unlocked ESP32-S3. Nothing was written.');
  }
  const security = await loader.getSecurityInfo();
  if (security.parsedFlags.SECURE_BOOT_EN !== false || security.flashCryptCnt !== 0) {
    throw new InstallError('This reader has protected flash or secure boot. Nothing was written.');
  }
  await loader.chip.postConnect(loader);
  await loader.runStub();
  if (!loader.IS_STUB || await loader.detectFlashSize() !== '16MB') {
    throw new InstallError('Expected 16 MB of flash. Nothing was written.');
  }
  // Refuse to overwrite devices with an incompatible partition layout.
  const table = images[1];
  const existing = await loader.readFlash(table.address, table.data.length);
  if (existing.length !== table.data.length ||
      !(existing.every(b => b === 0xff) || existing.every((b, i) => b === table.data[i]))) {
    throw new InstallError('Unexpected partition table. Nothing was written.');
  }
  await loader.writeFlash({
    fileArray: images, eraseAll: false, compress: true,
    flashMode: 'keep', flashFreq: 'keep', flashSize: 'keep',
    reportProgress: progress,
  });
}
