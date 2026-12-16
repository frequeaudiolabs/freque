/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Engine table (order = PRESETS browsing order and the engine numbers of the editor protocol), the
 * the parts' sounds at power-on. */
/* Skiff: the parts' shared engine memory (eng_mem, after the engines): each engine's per-part state lives in its
 * part's area, never in arrays of its own for all the parts */
static void *eng_part(const track_t *t);
#include "dsp.c"
#include "eng_analog.c"
#include "eng_phase.c"
#include "eng_lofi.c"
#include "eng_sample.c"
#include "eng_formant.c"
#include "eng_trio.c"
#include "eng_wheel.c"
#if FELUCCA_GRAIN
#include "eng_grain.c"
#endif
#if FELUCCA_PHYS
#include "eng_phys.c"           /* PHYS: DaisySP physical models (phys_dsp.c, MIT); (Skiff fork) off: FELUCCA_PHYS=1 builds it */
#endif
#include "eng_drum.c"           /* DRUM: the 8-lane kit (drum_voice.c) */
#include "eng_drumx.c"          /* (Skiff) DRUM-X: JIANT FM's drum engine (drumx_voice.c, GPL-3.0-only) */
#include "eng_noise.c"
#include "eng_pro5.c"           /* (Skiff) PRO5: the five-voice analog synth of Melodee, on three voices */
#if FELUCCA_JUN6
#include "eng_jun6.c"           /* (Skiff) JUN6: a six-voice analog synth, engine 13 (SLICE's number) */
#endif
#include "eng_ajuno.c"          /* (Skiff) AJ6: a six-voice analog synth of the multi-stage envelopes, engine 16 */
#include "eng_smpdrm.c"        /* (Skiff) SMP-DRM: the LOFI KIT on a drum track's lanes (SAMPLE's player, DRUM's lanes), engine 17 */
#include "eng_fm6.c"            /* FM6: 6-operator FM, msfa ported (fm6_core.c, Apache-2.0) */
#include "fm4_convert.c"        /* DIGITAL's tables, and its sounds -> FM6 */
#if FELUCCA_FM4
#include "eng_digital.c"        /* DIGITAL: four-operator FM (retired; FELUCCA_FM4=1 builds it) */
#endif
#if FELUCCA_SLICE
#include "eng_slice.c"
#endif

/* Skiff: a track runs one engine at a time, and an engine switch fades the old one out before the new one starts
 * (voice.c engine_block), so a part's engines share one area, as big as the biggest's (PHYS: its 3 slots): ~48 KB for
 * the four parts instead of ~99 KB. Only the audio interrupt touches it, through the engines' own accessors (their
 * notes, blocks and renders); the switch zeroes it, the state each engine starts from at power-on (GRAIN rebuilds
 * its index, PHYS its model, from zero). Data the main loop writes (FM6's patches, WHEEL's bars) stays out. */
typedef union {
#if FELUCCA_PHYS
    phys_slot_t phys[PHYS_POLY];
#endif
#if FELUCCA_GRAIN
    gr_part_t grain;
#endif
    drum_lane_t drum[DV_NLANE];
    drumx_lane_t drumx[DV_NLANE];
    fm6_note_t fm6[FM6_POLY];
    p5_part_t pro5;
#if FELUCCA_JUN6
    j6_part_t jun6;
#endif
    aj_part_t aj6;
    sd_lane_t smpdrm[DV_NLANE];
    drw_vc_t wheel[NVOICE];
#if FELUCCA_SLICE
    int16_t slice[SLC_NV][SLC_RB];   /* SLICE's reverse windows */
#endif
} eng_mem_t;
static eng_mem_t eng_mem[NHEAVY] __attribute__((section(".pool")));
/* (Skiff phase 6) a light track's area (the tracks past NHEAVY): the engines it may play, no PHYS, no GRAIN (their
 * accessors give it none: a heavy engine forced there is silent); DRUM's lanes the biggest, 1.8 KB */
typedef union {
    drum_lane_t drum[DV_NLANE];
    drumx_lane_t drumx[DV_NLANE];
    fm6_note_t fm6[FM6_POLY];
    p5_part_t pro5;
#if FELUCCA_JUN6
    j6_part_t jun6;
#endif
    aj_part_t aj6;
    sd_lane_t smpdrm[DV_NLANE];
    drw_vc_t wheel[NVOICE];
#if FELUCCA_SLICE
    int16_t slice[SLC_NV][SLC_RB];
#endif
} eng_lite_t;
static eng_lite_t eng_lite[NTRK - NHEAVY] __attribute__((section(".pool")));
static void *eng_part(const track_t *t)
{
    uint32_t k = (uint32_t)(t - trk) % NPART;
    if (k >= NHEAVY)
        return &eng_lite[k - NHEAVY];
    return &eng_mem[k];
}
static uint32_t eng_size(const track_t *t)            /* its area's bytes (the engine switch zeroes them) */
{
    if ((uint32_t)(t - trk) % NPART >= NHEAVY)
        return sizeof(eng_lite_t);
    return sizeof(eng_mem_t);
}

