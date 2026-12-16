#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Freque Audio Labs (Skiff)
"""tests/jun6_fixture.syx: JUNO-106 patch frames of our own for tests/jun6_test.c (no factory sound): three patches,
one repeat of the first (a different patch byte), a single-parameter message and a frame of the wrong length."""
import sys
from pathlib import Path


def sw1(chorus, saw, pulse, rng):          # chorus: 0 off, 1 I, 2 II; rng: 4 = 4', 2 = 8', 1 = 16'
    return (64 if chorus == 1 else 0) | (32 if chorus == 0 else 0) | (16 if saw else 0) | (8 if pulse else 0) | rng


def sw2(hpf, gate, inv, man):
    return ((3 - hpf) << 3) | (gate << 2) | (inv << 1) | man


def frame(prog, vals, fn=0x30):
    return bytes([0xF0, 0x41, fn, 0, prog]) + bytes(vals) + bytes([0xF7])


#        rate dly dco pwm nse cut res env lfo key lvl  A   D   S   R  sub
A = [30, 0, 0, 0, 0, 90, 20, 0, 0, 64, 100, 0, 60, 127, 30, 0, sw1(0, 1, 0, 2), sw2(0, 0, 0, 1)]
B = [30, 0, 0, 60, 0, 50, 60, 70, 0, 40, 100, 0, 70, 30, 30, 0, sw1(1, 0, 1, 1), sw2(0, 0, 0, 1)]
C = [60, 30, 30, 90, 20, 70, 10, 30, 20, 64, 90, 40, 80, 100, 60, 0, sw1(2, 1, 1, 4), sw2(1, 0, 0, 0)]
out = frame(0, A) + frame(1, B) + frame(9, C) + frame(5, A) + bytes([0xF0, 0x41, 0x32, 0, 5, 64, 0xF7]) + bytes([0xF0, 0x41, 0x30, 0, 0, 1, 2, 0xF7])
Path(sys.argv[1] if len(sys.argv) > 1 else "tests/jun6_fixture.syx").write_bytes(out)
