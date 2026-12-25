// Run with node --test installer/test.mjs. Never opens a real port.
import {test} from 'node:test';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {readFileSync} from 'node:fs';
import {flash, getRelease, InstallError, prepare, validateRelease} from './public/flash.js';
import {ESPLoader} from './public/esptool-0.8.0.js';

const sha = bytes => createHash('sha256').update(bytes).digest('hex');
const files = {
  'bootloader.bin': new Uint8Array(0x8000),
  'partitions.bin': new Uint8Array(3072),
  'boot_app0.bin': new Uint8Array(8192),
  'firmware.bin': new Uint8Array(256),
};
for (const image of [files['bootloader.bin'], files['firmware.bin']]) {
  image[0] = 0xe9;
  image[12] = 9;
}
files['firmware.bin'].set(new TextEncoder().encode('CROSSPOINT-BOARD-V1:dyadink;'), 100);
const addresses = [0, 0x8000, 0xe000, 0x10000];
const release = {
  target: 'dyadink-rev-a',
  version: '0.3.0',
  parts: Object.entries(files).map(([file, data], i) => ({
    file, offset: addresses[i], size: data.length, sha256: sha(data),
  })),
};

function server(t, overrides = {}) {
  const assets = {...files, 'release.json': JSON.stringify(release), ...overrides};
  t.mock.method(globalThis, 'fetch', async (path, options) => {
    assert.equal(options.mode, 'same-origin');
    assert.equal(options.redirect, 'error');
    assert.ok(Object.hasOwn(assets, path));
    return new Response(assets[path]);
  });
}

test('bundled esptool is the pinned upstream module with the expected loader API', () => {
  const url = new URL('./public/esptool-0.8.0.js', import.meta.url);
  assert.equal(sha(readFileSync(url)), '63ad69922748e250fda9b1949609a96179c5bf6ede150988cfd5e6c3230bb852');
  for (const method of ['detectChip', 'getSecurityInfo', 'runStub', 'detectFlashSize', 'readFlash', 'writeFlash', 'after']) {
    assert.equal(typeof ESPLoader.prototype[method], 'function');
  }
});

test('refuses wrong revisions, non-stable versions, extra files and writes outside the fixed layout', () => {
  const [boot, table, ota, app] = release.parts;
  for (const change of [
    {target: 'dyadink-rev-b'}, {version: 'v0.3.0rc'}, {parts: []}, {parts: [...release.parts, app]},
    {parts: [boot, boot, ota, app]}, {parts: [boot, {...table, offset: 0x9000}, ota, app]},
    {parts: [boot, table, {...ota, size: 8193}, app]}, {parts: [boot, table, ota, {...app, size: 0x640001}]},
    {parts: [boot, table, ota, {...app, file: '../firmware.bin'}]},
  ]) assert.throws(() => validateRelease({...release, ...change}), InstallError);
});

test('rejects corrupt or truncated downloads in every slot', async t => {
  server(t);
  for (let i = 0; i < 4; i++) {
    for (const change of [{sha256: 'a'.repeat(64)}, {size: release.parts[i].size - 1}, {size: release.parts[i].size + 1}]) {
      const copy = structuredClone(release);
      Object.assign(copy.parts[i], change);
      await assert.rejects(prepare(copy), InstallError);
    }
  }
});

test('rejects missing and conflicting board tags or the wrong ESP chip even if hashes match', async t => {
  const image = files['firmware.bin'].slice();
  server(t, {'firmware.bin': image});
  const copy = structuredClone(release);
  for (const [offset, value] of [[12, 5], [12, 9], [100, 0]]) {
    image[offset] = value;
    if (value === 9) image.set(new TextEncoder().encode('CROSSPOINT-BOARD-V1:other;'), 170);
    if (value === 0) image.fill(0, 100);
    copy.parts[3].sha256 = sha(image);
    await assert.rejects(prepare(copy), InstallError);
  }
});

function reader(t, table = files['partitions.bin']) {
  return {
    detectChip() {},
    chip: {CHIP_NAME: 'ESP32-S3', postConnect() {}},
    getSecurityInfo: () => ({parsedFlags: {SECURE_BOOT_EN: false}, flashCryptCnt: 0}),
    runStub() { this.IS_STUB = true; },
    detectFlashSize: () => '16MB',
    readFlash(address, length) {
      assert.deepEqual([address, length], [0x8000, 3072]);
      return table;
    },
    writeFlash: t.mock.fn(),
  };
}

