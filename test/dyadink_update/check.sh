#!/bin/sh
# Run after building dyadink-release. Supply a release directory to also verify its live signature.
set -eu
tls="${PLATFORMIO_CORE_DIR:-$HOME/.platformio}/packages/framework-espidf/components/mbedtls/mbedtls"
out=build/update-check
mkdir -p "$out"
cmake -S "$tls" -B "$out/tls" -DENABLE_PROGRAMS=OFF -DENABLE_TESTING=OFF
cmake --build "$out/tls" --target mbedcrypto -j4
c++ -std=c++17 -Isrc -I"$tls/include" test/dyadink_update/verify.cpp "$out/tls/library/libmbedcrypto.a" -o "$out/verify"
c++ -std=c++17 -DFREEINK_DYADINK_REV_B=1 -Isrc -I"$tls/include" test/dyadink_update/verify.cpp "$out/tls/library/libmbedcrypto.a" -o "$out/verify-b"
python3 - "$out" "$@" <<'PY'
from scripts.package_update import *
out = Path(sys.argv[1])
version = re.search(r"\[dyadink\]\s+version = ([\d.]+)", Path("platformio.ini").read_text())[1]
build = Path(".pio/build/dyadink-release")
app = (build / "firmware.bin").read_bytes()
public = bytes(int(x,16) for x in re.findall(r"0x[0-9a-f]{2}", Path("src/dyadink/UpdateKey.h").read_text()))
assert public in app and version.encode() + b"\0" in app
browser_bundle(out / "web.zip", version, app, (build / "firmware.factory.bin").read_bytes())
private = subprocess.check_output(["openssl","genpkey","-algorithm","EC","-pkeyopt","ec_paramgen_curve:P-256"])
key = subprocess.check_output(["openssl","pkey","-pubout","-outform","DER"], input=private)
(out/"key").write_bytes(key)
header = descriptor(version, app)
(out/"good").write_bytes(sign(header,private,key))
(out/"wrong").write_bytes(sign(header.replace(b"rev-a",b"rev-b"),private,key))
subprocess.run([out/"verify",out/"key",out/"good",build/"firmware.bin",version,out/"wrong"],check=True)
# Rev B takes the descriptor Rev A refuses, and refuses Rev A's.
subprocess.run([out/"verify-b",out/"key",out/"wrong",build/"firmware.bin",version,out/"good"],check=True)
if len(sys.argv)>2:
    prod = Path(sys.argv[2])
    (out/"key").write_bytes(public)
    subprocess.run([out/"verify",out/"key",prod/"rev-a.ota",prod/f"dyadink-{version}.bin",version,"production"],check=True)
print("Signed update checks passed")
PY
