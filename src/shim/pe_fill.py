#!/usr/bin/env python3
"""pe_fill.py <file>: give every section its full size in the file.

The linker stores only the first 512 bytes of .data and lets Windows supply the rest as zeros (about 6 MB of buffers).
A section that is tiny in the file and huge in memory is also how packed/encrypted programs look, and several virus
scanners flagged the DLL for it ("Crypt", "EPACK"). This writes the zeros into the file: same program, ordinary layout.
The file grows to about 6 MB; it still zips to the same size."""
import struct, sys
p = sys.argv[1]; d = bytearray(open(p, 'rb').read())
pe = struct.unpack_from('<I', d, 0x3c)[0]; n = struct.unpack_from('<H', d, pe + 6)[0]
opt = pe + 24; fa = struct.unpack_from('<I', d, opt + 36)[0]; so = opt + struct.unpack_from('<H', d, pe + 20)[0]
secs = [list(struct.unpack_from('<8sIIII', d, so + 40 * i)) for i in range(n)]      # name, vsize, va, rawsize, rawptr
order = sorted(range(n), key=lambda i: secs[i][4])
for k, i in enumerate(order):
    name, vs, va, rs, rp = secs[i]
    want = (vs + fa - 1) // fa * fa
    if rp == 0 or want <= rs: continue
    add = want - rs
    d[rp + rs:rp + rs] = bytes(add)
    secs[i][3] = want; struct.pack_into('<I', d, so + 40 * i + 16, want)
    for j in order[k + 1:]:
        secs[j][4] += add; struct.pack_into('<I', d, so + 40 * j + 20, secs[j][4])
    print('  %s: %d -> %d bytes in the file' % (name.rstrip(b"\0").decode(), rs, want))
init = sum(s[3] for s in secs if not s[0].startswith(b'.text'))
struct.pack_into('<I', d, opt + 8, init)                                             # SizeOfInitializedData
open(p, 'wb').write(d)