#if !FELUCCA_PHYS
static void phys_legacy(int16_t *e) { (void)e; }     /* (project.c proj_phys, an old PHYS record: the DUST model of before 1.0 has no DSP here) */
#endif
/* (Skiff fork) an engine this build leaves out (GRAIN, PHYS: core.h FELUCCA_GRAIN, FELUCCA_PHYS): its number stays (the stores and
 * the editor protocol hold it), silent, no presets, never offered (eng_ok): as DIGITAL's reserved 1 */
#if !FELUCCA_GRAIN || !FELUCCA_PHYS
static void gone_note_on(struct track *t, voice_t *v) { (void)t; (void)v; }
static void gone_render(struct track *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    (void)t; (void)v; (void)out; (void)n; (void)m;
}
#define GONE_E {"-", 0, 0, 0, 0, F_INT, 0}
static const engine_t ENG_GONE = {
    .name = "-",
    .page_title = {"-", "-"},
    .edit = {GONE_E, GONE_E, GONE_E, GONE_E, GONE_E, GONE_E, GONE_E, GONE_E},
    .note_on = gone_note_on,
    .render = gone_render,
    .knob = {P_E0, P_E1, P_E2, P_E3},
};
#endif

/* the editor protocol, user presets and projects store these indices: append, never reorder */
static const engine_t *const ENGINES[NENGINES] = {
    &ENG_ANALOG,                 /* 0 */
#if FELUCCA_FM4
    &ENG_DIGITAL,                /* 1 (ENGI_DIGITAL) */
#else
    &ENG_FM4_GONE,               /* 1: reserved (DIGITAL, retired: its sounds convert to FM6, fm4_convert.c) */
#endif
    &ENG_PHASE,                  /* 2 */
    &ENG_LOFI,                   /* 3 */
    &ENG_SAMPLE,                 /* 4 */
    &ENG_FORMANT,                /* 5 VOICE (eng_formant.c: "voice" is a sounding note in voice.c) */
    &ENG_TRIO,                   /* 6 */
    &ENG_WHEEL,                  /* 7 */
#if FELUCCA_GRAIN
    &ENG_GRAIN,                  /* 8 */
#else
    &ENG_GONE,                   /* 8: reserved (GRAIN, left out: FELUCCA_GRAIN=1 builds it) */
#endif
#if FELUCCA_PHYS
    &ENG_PHYS,                   /* 9 (ENGI_PHYS) */
#else
    &ENG_GONE,                   /* 9: reserved (PHYS, left out: FELUCCA_PHYS=1 builds it) */
#endif
    &ENG_DRUM,                   /* 10 (ENGI_DRUM) */
    &ENG_NOISE,                  /* 11 */
    &ENG_FM6,                    /* 12 (ENGI_FM6) */
#if FELUCCA_SLICE
    &ENG_SLICE,                  /* 13 (ENGI_SLICE) */
#else
    &ENG_JUN6,                   /* 13 (ENGI_JUN6, Skiff: FELUCCA_SLICE=0 builds without SLICE, its number is JUN6's) */
#endif
    &ENG_DRUMX,                  /* 14 (ENGI_DRUMX, Skiff) */
    &ENG_PRO5,                   /* 15 (ENGI_PRO5, Skiff) */
    &ENG_AJ6,                    /* 16 (ENGI_AJ6, Skiff) */
    &ENG_SMPDRM,                 /* 17 (ENGI_SMPDRM, Skiff) */
};

/* a track's engine number as an index (the audio paths: a compare, cheaper than % NENGINES; a bad number: 0) */
static inline uint32_t eng_idx(uint32_t e) { return e < NENGINES ? e : 0u; }

/* the sample source a track's sound plays that has no data (SAMPLE's SET, GRAIN's SRC, SLICE's SRC: an empty or
 * invalid user slot, a set or PIANO this build lacks): its name (it plays a sine: eng_sample.c smp_sine), 0 = none;
 * *code a small number for it (1.., per engine and source) so the UI says it once (ui_input.c sample_notice) */
