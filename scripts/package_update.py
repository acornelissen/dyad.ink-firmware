"""Create the Rev A browser bundle and signed OTA descriptor for a stable release."""
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile
import zipfile

TARGET = b"dyadink-rev-a-v1"


def descriptor(version, app):
    if not re.fullmatch(r"(0|[1-9][0-9]{0,4})(\.(0|[1-9][0-9]{0,4})){2}", version):
        raise ValueError("expected a stable version")
    parts = list(map(int, version.split(".")))
    if max(parts) > 65535 or not 14 <= len(app) <= 0x640000:
        raise ValueError("version or app out of bounds")
    if app[0] != 0xe9 or app[12:14] != b"\x09\x00" or b"CROSSPOINT-BOARD-V1:dyadink;" not in app:
        raise ValueError("expected a dyad.ink ESP32-S3 image")
    return struct.pack(">16sHHHI32s", TARGET, *parts, len(app), hashlib.sha256(app).digest())


def sign(header, private, public):
    # The private key is only ever passed on stdin, never written to the workspace.
    with tempfile.TemporaryDirectory() as temp:
        path = Path(temp)
        (path / "header").write_bytes(header)
        (path / "public.der").write_bytes(public)
        signature = subprocess.check_output(
            ["openssl", "dgst", "-sha256", "-sign", "/dev/stdin", "header"], input=private, cwd=path)
        (path / "signature").write_bytes(signature)
        subprocess.run(["openssl", "dgst", "-sha256", "-keyform", "DER", "-verify", "public.der",
                        "-signature", "signature", "header"], check=True, cwd=path)
        return header + signature


def browser_bundle(output, version, app, factory):
    if factory[0x10000:] != app or factory[:1] != b"\xe9" or factory[0x8000:0x8002] != b"\xaa\x50":
        raise ValueError("unexpected factory layout or mismatched app")
    # Skip the NVS gap. Never send a merged image to the browser.
    parts = []
    with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED) as archive:
        for offset, end, name in [(0, 0x8000, "bootloader.bin"), (0x8000, 0x8c00, "partitions.bin"),
                                  (0xe000, 0x10000, "boot_app0.bin"), (0x10000, len(factory), "firmware.bin")]:
            data = factory[offset:end]
            archive.writestr(name, data)
            parts.append(dict(file=name, offset=offset, size=len(data), sha256=hashlib.sha256(data).hexdigest()))
        archive.writestr("release.json", json.dumps(dict(version=version, target="dyadink-rev-a", parts=parts)))


if __name__ == "__main__":
    private = os.environ.pop("DYADINK_SIGNING_KEY").encode()
    tag = sys.argv[1]
    if not tag.startswith("v"):
        raise ValueError("expected vX.Y.Z")
    version = tag[1:]
    folder = Path("dist")
    app = (folder / f"dyadink-{version}.bin").read_bytes()
    header = descriptor(version, app)
    public = bytes(int(x, 16) for x in re.findall(r"0x[0-9a-f]{2}", Path("src/dyadink/UpdateKey.h").read_text()))
    if public not in app or version.encode() + b"\0" not in app:
        raise ValueError("app missing the release public key or version")
    browser_bundle(folder / f"dyadink-{version}-web.zip", version, app, (folder / "firmware.factory.bin").read_bytes())
    (folder / "rev-a.ota").write_bytes(sign(header, private, public))
