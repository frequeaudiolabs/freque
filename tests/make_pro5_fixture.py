#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Writes tests/pro5_fixture.syx: three program dumps of ID 0x32 (133 bytes, command 2) and one edit-buffer dump of
# ID 0x31 (128 bytes, command 3), as src/pro5_patch.c p5_patch_encode makes them; two of the names repeat.
import sys

def init(name):
    r = bytearray(133)
    r[0] = r[1] = 24
    r[3] = 1; r[14] = 127; r[17] = 127; r[8] = r[9] = 64; r[20] = 1; r[44] = r[43] = 60; r[46] = r[47] = 127
    r[49] = r[48] = 35; r[50] = 1; r[53] = 5
    r[65:85] = name.ljust(20).encode()[:20]
    return r

def encode(raw, model, cmd, group=0, prog=0):
    size = len(raw)
    f = [0xF0, 1, model, cmd] + ([group, prog] if cmd == 2 else [])
    for pos in range(0, size, 7):
        chunk = raw[pos:pos + 7]
        f.append(sum((b >> 7) << j for j, b in enumerate(chunk)))
        f += [b & 127 for b in chunk]
    f.append(0xF7)
    return bytes(f)

a, b, c, d = init("Test One"), init("test two (soft)"), init("TEST ONE"), init("Short 128")
b[17] = 80; b[0] = b[1] = 36; c[17] = 100; c[1] = 26; d[17] = 60
out = encode(a, 0x32, 2, 0, 0) + encode(b, 0x32, 2, 0, 1) + encode(c, 0x32, 2, 0, 2) + encode(d[:128], 0x31, 3)
open(sys.argv[1] if len(sys.argv) > 1 else "tests/pro5_fixture.syx", "wb").write(out)
