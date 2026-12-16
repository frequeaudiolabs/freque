/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Freque Audio Labs (Skiff: JUN6) */
/* JUN6: a polyphonic analog-style synth after the six-voice instrument of 1984: one oscillator a voice (saw, pulse
 * with its width by hand or by the LFO, a sub square an octave below, noise), the high-pass filter in four steps, the
 * resonant four-pole low-pass filter, one envelope for the filter and the amplifier, the LFO with its delay, the three
 * ranges. A sound is the instrument's own 18 values (a patch dump, tools/gen_jun6_bank.py; the engine reads them as the
 * instrument does). Its chorus is the track's CHORUS send (the factory's chorus I or II sets it when the sound
 * loads). EDIT 1 and 2 are offsets to the patch's CUTOFF, RES, ENV amount, the tuning, PW, SUB, ATTACK and RELEASE.
 * The patch itself is the track's own parameters, P_J6_* (the pages J6 OSC .. J6 AMP: every value of the instrument's
 * panel): a preset only fills them (j6_seed, from preset_fill), so a track, a project, an automation lane, a user
 * preset (U1..) and the editor hold the edited sound as any other.
 * Up to six voices (J6_POLY); the engine's own envelope is the voice's amplitude (ownenv, as FM6 and PRO5). Float
 * maths on the FPU (the build asks for it: tools/build.py), no tables: 2^x by a small polynomial.
 * Skiff: the part's state lives in the shared engine area (engines.c eng_mem / eng_lite). */
#include "jun6_bank.h"                         /* tools/gen_jun6_bank.py: JUN6_NBANK, JUN6_BANK[][18], JUN6_BANK_LIST */
#define J6_POLY 6u
#define J6_RAW 18u
#define J6_OUT 24000.0f                        /* (one voice's level: a full saw through the open filter) */
enum { J6_LFO_RATE, J6_LFO_DELAY, J6_DCO_LFO, J6_DCO_PWM, J6_NOISE, J6_CUT, J6_RES, J6_VCF_ENV, J6_VCF_LFO, J6_KYBD, J6_LEVEL,
       J6_ATTACK, J6_DECAY, J6_SUSTAIN, J6_RELEASE, J6_SUB, J6_SW1, J6_SW2 };
/* the switch bytes (the instrument's: SW1 bit 6 chorus I (else II), 5 chorus off, 4 saw, 3 pulse, 2..0 range 4' 8' 16';
 * SW2 bits 4..3 the high-pass filter (11 = off), 2 VCA gate (else the envelope), 1 envelope inverted, 0 PWM by hand) */
#define J6_SAW(sw) (((sw) >> 4) & 1u)
#define J6_PULSE(sw) (((sw) >> 3) & 1u)
#define J6_HPF(sw) (3u - (((sw) >> 3) & 3u))
#define J6_GATE(sw) (((sw) >> 2) & 1u)
#define J6_INV(sw) (((sw) >> 1) & 1u)
#define J6_MAN(sw) ((sw) & 1u)
#define J6_SW1(chor, saw, pul, rng) ((uint8_t)(((chor) == 1 ? 64 : 0) | ((chor) == 0 ? 32 : 0) | ((saw) ? 16 : 0) | ((pul) ? 8 : 0) | (rng)))
#define J6_SW2(hpf, gate, inv, man) ((uint8_t)(((3 - (hpf)) << 3) | ((gate) << 2) | ((inv) << 1) | (man)))
#define J6_R4 4
#define J6_R8 2
#define J6_R16 1

