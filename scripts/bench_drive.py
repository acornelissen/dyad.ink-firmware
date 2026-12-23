"""Drive the dyad.ink over its bench serial commands (DYADINK_BENCH builds).

dip-7cg.51: press keys, jump to screens and capture both panels from the
host, for UI audits and checking a change on the glass:

    mise run bench -- home tap DOWN wait 1500 spread /tmp/home.png

Opening the port can reboot the board; the driver waits until the firmware
answers before it sends anything. Keep a walk in one run: each run's open may
reset. Keep taps short (the default 80 ms): a long tap can cross the 500 ms
key repeat.

Steps, run in order:
  tap KEY [ms]        press and release (default 80 ms)
  hold KEY ms         press, hold, release
  chord K1 K2 ms      press both, hold, release both
  wait ms
  shot a|b|c PATH     save panel A, B or cover LCD as a PNG
  spread PATH         save A and B side by side, A on the left
  coverlayout N       set cover LCD layout (0 Cover+Clock, 1 Cover, 2 Custom,
                      3 Clock, 4 Book Info, 5 Highlight, 6 If Found,
                      7 Last Line, 8 Literary Clock, 9 Word)
  coverredraw         force the cover to redraw the current layout
  lastsleep           print why the board last slept (dip-7cg.53)
  cmd "TEXT"          send CMD:TEXT and print its answer (OTASTATE, LIGHTSLEEP, BOOTMARKS, LOGS)
  save                copy the card's reader state aside (dip-7cg.71)
  restore             put it back and restart: undoes a walk's side effects
  home                go to Home
  settings N          open settings section N (0 System, 1 Display, 2 Reader, 3 Controls, 4 Library, 5 Connectivity)
  restart             software restart (resumes the last book)
  reset               hard reset via RTS (can hang the USB link; prefer restart)
Keys: BACK (MENU), CONFIRM (SELECT), LEFT, RIGHT, UP, DOWN.
"""

import fcntl
import glob
import struct
import sys
import termios
import time

import serial
from PIL import Image

W, H = 800, 480  # SSD1677 4.26" framebuffer, 1 bpp, 1 = white
CW, CH = 336, 536  # Sharp LS032B7DD02 cover LCD, 1 bpp, 1 = white


class QuietSerial(serial.Serial):
    """Opens the USB-Serial-JTAG port without resetting the chip (dip-2hi.10).

    macOS raises DTR and RTS as the port opens; pyserial then clears DTR before
    RTS, and the moment between, RTS high with DTR low, is the chip-reset
    pattern. Clearing both lines in one ioctl skips it.
    """

    TIOCMBIC = 0x8004746B  # macOS <sys/ttycom.h>
    TIOCM_DTR, TIOCM_RTS = 0x002, 0x004

    def _update_dtr_state(self):
        fcntl.ioctl(self.fd, self.TIOCMBIC, struct.pack("I", self.TIOCM_DTR | self.TIOCM_RTS))

    def _update_rts_state(self):
        pass  # cleared with DTR above


def open_port():
    port = sorted(glob.glob("/dev/cu.usbmodem*"))[0]
    s = QuietSerial()
    s.port, s.baudrate, s.timeout = port, 115200, 0.5
    s.dtr = False
    s.rts = False
    s.open()
    # No hang-up on close: dropping DTR as the port closes can reset the board.
    attrs = termios.tcgetattr(s.fd)
    attrs[2] &= ~termios.HUPCL
    termios.tcsetattr(s.fd, termios.TCSANOW, attrs)
    settle(s)
    return s


def settle(s, limit=40.0):
    """Opening the port can reset the board: if it booted, wait until Home is up."""
    start, last, buf = time.time(), time.time(), b""
    while time.time() - start < limit:
        chunk = s.read(4096)
        if chunk:
            buf += chunk
            last = time.time()
        if b"Starting CrossPoint" in buf and b"Entering activity: " in buf.split(b"Starting CrossPoint")[-1]:
            time.sleep(3)
            s.reset_input_buffer()
            return
        if b"Starting CrossPoint" not in buf and time.time() - last >= 4:
            break  # no boot seen yet: probe below
    # Ready probe: the firmware answers bench commands once its loop runs.
    end = time.time() + 40
    while time.time() < end:
        s.reset_input_buffer()
        s.write(b"CMD:RELEASE ALL\n")
        got, t = b"", time.time() + 1.5
        while b"KEY_OK" not in got and time.time() < t:
            got += read_some(s)
        if b"KEY_OK" in got:
            if b"Starting CrossPoint" in got or b"Starting CrossPoint" in buf:
                time.sleep(3)
            return
        buf += got
    raise SystemExit("board did not answer the ready probe")


def read_some(s):
    """What has arrived, waiting only for the first byte.

    s.read(n) blocks until n bytes or the 0.5 s timeout: waiting for a 7-byte
    KEY_OK that way made every command take half a second, so the two presses
    of a chord landed outside the firmware's 200 ms chord window.
    """
    return s.read(max(1, s.in_waiting))


def send(s, line, expect=b"KEY_OK"):
    s.reset_input_buffer()
    s.write(line.encode() + b"\n")
    buf, end = b"", time.time() + 3
    while expect not in buf and b"KEY_ERR" not in buf and time.time() < end:
        buf += read_some(s)
    if expect not in buf:
        raise SystemExit(f"{line}: no {expect!r}: {buf[-200:]!r}")


