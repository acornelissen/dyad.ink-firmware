"""Stage only a signed stable Rev A app and the approved boot files for Pages."""
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
from zipfile import ZipFile

from scripts.package_update import descriptor

# A bootloader or layout change needs explicit review, independent of app signing.
BOOT_FILES = {
    "bootloader.bin": "e44c5475d2ee8298a586e5c48d3e6176d6647770f4adf5c99921a969e2c0be81",
    "partitions.bin": "bd0f7954aca2ef7d925ee21aaa1f3dc8822d1d6ce5cbbd26a135e5886bfff6ce",
    "boot_app0.bin": "f94c5d786a7a8fab06ac5d10e33bf37711a6697636dc037559ea19cc410a17f0",
}


def stage(source, tag):
    if not re.fullmatch(r"v[0-9]{1,5}\.[0-9]{1,5}\.[0-9]{1,5}", tag):
        raise ValueError("expected a stable release")
    version = tag[1:]
    app = (source / f"dyadink-{version}.bin").read_bytes()
    header = descriptor(version, app)
    feed = (source / "rev-a.ota").read_bytes()
    if not feed.startswith(header) or not 0 < len(feed) - len(header) <= 72:
        raise ValueError("wrong OTA descriptor")
    key = Path("src/dyadink/UpdateKey.h").read_text()
    public = bytes(int(x, 16) for x in re.findall(r"0x[0-9a-f]{2}", key))
    build = Path("build")
    build.mkdir(exist_ok=True)
    (build / "release.der").write_bytes(public)
    (build / "signature.der").write_bytes(feed[len(header):])
    subprocess.run(["openssl", "dgst", "-sha256", "-keyform", "DER", "-verify", "build/release.der",
                    "-signature", "build/signature.der"], input=header, check=True)
    with ZipFile(source / f"dyadink-{version}-web.zip") as archive:
        files = {*BOOT_FILES, "firmware.bin", "release.json"}
        if sorted(archive.namelist()) != sorted(files) or sum(i.file_size for i in archive.infolist()) > 0x650000:
            raise ValueError("unexpected installer contents")
        manifest = json.loads(archive.read("release.json"))
        if manifest["version"] != version or manifest["target"] != "dyadink-rev-a":
            raise ValueError("wrong browser release")
        if archive.read("firmware.bin") != app:
            raise ValueError("browser and signed update differ")
        for name, expected in BOOT_FILES.items():
            if hashlib.sha256(archive.read(name)).hexdigest() != expected:
                raise ValueError(f"review changed boot file: {name}")
        dest = build / "installer"
        if dest.exists():
            shutil.rmtree(dest)
        shutil.copytree("installer/public", dest)
        for name in files:
            (dest / name).write_bytes(archive.read(name))


if __name__ == "__main__":
    stage(Path(sys.argv[1]), sys.argv[2])