typedef struct {
    float z[4], hp, amp_prev, g_prev, env, ga, last;
    uint32_t phase;
    int32_t noise;
    uint8_t sub, stage;                        /* stage: 0 off, 1 attack, 2 decay / sustain, 3 release */
} j6_voice_t;
typedef struct {
    j6_voice_t voice[J6_POLY];
    uint32_t lfo_ph;
    float lfo, lfo_gain, cA, cD, cR, sus, res, level, nlvl, slvl, pw, pwm_lfo, vcf_env, vcf_lfo, dco_lfo;
    int32_t cut, tune16, range16, kybd, hpf_g1000;
    uint8_t saw, pulse, gate, man, delay;      /* the switches, from the track's P_J6_* once per block */
} j6_part_t;
static inline j6_part_t *j6_part_of(const track_t *t) { return (j6_part_t *)eng_part(t); }
static inline j6_voice_t *j6_voice(track_t *t, voice_t *v) { return &j6_part_of(t)->voice[(uint32_t)(v - t->v) % J6_POLY]; }

/* ---- the panel as the track's slots (P_X0..): the oscillator (page 1), the pulse width and the high-pass filter (2), the
 * filter (3), the LFO (4), the envelope (5), the amplifier (6); slots 7 and 23 are dead. */
#define P_J6_WAVE (P_X0 + 0)
#define P_J6_RANGE (P_X0 + 1)
#define P_J6_SUB (P_X0 + 2)
#define P_J6_NOISE (P_X0 + 3)
#define P_J6_PWM (P_X0 + 4)
#define P_J6_PWMS (P_X0 + 5)
#define P_J6_HPF (P_X0 + 6)
#define P_J6_CUT (P_X0 + 8)
#define P_J6_RES (P_X0 + 9)
#define P_J6_ENV (P_X0 + 10)
#define P_J6_KEY (P_X0 + 11)
#define P_J6_RATE (P_X0 + 12)
#define P_J6_DELAY (P_X0 + 13)
#define P_J6_VIB (P_X0 + 14)
#define P_J6_VLFO (P_X0 + 15)
#define P_J6_ATK (P_X0 + 16)
#define P_J6_DEC (P_X0 + 17)
#define P_J6_SUS (P_X0 + 18)
#define P_J6_REL (P_X0 + 19)
#define P_J6_VCA (P_X0 + 20)
#define P_J6_LEVEL (P_X0 + 21)
#define P_J6_POL (P_X0 + 22)
static const char *const N_J6WAVE[] = {"OFF", "SAW", "PULSE", "SAW+PLS"};
static const char *const N_J6RANGE[] = {"16'", "8'", "4'"};
static const char *const N_J6PWMS[] = {"HAND", "LFO"};               /* the pulse width: PWM by hand, or by the LFO */
static const char *const N_J6HPF[] = {"OFF", "1", "2", "3"};
static const char *const N_J6VCA[] = {"ENV", "GATE"};
static const char *const N_J6POL[] = {"+", "-"};
static const param_desc_t J6_X[23] = {            /* the defaults are J6 INIT's */
    {"WAVE", N_J6WAVE, 0, 3, 1, F_ENUM, 0},       {"RANGE", N_J6RANGE, 0, 2, 1, F_ENUM, 0},
    {"SUB", 0, 0, 127, 0, F_INT, 0},              {"NOISE", 0, 0, 127, 0, F_INT, 0},
    {"PW", 0, 0, 127, 0, F_INT, 0},               {"PW BY", N_J6PWMS, 0, 1, 0, F_ENUM, 0},
    {"HPF", N_J6HPF, 0, 3, 0, F_ENUM, 0},         {"-", 0, 0, 0, 0, F_INT, 0},
    {"CUTOFF", 0, 0, 127, 100, F_INT, 0},         {"RES", 0, 0, 127, 0, F_INT, 0},
    {"ENV AMT", 0, 0, 127, 0, F_INT, 0},          {"KEY FLW", 0, 0, 127, 64, F_INT, 0},
    {"LFO RATE", 0, 0, 127, 40, F_INT, 0},        {"LFO DLY", 0, 0, 127, 0, F_INT, 0},
    {"VIBRATO", 0, 0, 127, 0, F_INT, 0},          {"VCF LFO", 0, 0, 127, 0, F_INT, 0},
    {"ATTACK", 0, 0, 127, 0, F_INT, 0},           {"DECAY", 0, 0, 127, 60, F_INT, 0},
    {"SUSTAIN", 0, 0, 127, 127, F_INT, 0},        {"RELEASE", 0, 0, 127, 30, F_INT, 0},
    {"VCA", N_J6VCA, 0, 1, 0, F_ENUM, 0},         {"VCA LVL", 0, 0, 127, 100, F_INT, 0},
    {"ENV POL", N_J6POL, 0, 1, 0, F_ENUM, 0},
};
static const char *const J6_XT[6] = {"J6 OSC", "J6 PW", "J6 VCF", "J6 LFO", "J6 ENV", "J6 VCA"};