static uint8_t snd_said[NTRK];   /* per track: the code last said, 0 = none (a project load clears them: said again) */
static const char *snd_missing(const track_t *t, uint32_t *code)
{
    const engine_t *e = ENGINES[eng_idx(t->eng_req)];
    uint32_t si = (uint32_t)t->p[P_E0] % SMP_NALL;
#if FELUCCA_SLICE
    if (e == &ENG_SLICE) {
        si = slc_src_of(t->p);
        *code = 64u + si;
        return slc_get(si) ? 0 : N_SLC_SRC[si];
    }
#endif
#if FELUCCA_GRAIN
    if (e != &ENG_SAMPLE && e != &ENG_GRAIN)
        return 0;
    *code = (e == &ENG_GRAIN ? 32u : 1u) + si % 32u;
#else
    if (e != &ENG_SAMPLE)
        return 0;
    *code = 1u + si % 32u;
#endif
    return smp_set_missing(si) ? SMP_ALL_NAMES[si] : 0;
}

/* the order the engines are shown in (PRESETS browsing and its ENG knob, the EDIT layer's keys, the editor's list):
 * engine indices, never DIGITAL's reserved 1 (with FELUCCA_FM4 it follows FM6). The indices stay as they are (the
 * stores and the protocol hold them); only this table orders them */
static const uint8_t ENGINE_ORDER[NENG_SHOWN] = {
    0,                           /* ANALOG */
    12,                          /* FM6 */
#if FELUCCA_FM4
    1,                           /* DIGITAL */
#endif
    2, 3, 4, 17, 5, 6, 7,        /* PHASE LOFI SMP-SYN SMP-DRM VOICE TRIO WHEEL */
#if FELUCCA_GRAIN
    8,                           /* GRAIN */
#endif
#if FELUCCA_PHYS
    9,                           /* PHYS */
#endif
    11,                          /* NOISE */
#if FELUCCA_SLICE
    13,                          /* SLICE */
#endif
    10,                          /* DRUM */
    14,                          /* DRUM-X */
    15,                          /* PRO5 */
#if FELUCCA_JUN6
    13,                          /* JUN6 */
#endif
    16,                          /* AJ6 */
};

/* the engines one can pick (engine 1 only with FELUCCA_FM4), in ENGINE_ORDER: eng_ok(e), the n-th of them
 * eng_vis(n), e's place among them eng_rank(e), the next / previous one eng_step(e, dir) (wraps) */
static int eng_ok(uint32_t e)
{
    return e < NENGINES && (FELUCCA_FM4 || e != ENGI_DIGITAL) && (FELUCCA_GRAIN || e != ENGI_GRAIN) &&
           (FELUCCA_PHYS || e != ENGI_PHYS);
}
static uint32_t eng_vis(uint32_t n) { return ENGINE_ORDER[n % NENG_SHOWN]; }
static uint32_t eng_rank(uint32_t e)
{
    uint32_t n;
    if (!eng_ok(e))
        e = ENGI_FM6;                            /* (DIGITAL without FELUCCA_FM4: its sounds play as FM6) */
    for (n = 0; n < NENG_SHOWN && ENGINE_ORDER[n] != e; n++)
        ;
    return n < NENG_SHOWN ? n : 0u;
}
static uint32_t eng_step(uint32_t e, int32_t dir)
{
    return eng_vis((eng_rank(e % NENGINES) + (dir > 0 ? 1u : NENG_SHOWN - 1u)) % NENG_SHOWN);
}
/* (Skiff phase 6) engine e on track k: every one on the first NHEAVY, the light ones after (no PHYS, no GRAIN: core.h
 * NHEAVY). The one rule: picking, presets, user presets, the editor, projects ask it */
static int eng_allowed(uint32_t k, uint32_t e)
{
    return k < NHEAVY || (e % NENGINES != ENGI_PHYS && e % NENGINES != ENGI_GRAIN);
}
static uint32_t eng_step_for(uint32_t k, uint32_t e, int32_t dir)   /* eng_step past what track k may not play */
{
    uint32_t n = 0;
    do
        e = eng_step(e, dir);
    while (!eng_allowed(k, e) && ++n < NENG_SHOWN);
    return e;
}

/* the parts at power-on (engine, preset; the sequencers empty): bass, pad, lead, drums, (phase 6) a sample sound
 * and a second kit: ANALOG ACID, FM6 PAD (was DIGITAL PAD), LOFI PULSE LD, DRUM KIT, PIANO, DRUM KIT */
static const uint8_t TRK_DEF[NPART][2] = {{0, 4}, {ENGI_FM6, 4}, {3, 0}, {ENGI_DRUM, 0}, {ENGI_SAMPLE, 0}, {ENGI_DRUM, 0}};
static uint32_t trk_def_engine(uint32_t i) { return TRK_DEF[i % NPART][0]; }