def grab(s, panel):
    s.reset_input_buffer()
    if panel == "c":
        s.write(b"CMD:SCREENSHOT_C\n")
        marker = b"SCREENSHOT_C_START:"
    elif panel == "b":
        s.write(b"CMD:SCREENSHOT_B\n")
        marker = b"SCREENSHOT_START:"
    else:
        s.write(b"CMD:SCREENSHOT\n")
        marker = b"SCREENSHOT_START:"
    buf, end = b"", time.time() + 20
    while marker not in buf and time.time() < end:
        buf += s.read(4096)
    _, _, rest = buf.partition(marker)
    size_txt, _, data = rest.partition(b"\n")
    if panel == "c":
        size = int(size_txt.split()[0])
        while len(data) < size and time.time() < end:
            data += s.read(size - len(data))
        assert len(data) >= size == CW * CH // 8, (len(data), size)
        return Image.frombytes("1", (CW, CH), data[:size])
    size = int(size_txt)
    while len(data) < size and time.time() < end:
        data += s.read(size - len(data))
    assert len(data) >= size == W * H // 8, (len(data), size)
    return Image.frombytes("1", (W, H), data[:size]).rotate(-90, expand=True)


def shot(s, panel, path):
    grab(s, panel).save(path)
    print("saved", path)


def spread(s, path):
    a, b = grab(s, "a"), grab(s, "b")
    gap = 24
    img = Image.new("L", (a.width + gap + b.width, a.height), 150)
    img.paste(a.convert("L"), (0, 0))
    img.paste(b.convert("L"), (a.width + gap, 0))
    img.save(path)
    print("saved", path)


def main(argv):
    s = open_port()
    i = 0
    while i < len(argv):
        op = argv[i]
        if op == "tap":
            key = argv[i + 1]
            ms = int(argv[i + 2]) if i + 2 < len(argv) and argv[i + 2].isdigit() else 80
            i += 3 if i + 2 < len(argv) and argv[i + 2].isdigit() else 2
            send(s, f"CMD:TAP {key} {ms}")
            time.sleep(ms / 1000 + 0.15)
        elif op == "hold":
            key, ms = argv[i + 1], int(argv[i + 2])
            i += 3
            send(s, f"CMD:PRESS {key}")
            time.sleep(ms / 1000)
            send(s, f"CMD:RELEASE {key}")
            time.sleep(0.15)
        elif op == "chord":
            a, b, ms = argv[i + 1], argv[i + 2], int(argv[i + 3])
            i += 4
            send(s, f"CMD:PRESS {a}")
            send(s, f"CMD:PRESS {b}")
            time.sleep(ms / 1000)
            send(s, "CMD:RELEASE ALL")
            time.sleep(0.15)
        elif op == "wait":
            time.sleep(int(argv[i + 1]) / 1000)
            i += 2
        elif op == "shot":
            shot(s, argv[i + 1], argv[i + 2])
            i += 3
        elif op == "spread":
            spread(s, argv[i + 1])
            i += 2
        elif op == "lastsleep":
            s.reset_input_buffer()
            s.write(b"CMD:LASTSLEEP\n")
            buf, end = b"", time.time() + 3
            while b"KEY_OK" not in buf and time.time() < end:
                buf += read_some(s)
            line = next((l for l in buf.decode(errors="replace").splitlines() if l.startswith("LASTSLEEP:")), "")
            print(line or "no answer")
            i += 1
        elif op == "cmd":
            # Any bench command; prints the lines it answers with.
            s.reset_input_buffer()
            s.write(f"CMD:{argv[i + 1]}\n".encode())
            buf, end = b"", time.time() + 5
            while b"KEY_OK" not in buf and time.time() < end:
                buf += read_some(s)
            # Log lines ("[ms] ...") are noise, except inside LOGS' dump.
            in_logs = False
            for line in buf.decode(errors="replace").splitlines():
                in_logs = (in_logs or line == "LOGS_START") and line != "LOGS_END"
                if line and line != "KEY_OK" and (in_logs or not line.startswith("[")):
                    print(line)
            i += 2
        elif op in ("save", "restore"):
            # dip-7cg.71: the card's reader state aside before a walk, and
            # back after it (the board restarts on restore).
            s.reset_input_buffer()
            s.write(b"CMD:STATE " + op.upper().encode() + b"\n")
            buf, end = b"", time.time() + 10
            while b"KEY_OK" not in buf and time.time() < end:
                buf += read_some(s)
            print(next((l for l in buf.decode(errors="replace").splitlines() if l.startswith("STATE:")), "no answer"))
            if op == "restore":
                time.sleep(1)
                settle(s)
            i += 1
        elif op == "home":
            send(s, "CMD:HOME")
            time.sleep(3)
            i += 1
        elif op == "settings":
            send(s, f"CMD:SETTINGS {argv[i + 1]}")
            time.sleep(3)
            i += 2
        elif op == "coverlayout":
            send(s, f"CMD:COVER LAYOUT {argv[i + 1]}")
            time.sleep(3)
            i += 2
        elif op == "coverredraw":
            send(s, "CMD:COVER REDRAW")
            time.sleep(3)
            i += 1
        elif op == "restart":
            send(s, "CMD:RESTART")
            time.sleep(1)
            settle(s)
            i += 1
        elif op == "reset":
            s.rts = True
            time.sleep(0.1)
            s.rts = False
            time.sleep(1)
            settle(s)
            i += 1
        else:
            raise SystemExit(f"unknown step {op}")


if __name__ == "__main__":
    main(sys.argv[1:])