/* ---- the sounds: INIT and six of ours, then the imported ones (jun6_syx/) */
#define J6_NTP 7u
#define J6_NALL (J6_NTP + JUN6_NBANK)
_Static_assert(J6_NALL <= 250u, "JUN6: a preset is a byte (the track stores its number)");
/*                 rate dly dco pwm nse cut res env lfo key lvl  A   D   S   R  sub  SW1                          SW2 */
static const uint8_t J6_OWN[J6_NTP][J6_RAW] = {
    {40, 0, 0, 0, 0, 100, 0, 0, 0, 64, 100, 0, 60, 127, 30, 0, J6_SW1(0, 1, 0, J6_R8), J6_SW2(0, 0, 0, 1)},          /* INIT */
    {30, 0, 0, 90, 0, 70, 10, 30, 0, 64, 100, 70, 80, 100, 80, 0, J6_SW1(1, 1, 1, J6_R8), J6_SW2(0, 0, 0, 0)},        /* PAD */
    {0, 0, 0, 0, 0, 35, 40, 80, 0, 40, 100, 0, 70, 20, 20, 90, J6_SW1(0, 1, 0, J6_R16), J6_SW2(0, 0, 0, 1)},         /* BASS */
    {0, 0, 0, 0, 0, 40, 10, 70, 0, 64, 100, 25, 70, 100, 30, 0, J6_SW1(2, 1, 0, J6_R8), J6_SW2(0, 0, 0, 1)},         /* BRASS */
    {0, 0, 0, 30, 0, 90, 0, 0, 0, 64, 100, 60, 80, 110, 70, 0, J6_SW1(1, 1, 1, J6_R8), J6_SW2(1, 0, 0, 1)},          /* STRINGS */
    {0, 0, 0, 40, 0, 50, 50, 70, 0, 64, 100, 0, 75, 0, 30, 0, J6_SW1(2, 0, 1, J6_R8), J6_SW2(0, 0, 0, 1)},           /* PLUCK */
    {50, 40, 20, 0, 0, 100, 10, 40, 0, 80, 100, 5, 90, 100, 40, 40, J6_SW1(2, 1, 0, J6_R8), J6_SW2(0, 0, 0, 1)},     /* LEAD */
};

static const int16_t J6_HPF_G[4] = {0, 34, 100, 320};     /* the high-pass filter's coefficient * 1000 */

/* 2^x (|x| < 100), a polynomial in the fraction: the error is under 1e-4 */
static inline float j6_exp2(float x)
{
    int32_t i = (int32_t)x;
    union { float f; uint32_t u; } b;
    float f;
    if ((float)i > x)
        i--;
    f = x - (float)i;
    b.f = 1.0f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * 0.00961813f)));
    b.u += (uint32_t)i << 23;
    return b.f;
}
static inline float j6_clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline float j6_blep(uint32_t ph, uint32_t inc)      /* the step at the wrap of the phase, band-limited */
{
    if (!inc)
        return 0.0f;
    if (ph < inc) {
        float x = (float)ph / (float)inc;
        return x + x - x * x - 1.0f;
    }
    if (ph > 0xFFFFFFFFu - inc) {
        float x = -(float)(0xFFFFFFFFu - ph) / (float)inc;
        return x * x + x + x + 1.0f;
    }
    return 0.0f;
}

