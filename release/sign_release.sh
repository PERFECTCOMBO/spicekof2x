#!/bin/sh
# sign_release.sh <version> <d3d9.dll> <launcher.exe> <netplay 0|1> "<notes>" <private key .pem> [output folder]
#
# Makes the files to attach to a GitHub release:
#   spicekof2x_d3d9.dll, spicekof2x_launcher.exe   the two files the updater installs
#   update2.txt   the manifest (version, sizes, SHA-256 of both files)
#   update2.sig   ECDSA P-256 signature over update2.txt, 128 hex digits (r | s) - what launchers from v1.0.3 on require
#   update.txt    the old unsigned manifest, only so that v1.0.2 launchers can still find this release
# The private key stays where it is: it is read by openssl and never copied. Needs openssl and python3.
set -e
V="$1"; DLL="$2"; EXE="$3"; NP="$4"; NOTES="$5"; KEY="$6"; OUT="${7:-v$1}"
[ -f "$KEY" ] || { echo "private key not found: $KEY"; exit 1; }
mkdir -p "$OUT"
cp "$DLL" "$OUT/spicekof2x_d3d9.dll"; cp "$EXE" "$OUT/spicekof2x_launcher.exe"
HD=$(sha256sum "$OUT/spicekof2x_d3d9.dll" | cut -d' ' -f1); HL=$(sha256sum "$OUT/spicekof2x_launcher.exe" | cut -d' ' -f1)
SD=$(wc -c < "$OUT/spicekof2x_d3d9.dll" | tr -d ' '); SL=$(wc -c < "$OUT/spicekof2x_launcher.exe" | tr -d ' ')
printf 'format=2\nversion=%s\nnetplay=%s\nnotes=%s\nd3d9.size=%s\nd3d9.sha256=%s\nlauncher.size=%s\nlauncher.sha256=%s\n' "$V" "$NP" "$NOTES" "$SD" "$HD" "$SL" "$HL" > "$OUT/update2.txt"
openssl dgst -sha256 -sign "$KEY" -out "$OUT/.sig.der" "$OUT/update2.txt"
python3 - "$OUT/.sig.der" > "$OUT/update2.sig" <<'PY'
import sys
d = open(sys.argv[1], 'rb').read()
assert d[0] == 0x30
i = 2 if d[1] < 0x80 else 2 + (d[1] & 0x7f)
out = b''
for _ in range(2):
    assert d[i] == 0x02
    n = d[i + 1]; v = d[i + 2:i + 2 + n].lstrip(b'\x00'); i += 2 + n
    assert len(v) <= 32
    out += v.rjust(32, b'\x00')
sys.stdout.write(out.hex() + '\n')
PY
rm -f "$OUT/.sig.der"
# check our own work with the public half of the key before anything is published
openssl ec -in "$KEY" -pubout -out "$OUT/.pub.pem" 2>/dev/null
python3 - "$OUT/update2.sig" > "$OUT/.sig2.der" <<'PY'
import sys
h = bytes.fromhex(open(sys.argv[1]).read().strip()); assert len(h) == 64
def i(b):
    b = b.lstrip(b'\x00') or b'\x00'
    if b[0] & 0x80: b = b'\x00' + b
    return b'\x02' + bytes([len(b)]) + b
body = i(h[:32]) + i(h[32:])
sys.stdout.buffer.write(b'\x30' + bytes([len(body)]) + body)
PY
openssl dgst -sha256 -verify "$OUT/.pub.pem" -signature "$OUT/.sig2.der" "$OUT/update2.txt" >/dev/null || { echo "SIGNATURE DID NOT VERIFY"; exit 1; }
rm -f "$OUT/.pub.pem" "$OUT/.sig2.der"
printf 'version=%s\nnetplay=%s\nnotes=%s\nd3d9=%s\nlauncher=%s\n' "$V" "$NP" "$NOTES" "$HD" "$HL" > "$OUT/update.txt"
echo "signed release files in $OUT:"; ls -la "$OUT"; echo; cat "$OUT/update2.txt"; echo "signature: $(cut -c1-24 "$OUT/update2.sig")..."
