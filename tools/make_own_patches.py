#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Freque Audio Labs
"""FREQUE's own sounds for PRO5 and JUN6, written from the engines' parameters (no one else's patches):

  tools/make_own_patches.py [--check]

writes pro5_syx/FREQUE_pro5_sounds.syx (24 sounds, Sequential's wire format, ID 0x32, program dumps of group 9: the
group pro5_syx/groups.txt keeps) and jun6_syx/FREQUE_jun6_sounds.syx (24 JUNO-106 patch frames, patch bytes 0..23:
J6 A11 .. J6 A38), for tools/gen_pro5_bank.py and tools/gen_jun6_bank.py. The numbers are a first, rough pass by ear
of the parameters: made to be replaced by sounds made on the unit (the emulator's sound-to-.syx button saves them).
--check reads the two files back through the generators' own decoders and compares.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))

# ------------------------------------------------------------------ PRO5
def p5_enum():
    """the raw byte index of every P5_ name, from firmware/src/pro5_patch.c (so this never drifts from the engine)"""
    src = (ROOT / "firmware/src/pro5_patch.c").read_text()
    body = src[src.index("enum {"):src.index("};", src.index("enum {"))]
    idx, cur = {}, 0
    for tok in body[len("enum {"):].replace("\n", " ").split(","):
        tok = tok.strip()
        if not tok:
            continue
        m = re.match(r"(P5_[A-Z0-9_]+)\s*(?:=\s*(\d+))?$", tok)
        if not m:
            continue
        if m.group(2):
            cur = int(m.group(2))
        idx[m.group(1)] = cur
        cur += 1
    return idx


P5 = p5_enum()
RAW = 133


def p5_init():
    r = bytearray(RAW)
    r[P5["P5_FREQ_A"]] = r[P5["P5_FREQ_B"]] = 24
    r[P5["P5_SAW_A"]] = r[P5["P5_KEY_B"]] = 1
    r[P5["P5_PW_A"]] = r[P5["P5_PW_B"]] = 64
    r[P5["P5_LEVEL_A"]] = r[P5["P5_CUTOFF"]] = 127
    r[P5["P5_FILTER_REV"]] = 1
    r[P5["P5_DECAY_FILTER"]] = r[P5["P5_DECAY_AMP"]] = 60
    r[P5["P5_SUSTAIN_FILTER"]] = r[P5["P5_SUSTAIN_AMP"]] = 127
    r[P5["P5_RELEASE_FILTER"]] = r[P5["P5_RELEASE_AMP"]] = 35
    r[P5["P5_RELEASE_ON"]] = 1
    r[P5["P5_UNISON_COUNT"]] = 5
    return r


def p5_patch(name, **kv):
    r = p5_init()
    for k, v in kv.items():
        r[P5["P5_" + k.upper()]] = v
    nm = name.encode("ascii")[:20].ljust(20, b" ")
    r[P5["P5_NAME"]:P5["P5_NAME"] + 20] = nm
    return bytes(r)


def p5_frame(raw, group, program):
    f = bytearray([0xF0, 1, 0x32, 2, group, program])
    for pos in range(0, RAW, 7):
        chunk = raw[pos:pos + 7]
        f.append(sum((b >> 7) << j for j, b in enumerate(chunk)))
        f.extend(b & 127 for b in chunk)
    f.append(0xF7)
    return bytes(f)


# name, then the values that differ from the INIT sound (the engine's panel names; every envelope value is a time or
# a level 0..127; the switches 0 or 1; FREQ in half semitones from -12)
PRO5_SOUNDS = [
    ("SUB BASS", dict(freq_a=0, freq_b=0, saw_a=0, pulse_a=1, tri_b=1, level_a=120, level_b=100, cutoff=38,
                      resonance=20, key_filter=1, env_filter=30, decay_filter=55, sustain_filter=20,
                      release_filter=30, decay_amp=70, sustain_amp=110, release_amp=25)),
    ("SAW BASS", dict(freq_a=0, freq_b=0, saw_b=1, fine_b=6, level_a=115, level_b=100, cutoff=35, resonance=30,
                      key_filter=1, env_filter=60, decay_filter=55, sustain_filter=10, release_filter=30,
                      decay_amp=80, sustain_amp=120, release_amp=25)),
    ("PLUCK BASS", dict(freq_a=0, freq_b=0, pulse_b=1, pw_b=50, level_a=115, level_b=80, cutoff=26, resonance=45,
                        key_filter=1, env_filter=90, decay_filter=45, sustain_filter=0, release_filter=25,
                        decay_amp=55, sustain_amp=0, release_amp=20)),
    ("SQUELCH", dict(freq_a=0, level_a=125, cutoff=22, resonance=100, filter_rev=0, env_filter=95, decay_filter=40,
                     sustain_filter=0, release_filter=30, decay_amp=90, sustain_amp=115, release_amp=20)),
    ("FAT UNISON", dict(unison=1, unison_count=4, unison_detune=4, retrigger=2, saw_b=1, fine_b=4, level_a=115,
                        level_b=115, cutoff=70, resonance=30, key_filter=2, filter_rev=0, env_filter=55,
                        attack_filter=10, decay_filter=85, sustain_filter=50, release_filter=60, decay_amp=90,
                        sustain_amp=120, release_amp=55)),
    ("SOFT LEAD", dict(tri_b=1, level_a=120, level_b=70, cutoff=70, resonance=10, key_filter=2, env_filter=25,
                       decay_filter=70, sustain_filter=60, release_filter=40, attack_amp=5, decay_amp=80,
                       sustain_amp=115, release_amp=35)),
    ("SYNC SWEEP", dict(sync=1, freq_a=50, poly_env=55, poly_freq=1, level_a=120, cutoff=75, resonance=20,
                        key_filter=2, env_filter=30, decay_filter=70, sustain_filter=25, release_filter=45,
                        decay_amp=90, sustain_amp=110, release_amp=40)),
    ("PULSE LEAD", dict(saw_a=0, pulse_a=1, pw_a=45, pulse_b=1, pw_b=85, fine_b=5, level_a=110, level_b=90,
                        cutoff=85, resonance=10, key_filter=2, env_filter=25, decay_filter=75, sustain_filter=60,
                        release_filter=40, decay_amp=85, sustain_amp=115, release_amp=35)),
    ("WARM PAD", dict(saw_b=1, fine_b=12, level_a=100, level_b=95, cutoff=55, resonance=5, key_filter=1,
                      env_filter=15, attack_filter=70, decay_filter=90, sustain_filter=85, release_filter=85,
                      attack_amp=75, decay_amp=90, sustain_amp=120, release_amp=85)),
    ("GLASS PAD", dict(saw_a=0, pulse_a=1, pw_a=30, tri_b=1, freq_b=48, fine_b=10, level_a=100, level_b=90,
                       cutoff=80, resonance=25, key_filter=2, env_filter=40, attack_filter=60, decay_filter=95,
                       sustain_filter=70, release_filter=90, attack_amp=65, decay_amp=100, sustain_amp=120,
                       release_amp=95)),
    ("STRING PAD", dict(saw_b=1, fine_b=20, level_a=105, level_b=100, cutoff=65, key_filter=1, filter_rev=0,
                        env_filter=20, attack_filter=80, decay_filter=100, sustain_filter=95, release_filter=90,
                        attack_amp=70, decay_amp=100, sustain_amp=122, release_amp=90)),
    ("VOWEL PAD", dict(saw_a=0, pulse_a=1, pw_a=20, pulse_b=1, pw_b=100, level_a=105, level_b=95, cutoff=45,
                       resonance=65, key_filter=1, env_filter=30, attack_filter=60, decay_filter=95,
                       sustain_filter=60, release_filter=80, attack_amp=55, decay_amp=100, sustain_amp=115,
                       release_amp=85)),
    ("SAW BRASS", dict(saw_b=1, fine_b=8, level_a=110, level_b=110, cutoff=35, resonance=10, key_filter=1,
                       env_filter=75, attack_filter=45, decay_filter=70, sustain_filter=55, release_filter=45,
                       attack_amp=25, decay_amp=80, sustain_amp=118, release_amp=40)),
    ("BRASS STAB", dict(saw_b=1, fine_b=8, level_a=110, level_b=110, cutoff=30, resonance=15, key_filter=1,
                        env_filter=95, decay_filter=50, sustain_filter=10, release_filter=30, decay_amp=60,
                        sustain_amp=95, release_amp=25)),
    ("EP KEYS", dict(saw_a=0, pulse_a=1, pw_a=70, tri_b=1, freq_b=72, level_a=110, level_b=35, cutoff=62,
                     resonance=10, key_filter=2, env_filter=45, decay_filter=60, sustain_filter=10,
                     release_filter=45, decay_amp=85, sustain_amp=30, release_amp=55)),
    ("ORGAN", dict(saw_a=0, pulse_a=1, pulse_b=1, freq_b=48, level_a=95, level_b=70, cutoff=127, key_filter=0,
                   env_filter=0, decay_amp=0, sustain_amp=127, release_amp=10)),
    ("FUNK CLAV", dict(saw_a=0, pulse_a=1, pw_a=22, level_a=115, cutoff=48, resonance=25, key_filter=2,
                       env_filter=75, decay_filter=40, sustain_filter=0, release_filter=20, decay_amp=55,
                       sustain_amp=0, release_amp=20)),
    ("BELL", dict(saw_a=0, pulse_a=1, tri_b=1, freq_b=70, level_a=100, level_b=0, poly_b=60, poly_freq=1,
                  cutoff=100, resonance=10, key_filter=2, env_filter=20, decay_filter=90, sustain_filter=0,
                  release_filter=90, decay_amp=100, sustain_amp=0, release_amp=95)),
    ("MALLET", dict(saw_a=0, pulse_a=1, tri_b=1, freq_b=48, level_a=70, level_b=100, cutoff=70, resonance=5,
                    key_filter=2, env_filter=50, decay_filter=55, sustain_filter=0, release_filter=40,
                    decay_amp=70, sustain_amp=0, release_amp=40)),
    ("WIND", dict(saw_a=0, level_a=0, noise=105, cutoff=60, resonance=55, key_filter=0, env_filter=40,
                  attack_filter=90, decay_filter=100, sustain_filter=75, release_filter=90, attack_amp=85,
                  decay_amp=100, sustain_amp=110, release_amp=95)),
    ("RISER", dict(saw_b=1, fine_b=15, noise=40, level_a=100, level_b=90, cutoff=15, resonance=70, key_filter=0,
                   env_filter=115, attack_filter=110, decay_filter=100, sustain_filter=127, release_filter=70,
                   attack_amp=90, decay_amp=100, sustain_amp=122, release_amp=80)),
    ("LASER ZAP", dict(sync=1, freq_a=60, level_a=120, poly_env=100, poly_freq=1, cutoff=100, key_filter=0,
                       env_filter=10, decay_filter=30, sustain_filter=0, release_filter=30, decay_amp=50,
                       sustain_amp=0, release_amp=30)),
    ("WOBBLE", dict(freq_a=0, freq_b=0, saw_b=1, fine_b=7, level_a=115, level_b=95, cutoff=38, resonance=60,
                    key_filter=1, filter_rev=0, env_filter=20, lfo_tri=1, lfo_rate=70, lfo_initial=75,
                    wheel_filter=1, decay_filter=70, sustain_filter=80, decay_amp=90, sustain_amp=120,
                    release_amp=30)),
    ("SLOW SWEEP", dict(saw_b=1, fine_b=10, level_a=105, level_b=100, cutoff=30, resonance=75, key_filter=1,
                        filter_rev=0, env_filter=70, attack_filter=100, decay_filter=110, sustain_filter=70,
                        release_filter=85, attack_amp=60, decay_amp=100, sustain_amp=120, release_amp=90)),
]

# ------------------------------------------------------------------ JUN6
J6_DEF = dict(rate=40, delay=0, lfo=0, pwm=64, noise=0, cut=80, res=10, env=60, vlfo=0, kybd=64, level=100,
              atk=0, dec=60, sus=90, rel=30, sub=0, chor=2, saw=1, pulse=0, rng=8, hpf=0, gate=0, inv=0, man=1)
RANGE = {4: 4, 8: 2, 16: 1}           # the instrument's range switch: 4' 8' 16'


def j6_values(**kv):
    d = dict(J6_DEF)
    d.update(kv)
    sw1 = (64 if d["chor"] == 1 else 0) | (32 if d["chor"] == 0 else 0) | (16 if d["saw"] else 0) | \
          (8 if d["pulse"] else 0) | RANGE[d["rng"]]
    sw2 = ((3 - d["hpf"]) << 3) | (d["gate"] << 2) | (d["inv"] << 1) | d["man"]
    v = [d["rate"], d["delay"], d["lfo"], d["pwm"], d["noise"], d["cut"], d["res"], d["env"], d["vlfo"],
         d["kybd"], d["level"], d["atk"], d["dec"], d["sus"], d["rel"], d["sub"], sw1, sw2]
    assert len(v) == 18 and all(0 <= x < 128 for x in v), v
    return bytes(v)


def j6_frame(i, vals):
    return bytes([0xF0, 0x41, 0x30, 0, i]) + vals + bytes([0xF7])


# (what it is, the values that differ from the defaults above); the patch byte is the order: A11, A12 ...
JUN6_SOUNDS = [
    ("sub bass", dict(pulse=1, saw=0, rng=16, sub=90, cut=30, env=40, dec=45, sus=40, rel=20, chor=0, kybd=40,
                      level=127)),
    ("saw bass", dict(rng=16, sub=50, cut=40, res=25, env=70, dec=50, sus=25, rel=20, chor=0)),
    ("pluck bass", dict(pulse=1, rng=16, cut=30, res=40, env=90, dec=40, sus=0, rel=15, chor=0, level=127)),
    ("squelch bass", dict(rng=16, cut=18, res=105, env=100, dec=35, sus=0, rel=15, chor=0, level=127)),
    ("soft lead", dict(pulse=1, lfo=12, rate=45, delay=60, cut=72, res=18, env=30, dec=70, sus=100, chor=1)),
    ("pwm lead", dict(pulse=1, saw=0, man=0, pwm=80, rate=28, cut=88, res=15, env=25, dec=70, sus=105)),
    ("saw lead", dict(cut=100, res=30, env=20, sus=110, sub=30)),
    ("square lead", dict(pulse=1, saw=0, pwm=64, cut=92, res=10, env=15, sus=110, rel=25, chor=1)),
    ("warm pad", dict(pulse=1, man=0, pwm=70, rate=20, cut=55, res=5, env=25, atk=80, dec=90, sus=100, rel=80)),
    ("strings", dict(sub=20, cut=65, res=0, env=20, atk=70, dec=80, sus=110, rel=70, chor=1, hpf=1)),
    ("pwm pad", dict(pulse=1, saw=0, man=0, pwm=90, rate=15, cut=70, res=15, env=20, atk=75, dec=90, sus=105,
                     rel=75)),
    ("glass pad", dict(pulse=1, saw=0, rng=4, cut=82, res=40, env=40, atk=60, dec=95, sus=90, rel=85, chor=1,
                       hpf=2)),
    ("choir pad", dict(noise=15, cut=42, res=55, env=15, atk=60, dec=90, sus=100, rel=75, sub=25)),
    ("brass", dict(cut=40, res=18, env=85, atk=25, dec=70, sus=80, rel=30, chor=1)),
    ("brass stab", dict(cut=35, res=25, env=100, dec=50, sus=10, rel=20, chor=1, level=127)),
    ("brass swell", dict(cut=30, res=20, env=90, atk=60, dec=80, sus=90, rel=40, chor=1)),
    ("electric piano", dict(pulse=1, saw=0, pwm=40, cut=58, env=50, dec=60, sus=15, rel=40, chor=1, sub=15)),
    ("clav", dict(pulse=1, saw=0, pwm=20, cut=60, res=22, env=70, dec=35, sus=0, rel=15, chor=0, hpf=2,
                  level=127)),
    ("organ", dict(pulse=1, sub=70, cut=115, res=0, env=0, gate=1, dec=0, sus=127, rel=5, chor=1, hpf=1)),
    ("bell", dict(pulse=1, saw=0, rng=4, cut=100, res=35, env=45, dec=80, sus=0, rel=70)),
    ("wind", dict(saw=0, noise=127, cut=60, res=70, env=20, vlfo=40, rate=25, atk=70, dec=100, sus=100, rel=70,
                  level=127)),
    ("sweep", dict(cut=25, res=60, env=100, atk=70, dec=100, sus=80, rel=60)),
    ("wobble bass", dict(rng=16, cut=35, res=55, vlfo=90, rate=60, env=20, sus=110, chor=0)),
    ("drone", dict(pulse=1, rng=16, sub=100, cut=25, res=20, env=10, atk=50, sus=120, rel=60)),
]


def build():
    p5 = b"".join(p5_frame(p5_patch(n, **kv), 9, i) for i, (n, kv) in enumerate(PRO5_SOUNDS))
    j6 = b"".join(j6_frame(i, j6_values(**kv)) for i, (_, kv) in enumerate(JUN6_SOUNDS))
    return p5, j6


def check(p5, j6):
    import gen_pro5_bank as g5
    import gen_jun6_bank as g6
    fr5 = g5.frames(p5)
    assert len(fr5) == len(PRO5_SOUNDS)
    for fr, (n, kv) in zip(fr5, PRO5_SOUNDS):
        raw = g5.decode(fr)
        assert raw is not None and raw[:RAW] == p5_patch(n, **kv), n
        assert fr[3] == 2 and fr[4] == 9
    names = {g5.clean_name(g5.decode(fr), k) for k, fr in enumerate(fr5)}
    assert len(names) == len(PRO5_SOUNDS), "PRO5 names must be unique"
    fr6 = g6.frames(j6)
    assert len(fr6) == len(JUN6_SOUNDS)
    for fr, (n, kv) in zip(fr6, JUN6_SOUNDS):
        d = g6.decode(fr)
        assert d is not None and d[1] == j6_values(**kv), n
    assert len({fr for fr in fr6}) == len(fr6)
    print("make_own_patches: %d PRO5 sounds, %d JUN6 patches read back ok" % (len(fr5), len(fr6)))


def main():
    p5, j6 = build()
    if "--check" in sys.argv:
        check(p5, j6)
        return
    (ROOT / "pro5_syx" / "FREQUE_pro5_sounds.syx").write_bytes(p5)
    (ROOT / "jun6_syx" / "FREQUE_jun6_sounds.syx").write_bytes(j6)
    check(p5, j6)
    print("wrote pro5_syx/FREQUE_pro5_sounds.syx (%d bytes), jun6_syx/FREQUE_jun6_sounds.syx (%d bytes)" % (len(p5), len(j6)))


if __name__ == "__main__":
    main()
