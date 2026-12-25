import {getRelease, prepare, flash, InstallError} from './flash.js';
import {ESPLoader, Transport, ESPRESSIF_VID, USB_JTAG_SERIAL_PID} from './esptool-0.8.0.js';

const confirm = document.querySelector('#confirm');
const install = document.querySelector('#install');
const controls = document.querySelector('#controls');
const status = document.querySelector('#status');
const progress = document.querySelector('#progress');
const help = document.querySelector('#help');

function show(text, error = false) {
  status.textContent = text;
  status.classList.toggle('error', error);
}

function warn(event) {
  event.preventDefault();
  event.returnValue = true;
}

async function run(release) {
  if (!confirm.checked || install.disabled) return;
  install.disabled = confirm.disabled = true;
  let transport;
  let loader;
  let writing = false;
  try {
    show('Select the reader’s USB serial port.');
    const port = await navigator.serial.requestPort({
      filters: [{usbVendorId: ESPRESSIF_VID, usbProductId: USB_JTAG_SERIAL_PID}],
    });
    show('Downloading and checking the firmware…');
    progress.hidden = false;
    progress.removeAttribute('value');
    const images = await prepare(release);
    show('Checking the reader. Keep the USB cable connected.');
    window.addEventListener('beforeunload', warn);
    transport = new Transport(port);
    loader = new ESPLoader({transport, baudrate: 115200});
    const total = images.reduce((sum, image) => sum + image.data.length, 0);
    await flash(loader, images, (index, written, size) => {
      if (!writing) {
        writing = true;
        show('Writing and checking firmware. Keep the USB cable connected.');
      }
      const previous = images.slice(0, index).reduce((sum, image) => sum + image.data.length, 0);
      progress.value = (previous + images[index].data.length * written / size) / total;
    });
    controls.hidden = true;
    try {
      await loader.after('hard_reset');
      show(`Firmware ${release.version} installed and verified. The reader should restart now.`);
    } catch {
      show('Firmware installed and verified. Press the pinhole reset to restart the reader.');
    }
  } catch (error) {
    if (error instanceof InstallError) {
      // A failed preflight can leave the reader in download mode. Never
      // reboot automatically after an interrupted write.
      if (loader) await loader.after('hard_reset').catch(() => {});
      show(error.message, true);
    } else if (error.name === 'NotFoundError' && progress.hidden) {
      show('No port selected. Nothing was written.');
    } else if (!transport) {
      show('Couldn’t prepare the installation. Check your connection and reload the page.', true);
    } else {
      help.open = true;
      show('USB installation failed. Put the reader in download mode and try again.', true);
    }
  } finally {
    window.removeEventListener('beforeunload', warn);
    if (transport) await transport.disconnect().catch(() => {});
    progress.hidden = true;
    confirm.checked = false;
    confirm.disabled = false;
  }
}

if (window.top !== window.self || !window.isSecureContext || !navigator.serial || !crypto.subtle) {
  show('For USB installation, open this page directly in Chrome or Edge on a computer over HTTPS.');
} else {
  show('Checking the latest release…');
  try {
    const release = await getRelease();
    confirm.checked = false;
    install.textContent = `Install ${release.version} over USB`;
    confirm.onchange = () => { install.disabled = !confirm.checked; };
    install.onclick = () => run(release);
    controls.hidden = false;
    show('');
  } catch {
    show('USB installation is unavailable. Reload the page or check the releases on GitHub.', true);
  }
}