/* a preset's patch (the instrument's 18 values) into the track's parameters: preset_fill calls it after the defaults */
static void j6_seed_raw(int16_t *p, const uint8_t *r)
{
    const uint32_t sw1 = r[J6_SW1], sw2 = r[J6_SW2];
    p[P_J6_WAVE] = (int16_t)(J6_SAW(sw1) | J6_PULSE(sw1) << 1);
    p[P_J6_RANGE] = (int16_t)((sw1 & 4u) ? 2 : (sw1 & 1u) ? 0 : 1);      /* 4' 16' 8' */
    p[P_J6_SUB] = r[J6_SUB];
    p[P_J6_NOISE] = r[J6_NOISE];
    p[P_J6_PWM] = r[J6_DCO_PWM];
    p[P_J6_PWMS] = (int16_t)!J6_MAN(sw2);                                 /* 0 by hand, 1 by the LFO */
    p[P_J6_HPF] = (int16_t)J6_HPF(sw2);
    p[P_J6_CUT] = r[J6_CUT];
    p[P_J6_RES] = r[J6_RES];
    p[P_J6_ENV] = r[J6_VCF_ENV];
    p[P_J6_KEY] = r[J6_KYBD];
    p[P_J6_RATE] = r[J6_LFO_RATE];
    p[P_J6_DELAY] = r[J6_LFO_DELAY];
    p[P_J6_VIB] = r[J6_DCO_LFO];
    p[P_J6_VLFO] = r[J6_VCF_LFO];
    p[P_J6_ATK] = r[J6_ATTACK];
    p[P_J6_DEC] = r[J6_DECAY];
    p[P_J6_SUS] = r[J6_SUSTAIN];
    p[P_J6_REL] = r[J6_RELEASE];
    p[P_J6_VCA] = (int16_t)J6_GATE(sw2);
    p[P_J6_LEVEL] = r[J6_LEVEL];
    p[P_J6_POL] = (int16_t)J6_INV(sw2);
}
static void j6_seed(int16_t *p, uint32_t pi)
{
    j6_seed_raw(p, pi < J6_NTP ? J6_OWN[pi] : JUN6_BANK[(pi - J6_NTP) % (JUN6_NBANK + 1u)]);
}
static inline int32_t j6_v(const track_t *t, uint32_t id, int32_t e) { return clamp((int32_t)t->p[id] + e, 0, 127); }

static void j6_note_on(track_t *t, voice_t *v)
{
    j6_part_t *P = j6_part_of(t);
    j6_voice_t *s = j6_voice(t, v);
    uint32_t k, others = 0;
    if (!s)
        return;
    for (k = 0; k < J6_POLY; k++)
        others |= P->voice[k].stage != 0u;
    if (!others && t->p[P_J6_DELAY])             /* the LFO's delay starts with the first key */
        P->lfo_gain = 0.0f;
    if (!s->stage) {                            /* a voice that was free (a retrigger keeps its filter, phase, envelope) */
        memset(s, 0, sizeof *s);
        s->phase = v->ph[0];
        s->noise = (int32_t)(0x5A1793u + v->age * 17u + (uint32_t)(v - t->v) * 101u);
    }
    s->stage = 1;
}
static int j6_done(track_t *t, voice_t *v)
{
    j6_voice_t *s = j6_voice(t, v);
    return !s || (!v->gate && s->stage == 0u);
}

