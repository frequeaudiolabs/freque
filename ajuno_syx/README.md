# ajuno_syx/ — AJ6's own sounds

AJ6 has **32 places**. Until a file takes one, a place is **INIT** (named `AJ 01` .. `AJ 32`).

## Putting a sound in

1. In the emulator, make the sound on an AJ6 track, then use the sound's menu to write a `.syx` (one sound a file).
2. Put the file in this folder (`ajuno_syx/`). The name of the file is the name of the sound on the unit
   (capitals, 10 characters: `ACIDBASS.syx` → `ACIDBASS`).
3. Build as usual. The sounds fill the places in the order of the file names; the rest stay INIT.

To keep an order, name the files `01_ACIDBASS.syx`, `02_PAD.syx`: the digits at the start of a name only order the files,
they are not in the sound's name.

A file may hold many sounds (frames back to back); they are named by the first seven characters of the file name and their
number in it (`MYBANK 02`).

## The frame

38 bytes: `F0 7D 41 4A 36 <32 values> F7`.

- `7D` is the educational ID, `41 4A 36` is "AJ6".
- `<32 values>`: the track's slots in the order of `AJ_X` in `firmware/src/eng_ajuno.c`:
  RANGE, SAW, PULSE, SUB WV, SUB LVL, NOISE, PWM, PWM RATE, DCO ENV AMT, DCO ENV POL, PORTA,
  HPF, CUTOFF, RES, VCF ENV AMT, VCF ENV POL, KEY FLW, LFO RATE, DELAY, >DCO, >VCF,
  T1, L1, T2, L2, T3, L3, T4, VCA LVL, VCA mode, CHORUS, CHO RATE.

The enumerated slots: RANGE 0..3 = 4', 8', 16', 32'; SAW 0 OFF, 1..5 = S1..S5; PULSE 0 OFF, 1..3 = P1..P3;
SUB WV 0..5 = 1..6; SUB LVL, NOISE 0..3; ENV POL 0 NORM, 1 INV, 2 D-NORM, 3 DYN; HPF 0 OFF, 1..3;
VCA 0 ENV, 1 GATE, 2 ENV-D, 3 GATE-D; CHORUS 0 OFF, 1 ON. The others 0..127.

A frame of another length (such as the older 46-byte AJ6 frame) or with a value above 127 is skipped and counted in the
build log.

## groups.txt

`max: 32` is the number of places. More places cost about 90 bytes each (120 at most). The environment variable `AJ_MAX`
overrides it.

## Factory sounds

Do not put the factory sounds of any instrument in this folder if the repository is public: they are the makers'.
