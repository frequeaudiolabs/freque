<p align="center">
  <img src="docs/logo/freque-logo.jpg" alt="Freque Audio Labs" width="520">
</p>

<p align="center"><b>FREQUE: a live groovebox firmware for the M-VAVE FM-1</b><br>
club kicks, basses and synths from the unit's own sound engines, songs you can save, EQ for the room</p>

<p align="center">
  <a href="LICENSING.md"><img src="https://img.shields.io/badge/license-GPL--3.0--only-blue.svg" alt="License: GPL-3.0-only"></a>
  <img src="https://img.shields.io/badge/hardware-M--VAVE%20FM--1-555" alt="Hardware: M-VAVE FM-1">
  <img src="https://img.shields.io/badge/version-0.1-orange" alt="Version 0.1">
</p>

## What it is

FREQUE is firmware for the M-VAVE FM-1 that turns it into a one-box backing band for a guitarist: club-style kick,
bass and synth parts played by the FM-1's own sound engines (no samples to load), a set of songs saved on the unit,
and an EQ you can set to the speakers of the room. The sound goes out of the headphone jack, to a mixer.

It is made by [Freque Audio Labs](https://github.com/frequeaudiolabs), for its own use first, and shared free
(GPL-3.0-only). It is a fork of **Skiff 2.7** by illuminus5 (<https://github.com/illuminus5/skiff>), the six-track
groovebox firmware, which is a fork of **Felucca** by Hügelton Instruments (<https://github.com/hugelton/Felucca>).
This is version 0.1: it works on the maker's FM-1, and it is young.

## What is different from Skiff 2.7

- **AJ6**, a new six-voice synth engine in the style of the Alpha Juno: saw and pulse oscillators with the Juno's
  sub, noise and high-pass, multi-stage envelopes, a chorus. Its waveforms follow June-21
  (<https://github.com/mikerodd/june-21>, GPL-3.0), checked against a Csound reference. Your own AJ6 sounds go in
  `ajuno_syx/` (see its README) and are built in.
- **SMP-DRM**, a sampled-drum engine with DRUM's lane mixer and sequence page, and **SMP-SYN**, the old SAMPLE
  engine under a new name.
- **LOFI KIT**, the built-in sample set: sixteen drum one-shots synthesised by `tools/make_lofi_kit.py` (no
  recordings), in an SP-1200-like 12-bit, 26 kHz sound; HOLD and BITS on the SAMPLE engines. It replaces the
  built-in piano, flute and sax. Swap in your own `.wav` files in `assets/lofi-kit/` (up to 16, 1.2 s each).
- **GRAIN and PHYS are out** of the build by default (`FELUCCA_GRAIN`, `FELUCCA_PHYS` in `firmware/src/core.h`); a
  track that used one is silent.
- Its own name, version, startup screen and ABOUT screen. The credits to Skiff, Felucca and the others stay.

The controls and the features the two share are described in Skiff's own README, kept as
[UPSTREAM_README.md](UPSTREAM_README.md), and in [DESIGN.md](DESIGN.md).

## Install on an FM-1

Installing replaces the firmware of your unit. You do it at your own risk; keep the official package, so you can go
back.

1. Get a package: `freque-X.Y.fwsc` from the repository's **Releases** page. (A build of the latest commit is
   `felucca.fwsc`: **Actions › build-dev**, the latest green run, **Artifacts › freque-build**.)
2. Save the unit's contents first (the browser emulator, below, can read them from the unit to a file).
3. With the unit connected by USB: `python3 tools/fm1_install.py PACKAGE.fwsc`. Python 3.8 or later is enough.
4. To go back to the official firmware, give the installer the official M-VAVE file (V15 or V16, which you download
   yourself; here it is called `FM-1.fwsc`): `python3 tools/fm1_install.py FM-1.fwsc`.

Inside, a package's product name begins with `FM-1_` (a release is `FM-1_7XY`, a build of the latest commit
`FM-1_700`): the unit checks it, and `tools/build.py` sets it.

## Try it in a browser

**Actions › build-emu › Artifacts › freque-emu**: unzip it, then in the folder above `freque-emu`,
`python3 -m http.server 8790` and open <http://localhost:8790/freque-emu/emu/>. It runs the same code as the unit.

## Build

Every commit is built by GitHub Actions (`build-dev` for the firmware, `build-emu` for the emulator). A release is made
by hand: **Actions › release › Run workflow**, with the version (one digit each, `0.1`); it builds `freque-0.1.fwsc`
and puts it on a GitHub release `v0.1`. To build on
your own computer you need the JieLi toolchain and SDK: see [BUILDING.md](BUILDING.md). The host tests
(`tests/run_tests.sh`) need only a C compiler and Python with Pillow. Two of them (UI and EDITOR) are known to fail,
and are not fixed yet.

## Licence and credits

FREQUE is GPL-3.0-only ([LICENSE](LICENSE), [LICENSING.md](LICENSING.md)), like Skiff and Felucca. **The Freque Audio
Labs logo and name are not under the GPL**: see [assets/logo/LICENSE.txt](assets/logo/LICENSE.txt). If you share a
modified firmware, take them out first.

Credits: Skiff by illuminus5; Felucca by Leo Kuroshita and Hügelton Instruments; June-21 by mikerodd; and the
others listed in LICENSING.md and on the unit (HOME held › ABOUT, then PRESETS scrolls on into CREDITS).

M-VAVE and FM-1 are trademarks of their respective owners. FREQUE is independent firmware: it is not affiliated
with, endorsed by or supported by them, by illuminus5 or by Hügelton Instruments.

## 日本語の説明

FREQUE(フリーク)は、M-VAVE FM-1 用の自作ファームウェアです。ギターのバッキング用に、クラブ系のキック・ベース・シンセを
FM-1 の内蔵音源だけで鳴らし、曲を保存し、会場のスピーカーに合わせて EQ を調整できる、ライブ用の1台を目指しています。
音はヘッドフォン端子からミキサーへ出します。Skiff 2.7(illuminus5)のフォークで、Skiff は Felucca(Hügelton Instruments)の
フォークです。GPL-3.0-only で公開していますが、**ロゴと名前は GPL の対象外**です(`assets/logo/LICENSE.txt`)。

書き込みは自己責任です。公式ファームに戻す方法は上の Install にあります。