/* once per block and part: the patch and EDIT to numbers, the LFO, the envelope steps */
static void j6_block(track_t *t)
{
    j6_part_t *P = j6_part_of(t);
    int32_t e[8], k;
    float tri, ts;
    if (!P)
        return;
    for (k = 0; k < 8; k++)
        e[k] = t->p[P_E0 + k];
    {
        int32_t cut = j6_v(t, P_J6_CUT, e[0]), res = j6_v(t, P_J6_RES, e[1]), env = j6_v(t, P_J6_ENV, e[2]);
        int32_t pw = j6_v(t, P_J6_PWM, e[4]), sub = j6_v(t, P_J6_SUB, e[5]);
        int32_t atk = j6_v(t, P_J6_ATK, e[6]), rel = j6_v(t, P_J6_REL, e[7]), dec = j6_v(t, P_J6_DEC, 0);
        int32_t rate = j6_v(t, P_J6_RATE, 0), delay = j6_v(t, P_J6_DELAY, 0);
        int32_t wave = clamp(t->p[P_J6_WAVE], 0, 3), range = clamp(t->p[P_J6_RANGE], 0, 2);
        uint32_t inc;
        P->saw = (uint8_t)(wave & 1);
        P->pulse = (uint8_t)(wave >> 1);
        P->gate = t->p[P_J6_VCA] != 0;
        P->man = t->p[P_J6_PWMS] == 0;
        P->delay = (uint8_t)delay;
        P->cut = 288 + cut * 1712 / 127;                       /* the pitch (1/16 semitone) of the cutoff: 23 Hz .. 12 kHz */
        P->res = (float)res * (4.0f / 127.0f);
        P->vcf_env = (float)env * (1536.0f / 127.0f) * (t->p[P_J6_POL] ? -1.0f : 1.0f);   /* up to 8 octaves */
        P->vcf_lfo = (float)j6_v(t, P_J6_VLFO, 0) * (768.0f / 127.0f);                     /* up to 4 octaves */
        P->dco_lfo = (float)j6_v(t, P_J6_VIB, 0) * (24.0f / 127.0f);                       /* up to 1.5 semitones */
        P->kybd = j6_v(t, P_J6_KEY, 0);
        P->pw = (float)pw;
        P->nlvl = (float)j6_v(t, P_J6_NOISE, 0) * (0.5f / 127.0f);
        P->slvl = (float)sub * (0.5f / 127.0f);
        P->level = P->gate ? (float)j6_v(t, P_J6_LEVEL, 0) * (1.0f / 127.0f) : 1.0f;    /* the level slider: gate mode only */
        P->hpf_g1000 = J6_HPF_G[clamp(t->p[P_J6_HPF], 0, 3)];                           /* about 240 Hz, 700 Hz, 2.4 kHz */
        P->tune16 = e[3] * 16;
        P->range16 = (range - 1) * 192;                                                  /* 16' 8' 4' */
        /* the LFO (a triangle), its delay (0 .. 3 s) */
        inc = (uint32_t)(0.1f * j6_exp2((float)rate * (8.2288f / 127.0f)) * (4294967296.0f / (float)FS) * (float)CTL);
        P->lfo_ph += inc;
        ts = (float)(int32_t)P->lfo_ph;
        tri = (ts < 0.0f ? -ts : ts) * (1.0f / 1073741824.0f) - 1.0f;
        if (delay)
            P->lfo_gain = P->lfo_gain < 1.0f ? P->lfo_gain + 0.0307f / (float)delay : 1.0f;
        else
            P->lfo_gain = 1.0f;
        P->pwm_lfo = tri;
        P->lfo = tri * P->lfo_gain;
        /* the envelope: a step (per block) from the time: attack 1.5 ms .. 3 s (towards 1.2), decay and release 1.5 ms ..
         * 12 s (the time to fall to a fortieth) */
        {
            const float blk = (float)CTL / (float)FS * 1.442695f;
            float tau;
            tau = 0.0015f * j6_exp2((float)atk * (10.9658f / 127.0f)) * (1.0f / 1.8f);
            P->cA = 1.0f - j6_exp2(-blk / tau);
            tau = 0.0015f * j6_exp2((float)dec * (12.9658f / 127.0f)) * 0.2f;
            P->cD = 1.0f - j6_exp2(-blk / tau);
            tau = 0.0015f * j6_exp2((float)rel * (12.9658f / 127.0f)) * 0.2f;
            P->cR = 1.0f - j6_exp2(-blk / tau);
        }
        P->sus = (float)j6_v(t, P_J6_SUS, 0) * (1.0f / 127.0f);
    }
}