test('refuses incompatible chips, locked devices, different layouts and unknown flash before writes', async t => {
  server(t);
  const images = await prepare(release);
  for (const change of [
    {chip: {CHIP_NAME: 'ESP32-C3'}}, {secureDownloadMode: true}, {runStub() {}},
    {detectFlashSize: () => '8MB'}, {detectFlashSize: () => undefined},
    {getSecurityInfo: () => ({parsedFlags: {SECURE_BOOT_EN: true}, flashCryptCnt: 0})},
    {getSecurityInfo: () => ({parsedFlags: {SECURE_BOOT_EN: false}, flashCryptCnt: 1})},
    {readFlash: () => new Uint8Array(3072).fill(1)}, {readFlash: () => new Uint8Array()},
  ]) {
    const loader = {...reader(t), ...change};
    await assert.rejects(flash(loader, images), InstallError);
    assert.equal(loader.writeFlash.mock.callCount(), 0);
  }
});

test('blank and matching readers get only the four verified regions with no mass erase', async t => {
  server(t);
  const manifest = await getRelease();
  manifest.parts.reverse();
  for (const table of [undefined, new Uint8Array(3072).fill(255)]) {
    const loader = reader(t, table);
    await flash(loader, await prepare(manifest));
    assert.equal(loader.writeFlash.mock.callCount(), 1);
    const [options] = loader.writeFlash.mock.calls[0].arguments;
    assert.equal(options.eraseAll, false);
    assert.equal(options.flashSize, 'keep');
    assert.deepEqual(options.fileArray.map(i => i.address), addresses);
    assert.deepEqual(options.fileArray.map(i => i.data), Object.values(files));
  }
});

test('requires Rev A confirmation, handles picker cancellation and prevents duplicate installs', async t => {
  server(t);
  const elements = {
    '#confirm': {}, '#install': {disabled: true}, '#controls': {hidden: true},
    '#status': {classList: {toggle() {}}}, '#help': {}, '#progress': {hidden: true, removeAttribute() {}},
  };
  const port = {getInfo: () => ({usbVendorId: 0x303a, usbProductId: 0x1001})};
  const requestPort = t.mock.fn(async () => port);
  requestPort.mock.mockImplementationOnce(async () => { throw new DOMException('Cancelled', 'NotFoundError'); });
  globalThis.window = Object.assign(new EventTarget(), {isSecureContext: true});
  globalThis.document = {querySelector: id => elements[id]};
  Object.defineProperty(navigator, 'serial', {configurable: true, value: {requestPort}});
  t.after(() => {
    delete navigator.serial;
    delete globalThis.document;
    delete globalThis.window;
  });

  const device = reader(t);
  const proto = ESPLoader.prototype;
  t.mock.method(proto, 'detectChip', function () { this.chip = device.chip; });
  for (const key of ['getSecurityInfo', 'runStub', 'detectFlashSize', 'readFlash']) {
    t.mock.method(proto, key, device[key]);
  }
  const write = t.mock.method(proto, 'writeFlash', async options => options.reportProgress(3, 1, 1));
  const restart = t.mock.method(proto, 'after', async () => {});
  await import('./public/install.js');
  const button = elements['#install'];
  const checkbox = elements['#confirm'];
  assert.equal(elements['#controls'].hidden, false);
  await button.onclick();
  assert.equal(requestPort.mock.callCount(), 0);
  checkbox.checked = true;
  checkbox.onchange();
  await button.onclick();
  assert.equal(write.mock.callCount(), 0);
  assert.match(elements['#status'].textContent, /No port/);
  assert.equal(button.disabled, true);
  checkbox.checked = true;
  checkbox.onchange();
  await Promise.all([button.onclick(), button.onclick()]);
  assert.equal(requestPort.mock.callCount(), 2);
  assert.deepEqual(requestPort.mock.calls[1].arguments[0].filters, [port.getInfo()]);
  assert.equal(write.mock.callCount(), 1);
  assert.equal(restart.mock.callCount(), 1);
  assert.match(elements['#status'].textContent, /installed and verified/);
});

test('the published payload passes the browser checks and contains the Rev A partitions', async t => {
  const load = file => readFileSync(new URL('../build/installer/' + file, import.meta.url));
  t.mock.method(globalThis, 'fetch', async file => new Response(load(file)));
  const images = await prepare(await getRelease());
  const table = new DataView(images[1].data.buffer);
  const expected = [[0x9000, 0x5000], [0xe000, 0x2000], [0x10000, 0x640000],
                    [0x650000, 0x640000], [0xc90000, 0x360000], [0xff0000, 0x10000]];
  for (const [i, [address, size]] of expected.entries()) {
    assert.equal(table.getUint16(i * 32, true), 0x50aa);
    assert.equal(table.getUint32(i * 32 + 4, true), address);
    assert.equal(table.getUint32(i * 32 + 8, true), size);
  }
  assert.equal(new DataView(images[2].data.buffer).getUint32(0, true), 1);
});