static void j6_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    j6_part_t *P = j6_part_of(t);
    j6_voice_t *s = j6_voice(t, v);
    uint32_t i, inc, thr, saw, pul, hpf;
    int32_t pitch, cp, gate_mode, last = 0;
    float a1, g1, w, k, comp, fa, da, g, dg, hg, ma, dma, pw, vel;
    if (!P || !s)
        return;
    if (!v->active && !m->amp1) {               /* a stolen voice's last block: fade its last sample to zero */
        if (n > 1u) {
            int32_t step = (int32_t)s->last / (int32_t)(n - 1u);
            for (i = 0; i < n - 1u; i++)
                out[i] += (int32_t)s->last - step * (int32_t)i;
        }
        s->last = 0.0f;
        return;
    }
    gate_mode = P->gate;
    /* the envelope: once per block */
    if (!v->gate && s->stage && s->stage != 3u)
        s->stage = 3;
    if (s->stage == 1u) {
        s->env += (1.2f - s->env) * P->cA;
        if (s->env >= 1.0f) {
            s->env = 1.0f;
            s->stage = 2;
        }
    } else if (s->stage == 2u) {
        s->env += (P->sus - s->env) * P->cD;
    } else if (s->stage == 3u) {
        s->env -= s->env * P->cR;
        if (s->env < 0.0005f && !gate_mode) {
            s->env = 0.0f;
            s->stage = 0;
        }
    }
    if (gate_mode) {                            /* the gate: a few ms to open and close */
        s->ga += ((v->gate ? 1.0f : 0.0f) - s->ga) * 0.15f;
        if (!v->gate && s->ga < 0.001f) {
            s->ga = 0.0f;
            s->stage = 0;
        }
    }
    /* the amplitude: the envelope or the gate, the level slider (gate mode), the note's velocity a little */
    vel = 0.45f + 0.55f * (float)v->mvel * (1.0f / 127.0f);
    a1 = (gate_mode ? s->ga * P->level : s->env) * vel;
    /* the filter's cutoff: the slider, the envelope, the LFO, the key, the track's own modulation */
    cp = P->cut + (int32_t)(s->env * P->vcf_env) + (int32_t)(P->lfo * P->vcf_lfo) +
         ((m->pitch16 - 60 * 16) * P->kybd) / 127 + m->cutoff / 19;
    cp = clamp(cp, 0, 2047);
    w = (float)pitch_inc((uint32_t)cp) * 1.4629181e-9f;      /* 2 pi f / FS */
    g1 = w / (1.0f + w);
    k = P->res * (1.0f - 0.7f * g1);
    comp = 1.0f + 0.3f * k;                                   /* the resonance takes some level from the passband */
    /* the pitch: the key, the range, EDIT's tuning, the vibrato */
    pitch = m->pitch16 + P->range16 + P->tune16 + (int32_t)(P->lfo * P->dco_lfo);
    inc = cents_inc(clamp(pitch, 0, 2047), 0, m->fine);
    /* the pulse width: by hand, or as far as the LFO takes it; the track's SHAPE moves it */
    pw = P->pw + (float)(m->shape - (64 << 8)) * (1.0f / 256.0f);
    if (!P->man)
        pw *= 0.5f + 0.5f * P->pwm_lfo;
    thr = 0x80000000u + (uint32_t)(j6_clampf(pw, 0.0f, 127.0f) * 15218388.0f);
    saw = P->saw;
    pul = P->pulse;
    hpf = (uint32_t)P->hpf_g1000;
    fa = s->amp_prev;
    da = (a1 - fa) * (1.0f / (float)n);
    g = s->g_prev ? s->g_prev : g1;
    dg = (g1 - g) * (1.0f / (float)n);
    hg = (float)hpf * 0.001f;
    ma = (float)m->amp0 * (1.0f / 32768.0f);              /* the track's own amplitude over the block (its fades: voice.c) */
    dma = ((float)m->amp1 - (float)m->amp0) * (1.0f / 32768.0f) / (float)n;
    {
        uint32_t ph = s->phase;
        float z0 = s->z[0], z1 = s->z[1], z2 = s->z[2], z3 = s->z[3], hp = s->hp;
        const float nl = P->nlvl, sl = P->slvl;
        for (i = 0; i < n; i++) {
            float x = 0.0f, u, y;
            ph += inc;
            if (ph < inc)
                s->sub ^= 1u;
            if (saw)
                x += ((float)(ph >> 8) * (1.0f / 8388608.0f) - 1.0f - j6_blep(ph, inc)) * 0.5f;
            if (pul)
                x += ((ph < thr ? 1.0f : -1.0f) + j6_blep(ph, inc) - j6_blep(ph - thr, inc)) * 0.5f;
            if (sl > 0.0f)
                x += (s->sub ? sl : -sl);
            if (nl > 0.0f)
                x += (float)(int32_t)noise32(&s->noise) * (1.0f / 2147483648.0f) * nl;
            if (hpf) {
                hp += hg * (x - hp);
                x -= hp;
            }
            u = x - k * z3;
            u = j6_clampf(u, -1.5f, 1.5f);
            u -= 0.1481481f * u * u * u;
            z0 += g * (u - z0);
            z1 += g * (z0 - z1);
            z2 += g * (z1 - z2);
            z3 += g * (z2 - z3);
            y = j6_clampf(z3 * comp, -2.0f, 2.0f) * fa * ma;
            last = (int32_t)(y * J6_OUT);
            out[i] += last;
            fa += da;
            ma += dma;
            g += dg;
        }
        s->phase = ph;
        s->z[0] = z0;
        s->z[1] = z1;
        s->z[2] = z2;
        s->z[3] = z3;
        s->hp = hp;
    }
    s->amp_prev = a1;
    s->g_prev = g1;
    s->last = (float)last;
}

/* ---- the engine */
#define J6_CH(c) ((c) == 1 ? 45 : (c) == 2 ? 70 : 0)         /* the chorus send of the factory's chorus I, II */
#define J6P(name, tag, mono, c) {name, {0, 0, 0, 0, 0, 0, 0, 0}, {0, 0, 127, 0}, 0, mono, FX(0, J6_CH(c), 0, 0), TAG(tag)}
#define J6B(nm, c, tg) J6P(nm, tg, 0, c),
static const preset_t JUN6_PRESETS[J6_NALL] = {
    J6P("J6 INIT", PT_LEAD, 0, 0),
    J6P("J6 PAD", PT_PAD, 0, 1),
    J6P("J6 BASS", PT_BASS, 1, 0),
    J6P("J6 BRASS", PT_KEYS, 0, 2),
    J6P("J6 STRINGS", PT_PAD, 0, 1),
    J6P("J6 PLUCK", PT_PLUCK, 0, 2),
    J6P("J6 LEAD", PT_LEAD, 1, 2),
    JUN6_BANK_LIST(J6B)
};
static const engine_t ENG_JUN6 = {
    .name = "JUN6",
    .page_title = {"FILTER", "OSC ENV"},
    .edit = {
        {"CUTOFF", 0, -63, 63, 0, F_INT, 0},
        {"RES", 0, -63, 63, 0, F_INT, 0},
        {"ENV", 0, -63, 63, 0, F_INT, 0},
        {"TUNE", 0, -24, 24, 0, F_SEMI, 0},
        {"PW", 0, -63, 63, 0, F_INT, 0},
        {"SUB", 0, -63, 63, 0, F_INT, 0},
        {"ATTACK", 0, -63, 63, 0, F_INT, 0},
        {"RELEASE", 0, -63, 63, 0, F_INT, 0},
    },
    .presets = JUN6_PRESETS,
    .npresets = J6_NALL,
    .poly = J6_POLY,
    .ownenv = 1,
    .note_on = j6_note_on,
    .render = j6_render,
    .done = j6_done,
    .block = j6_block,
    .knob = {P_E0, P_E1, P_E2, P_E6},
    .seed = j6_seed,
    .xedit = J6_X,
    .xtitle = J6_XT,
    .nx = 23,
};
