/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kerem Kilic (Ellic Studio) (Melodee's Prophet-5 engine, e9b07b4, as fm1-dock's modules/prophet
 * took it: eng_prophet_test.c; github.com/keremimo/melodee, GPL-3.0-only)
 * Copyright (C) 2026 Freque Audio Labs (Skiff: PRO5, the engine on Skiff's voices) */
/* PRO5: a polyphonic analog-style synth after the five-voice instrument of 1978, as Melodee models it: two band-limited
 * oscillators with sync, Poly-Mod, two filter characters, both envelopes, glide, unison (the track's UNI), Vintage.
 * Up to three voices (P5_POLY; Melodee's eight need the second core and 72 KB: not here). The engine's own
 * envelopes are the voice's amplitude (ownenv, as FM6). A sound is a native patch (pro5_patch.c: the 133 raw bytes);
 * a factory sound's patch is made from its list below when the track's PRESET changes (p5_raw). EDIT 1 and 2 are
 * offsets to the patch's CUTOFF, RES, the two tunings, the two pulse widths and the two levels.
 * Skiff: the part's state lives in the shared engine area (engines.c eng_mem); the float maths asks the build for
 * the FPU (tools/build.py: -mcpu=r3 -mfprev1 -ffp-contract=off on this file's translation unit, as fm1-dock does). */
#include "pro5_fastmath.h"
#include "pro5_tables.h"
#include "pro5_patch.c"
#include "pro5_bank.h"                         /* tools/gen_pro5_bank.py: PRO5_NBANK, PRO5_BANK[][133], PRO5_BANK_LIST */
#define P5_POLY 3u
#define P5_OVERSAMPLE 1
#define VOICE_FS 24000                          /* (one voice's level) */
#define P5_NTP 9u                               /* INIT and the eight sounds below; the imported ones (pro5_syx/) follow */
#define P5_NALL (P5_NTP + PRO5_NBANK)
_Static_assert(P5_NALL <= 250u, "PRO5: a preset is a byte (raw_for is the preset + 1)");
#define P5_MOD_FAST 1

typedef struct { float value; uint8_t stage; } p5_env_t;
typedef struct {
    uint32_t phase[2];
    float z[4], triangle, sync_tail;
    int32_t noise;
    int32_t drift, filter_drift, amp_drift, env_drift;
    float filter_prev, amp_prev;
    int32_t glide_pitch, last_pcm;
    float coeff_cut, coeff_k, coeff_g[4], coeff_inv;
    uint32_t coeff_valid;
    p5_env_t filter, amp;
} p5_voice_t;
typedef struct {
    float f0,a0,f1,a1,cut,k,filter_gain,filter_velocity,amp_velocity,env_amount;
    float pa_env,pa_b,pf_env,pf_b,pw_env,pw_b,pwm_a,pwm_b,la,lb,ln;
    uint32_t ia,ib;
    const float *wheel,*wheel_pitch;
} p5_render_params_t;
typedef struct {
    p5_voice_t voice[P5_POLY]; uint32_t lfo; int32_t lfo_value, last_pitch, mod_noise, dc_x1, dc_y1;
    float wheel[CTL * P5_OVERSAMPLE], wheel_pitch[CTL * P5_OVERSAMPLE];
    uint8_t value[56],input_key[56],base_valid; int16_t base_e[8];
    int32_t coarse_a,coarse_b,fixed_b,fine_b; p5_render_params_t base;
    uint8_t raw[P5_RAW_MAX]; uint8_t raw_for;   /* the patch of the track's preset (+ 1), 0 = none yet */
} p5_part_t;
static inline p5_part_t *p5_part_of(const track_t *t) { return (p5_part_t *)eng_part(t); }
static inline p5_voice_t *p5_voice(track_t *t, voice_t *v) { return &p5_part_of(t)->voice[(uint32_t)(v - t->v) % P5_POLY]; }

/* ---- the sounds: INIT, then eight lists of {raw byte, value}, 255 ends one (fm1-dock's modules/prophet) */
static const uint8_t KV_SYNC[] = {
    P5_FREQ_A, 62, P5_SYNC, 1, P5_POLY_ENV, 70, P5_POLY_FREQ, 1, P5_CUTOFF, 80, P5_RESONANCE, 30, P5_KEY_FILTER, 2,
    P5_ENV_FILTER, 40, P5_DECAY_FILTER, 85, P5_SUSTAIN_FILTER, 20, P5_RELEASE_FILTER, 60, P5_DECAY_AMP, 90,
    P5_SUSTAIN_AMP, 110, P5_RELEASE_AMP, 50, P5_VEL_AMP, 1, P5_VEL_FILTER, 1, P5_LFO_TRI, 1, P5_LFO_RATE, 85,
    P5_WHEEL_FREQ_A, 1, P5_WHEEL_FREQ_B, 1, 255};
static const uint8_t KV_BRASS[] = {
    P5_SAW_B, 1, P5_FINE_B, 8, P5_LEVEL_A, 110, P5_LEVEL_B, 110, P5_CUTOFF, 40, P5_RESONANCE, 10, P5_KEY_FILTER, 1,
    P5_ENV_FILTER, 70, P5_ATTACK_FILTER, 55, P5_DECAY_FILTER, 85, P5_SUSTAIN_FILTER, 70, P5_RELEASE_FILTER, 60,
    P5_ATTACK_AMP, 35, P5_DECAY_AMP, 90, P5_SUSTAIN_AMP, 115, P5_RELEASE_AMP, 55, P5_VEL_FILTER, 1, P5_VEL_AMP, 1,
    P5_VINTAGE, 42, P5_LFO_TRI, 1, P5_LFO_RATE, 82, P5_WHEEL_FREQ_A, 1, P5_WHEEL_FREQ_B, 1, 255};
static const uint8_t KV_STRINGS[] = {
    P5_SAW_A, 0, P5_PULSE_A, 1, P5_PW_A, 40, P5_SAW_B, 1, P5_FREQ_B, 48, P5_FINE_B, 10, P5_LEVEL_A, 120, P5_LEVEL_B, 80,
    P5_CUTOFF, 72, P5_KEY_FILTER, 1, P5_FILTER_REV, 0, P5_ENV_FILTER, 20, P5_ATTACK_FILTER, 90, P5_DECAY_FILTER, 100,
    P5_SUSTAIN_FILTER, 90, P5_RELEASE_FILTER, 95, P5_ATTACK_AMP, 88, P5_DECAY_AMP, 100, P5_SUSTAIN_AMP, 120,
    P5_RELEASE_AMP, 98, P5_LFO_TRI, 1, P5_LFO_RATE, 72, P5_LFO_INITIAL, 50, P5_WHEEL_PW_A, 1, P5_VEL_AMP, 1,
    P5_VINTAGE, 42, 255};
static const uint8_t KV_BELL[] = {
    P5_SAW_A, 0, P5_PULSE_A, 1, P5_TRI_B, 1, P5_FREQ_B, 62, P5_LEVEL_B, 0, P5_POLY_B, 80, P5_POLY_FREQ, 1,
    P5_CUTOFF, 95, P5_RESONANCE, 15, P5_KEY_FILTER, 2, P5_ENV_FILTER, 30, P5_DECAY_FILTER, 95, P5_SUSTAIN_FILTER, 0,
    P5_RELEASE_FILTER, 95, P5_DECAY_AMP, 105, P5_SUSTAIN_AMP, 0, P5_RELEASE_AMP, 100, P5_VEL_AMP, 1, P5_VEL_FILTER, 1,
    255};
static const uint8_t KV_BASS[] = {
    P5_FREQ_A, 0, P5_FREQ_B, 0, P5_PULSE_B, 1, P5_PW_B, 30, P5_LEVEL_B, 100, P5_CUTOFF, 25, P5_RESONANCE, 70,
    P5_KEY_FILTER, 1, P5_FILTER_REV, 0, P5_ENV_FILTER, 85, P5_DECAY_FILTER, 70, P5_SUSTAIN_FILTER, 5,
    P5_RELEASE_FILTER, 40, P5_DECAY_AMP, 95, P5_SUSTAIN_AMP, 100, P5_RELEASE_AMP, 30, P5_VEL_FILTER, 1, P5_VEL_AMP, 1,
    255};
static const uint8_t KV_UNISON[] = {
    P5_UNISON, 1, P5_UNISON_COUNT, 5, P5_UNISON_DETUNE, 3, P5_RETRIGGER, 2, P5_SAW_B, 1, P5_FINE_B, 4,
    P5_LEVEL_A, 115, P5_LEVEL_B, 115, P5_GLIDE, 85, P5_CUTOFF, 82, P5_RESONANCE, 35, P5_KEY_FILTER, 2,
    P5_FILTER_REV, 0, P5_ENV_FILTER, 45, P5_ATTACK_FILTER, 10, P5_DECAY_FILTER, 85, P5_SUSTAIN_FILTER, 50,
    P5_RELEASE_FILTER, 60, P5_DECAY_AMP, 90, P5_SUSTAIN_AMP, 120, P5_RELEASE_AMP, 55, P5_LFO_TRI, 1, P5_LFO_RATE, 88,
    P5_WHEEL_FREQ_A, 1, P5_WHEEL_FREQ_B, 1, P5_VEL_AMP, 1, P5_VINTAGE, 60, 255};
static const uint8_t KV_PWM[] = {
    P5_SAW_A, 0, P5_PULSE_A, 1, P5_PW_A, 55, P5_TRI_B, 1, P5_FREQ_B, 48, P5_LEVEL_A, 120, P5_LEVEL_B, 60,
    P5_CUTOFF, 60, P5_RESONANCE, 5, P5_KEY_FILTER, 2, P5_ENV_FILTER, 50, P5_DECAY_FILTER, 92, P5_SUSTAIN_FILTER, 20,
    P5_RELEASE_FILTER, 75, P5_DECAY_AMP, 100, P5_SUSTAIN_AMP, 50, P5_RELEASE_AMP, 75, P5_LFO_TRI, 1, P5_LFO_RATE, 78,
    P5_LFO_INITIAL, 45, P5_WHEEL_PW_A, 1, P5_VEL_AMP, 1, P5_VEL_FILTER, 1, 255};
static const uint8_t KV_SWEEP[] = {
    P5_SAW_B, 1, P5_FREQ_B, 38, P5_LEVEL_A, 120, P5_LEVEL_B, 90, P5_CUTOFF, 40, P5_RESONANCE, 105, P5_KEY_FILTER, 1,
    P5_FILTER_REV, 0, P5_LFO_TRI, 1, P5_LFO_RATE, 45, P5_LFO_INITIAL, 80, P5_WHEEL_FILTER, 1, P5_ENV_FILTER, 20,
    P5_ATTACK_FILTER, 60, P5_DECAY_FILTER, 100, P5_SUSTAIN_FILTER, 80, P5_RELEASE_FILTER, 90, P5_ATTACK_AMP, 60,
    P5_DECAY_AMP, 100, P5_SUSTAIN_AMP, 120, P5_RELEASE_AMP, 95, P5_VEL_AMP, 1, 255};

static const uint8_t *const P5_KV[P5_NTP - 1u] = {KV_SYNC, KV_BRASS, KV_STRINGS, KV_BELL, KV_BASS, KV_UNISON, KV_PWM, KV_SWEEP};
/* ---- the patch as the track's slots (P_X0..): the panel in groups of four (pages), each slot one patch byte (P5_XMAP) */
static const uint8_t P5_XMAP[NXSLOT] = {
    P5_FREQ_A, P5_SAW_A, P5_PULSE_A, P5_PW_A,                       /* P5 OSC A */
    P5_SYNC, P5_FREQ_B, P5_FINE_B, P5_LOW_B,                        /* P5 A+B */
    P5_SAW_B, P5_TRI_B, P5_PULSE_B, P5_PW_B,                        /* P5 OSC B */
    P5_KEY_B, P5_LEVEL_A, P5_LEVEL_B, P5_NOISE,                     /* P5 MIX */
    P5_CUTOFF, P5_RESONANCE, P5_ENV_FILTER, P5_KEY_FILTER,          /* P5 FLT */
    P5_ATTACK_FILTER, P5_DECAY_FILTER, P5_SUSTAIN_FILTER, P5_RELEASE_FILTER,   /* P5 F ENV */
    P5_ATTACK_AMP, P5_DECAY_AMP, P5_SUSTAIN_AMP, P5_RELEASE_AMP,    /* P5 A ENV */
    P5_POLY_ENV, P5_POLY_B, P5_POLY_FREQ, P5_POLY_PW,               /* P5 POLY */
    P5_POLY_FILTER, P5_LFO_RATE, P5_LFO_INITIAL, P5_LFO_SAW,        /* P5 LFO 1 */
    P5_LFO_TRI, P5_LFO_PULSE, P5_WHEEL_MIX, P5_WHEEL_FREQ_A,        /* P5 LFO 2 */
    P5_WHEEL_FREQ_B, P5_WHEEL_PW_A, P5_WHEEL_PW_B, P5_WHEEL_FILTER, /* P5 WHL */
    P5_PRESS_FILTER, P5_PRESS_LFO, P5_VEL_FILTER, P5_VEL_AMP,       /* P5 VEL */
    P5_GLIDE, P5_VINTAGE, P5_FILTER_REV, P5_RELEASE_ON,             /* P5 MISC */
};
static const char *const P5_XT[13] = {"P5 OSC A", "P5 A+B", "P5 OSC B", "P5 MIX", "P5 FLT", "P5 F ENV", "P5 A ENV", "P5 POLY",
                                      "P5 LFO 1", "P5 LFO 2", "P5 WHL", "P5 VEL", "P5 MISC"};
static const char *const N_P5KEYF[] = {"OFF", "HALF", "FULL"};
static const char *const N_P5REV[] = {"REV 1/2", "REV 3"};
#define P5F(l, d) {l, 0, 0, 1, d, F_ONOFF, 0}                       /* a switch */
#define P5V(l, d) {l, 0, 0, 127, d, F_INT, 0}                       /* a slider */
static const param_desc_t P5_X[NXSLOT] = {                              /* the defaults are P5 INIT's (p5_patch_init) */
    {"FREQ A", 0, 0, 96, 24, F_INT, 0}, P5F("SAW A", 1), P5F("PULSE A", 0), P5V("PW A", 64),
    P5F("SYNC", 0), {"FREQ B", 0, 0, 96, 24, F_INT, 0}, P5V("FINE B", 0), P5F("LOW B", 0),
    P5F("SAW B", 0), P5F("TRI B", 0), P5F("PULSE B", 0), P5V("PW B", 64),
    P5F("KEY B", 1), P5V("LEVEL A", 127), P5V("LEVEL B", 0), P5V("NOISE", 0),
    P5V("CUTOFF", 127), P5V("RES", 0), P5V("ENV AMT", 0), {"KEY FLT", N_P5KEYF, 0, 2, 0, F_ENUM, 0},
    P5V("F ATK", 0), P5V("F DEC", 60), P5V("F SUS", 127), P5V("F REL", 35),
    P5V("A ATK", 0), P5V("A DEC", 60), P5V("A SUS", 127), P5V("A REL", 35),
    P5V("PM ENV", 0), P5V("PM B", 0), P5F("PM FREQ", 0), P5F("PM PW", 0),
    P5F("PM FLT", 0), P5V("LFO RATE", 0), P5V("LFO INI", 0), P5F("LFO SAW", 0),
    P5F("LFO TRI", 0), P5F("LFO PLS", 0), P5V("WHL MIX", 0), P5F("WHL FA", 0),
    P5F("WHL FB", 0), P5F("WHL PWA", 0), P5F("WHL PWB", 0), P5F("WHL FLT", 0),
    P5F("PRS FLT", 0), P5F("PRS LFO", 0), P5F("VEL FLT", 0), P5F("VEL AMP", 0),
    P5V("GLIDE", 0), P5V("VINTAGE", 0), {"FLT REV", N_P5REV, 0, 1, 1, F_ENUM, 0}, P5F("REL ON", 1),
};

/* a preset's patch: P5 INIT, the built-in sound's changes, or the imported sound as it came */
static void p5_make_raw(uint8_t *raw, uint32_t pi)
{
    p5_patch_t p;
    p5_patch_init(&p);
    if (pi >= P5_NTP)                           /* an imported sound: its patch as it came */
        memcpy(p.raw, PRO5_BANK[pi - P5_NTP], P5_RAW_MAX);
    else if (pi)
        for (const uint8_t *k = P5_KV[pi - 1u]; *k != 255u; k += 2)
            p.raw[k[0]] = k[1];
    memcpy(raw, p.raw, P5_RAW_MAX);
}
/* the slots of a preset (ui.c preset_fill, after the defaults): a switch is on when the patch's byte is not 0 */
static void p5_seed(int16_t *p, uint32_t pi)
{
    uint8_t raw[P5_RAW_MAX];
    uint32_t k;
    p5_make_raw(raw, pi < P5_NALL ? pi : 0u);
    for (k = 0; k < NXSLOT; k++) {
        const param_desc_t *d = &P5_X[k];
        int32_t v = raw[P5_XMAP[k]];
        p[P_X0 + k] = (int16_t)(d->max == 1 ? (v != 0) : clamp(v, d->min, d->max));
    }
}
/* the track's patch: its preset's bytes (the ones the slots do not hold), the slots over them */
static const uint8_t *p5_raw(const track_t *t)
{
    p5_part_t *s = p5_part_of(t);
    uint32_t pi = t->preset < P5_NALL ? t->preset : 0u, k;
    if (s->raw_for != pi + 1u) {
        p5_make_raw(s->raw, pi);
        s->raw_for = (uint8_t)(pi + 1u);
        s->base_valid = 0;
    }
    for (k = 0; k < NXSLOT; k++)
        s->raw[P5_XMAP[k]] = (uint8_t)clamp(t->p[P_X0 + k], 0, 127);
    return s->raw;
}


static inline __attribute__((always_inline)) float p5_fast_blep(uint32_t ph, uint32_t inc)
{
    if (!inc) return 0.0f;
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
static inline __attribute__((always_inline)) float p5_fast_osc_saw(uint32_t ph, uint32_t inc)
{
    return (float)ph * (1.0f / 2147483648.0f) - 1.0f - p5_fast_blep(ph, inc);
}
/* A float table keeps the seven SSI saturation evaluations inexpensive.
 * Linear interpolation has <6e-6 error and no integer amplitude steps. */
static inline __attribute__((always_inline)) float p5_fast_softclip(float x)
{
    float a=fm_fabsf(x)*128.0f;
    if(a>=1024.0f)return x<0.0f?-1.0f:1.0f;
    uint32_t i=(uint32_t)a;
    float y=P5_TANH[i]+(P5_TANH[i+1u]-P5_TANH[i])*(a-(float)i);
    return x<0.0f?-y:y;
}

/* Stored knobs are 0..127; native patch bytes remain exact. */
static int32_t p5_value(const uint8_t *p,uint32_t k) { return p[k]>127u?127:p[k]; }
#define P5_ENV_END (1.0f / 1024.0f)   /* about -60 dB */
/* Linear attack, exponential decay/release; the SSM filter envelope uses
 * its measured linear decay. Float avoids an integer floor in quiet tails. */
static float p5_env_tick(p5_env_t *e, int gate, const uint8_t *p,
                        uint32_t a, uint32_t d, uint32_t s, uint32_t r, int32_t variation, const uint8_t *value, int ssm, uint32_t release)
{
    if (!gate && e->stage != 0u) e->stage = 3;
    float target = (float)value[s] * (1.0f / 127.0f);
    float scale = 1.0f + (float)variation * (1.0f / 32768.0f);
    uint32_t rel = release ? release : p[P5_RELEASE_ON] ? value[r] : 16u;
    if (e->stage == 1u) {
        e->value += P5_ENV_ATK[value[a]] * scale;
        if (e->value >= 1.0f) { e->value = 1.0f; e->stage = 2; }
    } else if (ssm && e->stage >= 2u) {
        float step = P5_ENV_SSM[e->stage == 2u ? value[d] : rel] * scale;
        if (e->stage == 3u) target = 0.0f;
        e->value += fm_clampf(target - e->value, -step, step);
    } else if (e->stage == 2u) {
        e->value += (target - e->value) * fm_minf(P5_ENV_EXP[value[d]] * scale, 1.0f);
    } else if (e->stage == 3u) {
        e->value -= e->value * fm_minf(P5_ENV_EXP[rel] * scale, 1.0f);
    }
    if (e->stage == 3u && e->value < P5_ENV_END) { e->value = 0.0f; e->stage = 0; }
    return e->value;
}

static void p5_note_on(track_t *t, voice_t *v)
{
    p5_voice_t *s = p5_voice(t, v);
    const uint8_t *p = p5_raw(t);
    if (!s) return;
    const int fresh = !s->amp.stage;           /* a voice that was free (a retrigger keeps its filter, phases and drifts) */
    if (fresh) {
        memset(s, 0, sizeof *s);
        s->phase[0]=v->ph[0];s->phase[1]=v->ph[1];
        s->triangle = 1.0f;
        /* Thermal excitation lets resonance start with the oscillator mixer
         * shut, as native self-oscillating factory programs require. */
        if(p[P5_RESONANCE]>=110u && !p[P5_LEVEL_A] && !p[P5_LEVEL_B] && !p[P5_NOISE]){
            /* The physical filter is already oscillating behind the closed
             * VCA. Seed that state when waking an otherwise silent voice. */
            s->z[0]=0.5f;s->z[2]=-0.5f;
        }
        s->noise = (int32_t)(0x5A1793u + v->age * 17u + (uint32_t)(v-t->v) * 101u);
    }
    if (fresh) {
        p5_part_t *part=p5_part_of(t);
        s->glide_pitch=part->last_pitch ? part->last_pitch : v->pitch16;
    }
    p5_part_of(t)->last_pitch=v->pitch16;
    s->filter.stage = s->amp.stage = 1;
    /* 0 is the stable Rev 4 position, 127 the loose Rev 1: most factory
     * programs use 0, many 42 (Rev 3), few 127. */
    int32_t vintage = p5_value(p, P5_VINTAGE);
    /* Fixed mismatch for the life of the voice, deterministic per note/slot.
     * This is an initial engineering range, awaiting reference calibration. */
    s->drift = ((int32_t)(noise32(&s->noise) & 255u) - 128) * vintage / 1024;
    s->filter_drift = ((int32_t)(noise32(&s->noise) & 255u) - 128) * vintage / 32;
    s->amp_drift = ((int32_t)(noise32(&s->noise) & 255u) - 128) * vintage / 16;
    s->env_drift = ((int32_t)(noise32(&s->noise) & 255u) - 128) * vintage / 128;
    /* The oscillators free-run, so a key finds a Lo Freq B anywhere in its
     * cycle. Starting each new voice at the bottom of the ramp instead held
     * Pickle Pincher's filter shut (Poly-Mod B 127) for every fresh note. */
    if (fresh && p[P5_LOW_B]) s->phase[1] = noise32(&s->noise);
}
static __attribute__((noinline)) int32_t p5_env_source(track_t *t,voice_t *v) {p5_voice_t *s=p5_voice(t,v);return s?(int32_t)(s->amp_prev*32768.0f):0;}
static int p5_done(track_t *t, voice_t *v)
{
    p5_voice_t *s = p5_voice(t, v);
    return !s || (!v->gate && s->amp.stage == 0u);
}
/* The native modulation sources: triangle +-0.5, saw/pulse 0..1. */


static inline __attribute__((always_inline)) float p5_lfo_wave(uint32_t phase,const uint8_t *p)
{
    float pos=(float)phase*(1.0f/4294967296.0f), y=0.0f;uint32_t n=0;
    if(p[P5_LFO_SAW]){y+=pos;n++;}
    if(p[P5_LFO_TRI]){y+=phase<0x80000000u?pos*2.0f-0.5f:1.5f-pos*2.0f;n++;}
    if(p[P5_LFO_PULSE]){y+=phase<0x80000000u?1.0f:0.0f;n++;}
    /* Division by one/two is exact in binary; only the three-wave blend
     * needs division. This runs for every wheel sample, not every voice. */
    return n==1u?y:n==2u?y*0.5f:n==3u?y/3.0f:0.0f;
}
/* Float interpolation of one octave, with an exact power-of-two scale.
 * Audio-rate Poly-Mod and the shared wheel avoid repeating a polynomial.
 * Callers constrain x to [-8,6]; interpolation error is below 1 ppm. */
static inline __attribute__((always_inline)) float p5_pitch_ratio(float x)
{
    int32_t octave=(int32_t)x;if((float)octave>x)octave--;
    float pos=(x-(float)octave)*512.0f;uint32_t i=(uint32_t)pos;
    float ratio=P5_EXP2[i]+(P5_EXP2[i+1u]-P5_EXP2[i])*(pos-(float)i);
    fm_bits_t scale;scale.u=(uint32_t)(octave+127)<<23;
    return ratio*scale.f;
}
/* Rev-4 full-amount triangle swings +-235 cents. Shared by every voice. */
static  void p5_mod_samples(p5_part_t *s,const uint8_t *p,uint32_t inc,float amount,float mix)
{
    uint32_t phase=s->lfo;if(!s->mod_noise)s->mod_noise=0x517953;
    for(uint32_t i=0;i<CTL*P5_OVERSAMPLE;i++){
        float noise=(float)(int32_t)(noise32(&s->mod_noise)>>8)*(1.0f/16777216.0f)-0.5f;
        float w=(p5_lfo_wave(phase,p)*(1.0f-mix)+noise*mix)*amount;
        s->wheel[i]=w;
        s->wheel_pitch[i]=p5_pitch_ratio(w*(470.0f/1200.0f));
        phase+=inc;
    }
    s->lfo=phase;s->lfo_value=(int32_t)(p5_lfo_wave(phase,p)*32768.0f);
}
#if MELODEE_PROPHET_FAST
/* A zero amount gives an exact unity ratio for either signed zero, but the
 * waveform arithmetic's sign, LFO and noise clocks remain observable state.
 * Select once per block so moving/held nonzero wheel input uses the original
 * sample kernel without a new branch in each sample. */
static __attribute__((noinline)) void p5_mod_zero(p5_part_t *s,const uint8_t *p,uint32_t inc,float amount,float mix)
{
    uint32_t phase=s->lfo;if(!s->mod_noise)s->mod_noise=0x517953;
    for(uint32_t i=0;i<CTL*P5_OVERSAMPLE;i++){
        float noise=(float)(int32_t)(noise32(&s->mod_noise)>>8)*(1.0f/16777216.0f)-0.5f;
        s->wheel[i]=(p5_lfo_wave(phase,p)*(1.0f-mix)+noise*mix)*amount;
        s->wheel_pitch[i]=1.0f;phase+=inc;
    }
    s->lfo=phase;s->lfo_value=(int32_t)(p5_lfo_wave(phase,p)*32768.0f);
}
static __attribute__((noinline)) void p5_mod_samples_run(p5_part_t *s,const uint8_t *p,uint32_t inc,float amount,float mix)
{
    void (*volatile run)(p5_part_t *,const uint8_t *,uint32_t,float,float)=amount==0.0f?p5_mod_zero:p5_mod_samples;
    run(s,p,inc,amount,mix);
}
#else
#define p5_mod_samples_run p5_mod_samples
#endif
static __attribute__((noinline)) void p5_cache_update(track_t *t,p5_part_t *s,const uint8_t *p)
{
    if(s->base_valid && !memcmp(s->input_key,p,55u) && !memcmp(s->base_e,t->p+P_E0,sizeof s->base_e))return;
    memcpy(s->input_key,p,55u);
    for(uint32_t k=0;k<55u;k++)s->value[k]=(uint8_t)p5_value(p,k);
    memcpy(s->base_e,t->p+P_E0,sizeof s->base_e);s->base_valid=1;
    const uint8_t *q=s->value;int curtis=!!p[P5_FILTER_REV];p5_render_params_t *c=&s->base;
    s->coarse_a=(clamp(q[P5_FREQ_A],0,96)/2-12)*16+t->p[P_E2]*16;
    s->coarse_b=(clamp(q[P5_FREQ_B],0,96)/2-12)*16+t->p[P_E3]*16;
    s->fixed_b=12*16+q[P5_FREQ_B]*108*16/127+t->p[P_E3]*16;
    s->fine_b=q[P5_FINE_B]*100/128;
    int32_t cut=q[P5_CUTOFF],res=clamp(q[P5_RESONANCE]+t->p[P_E1],0,127);
    c->cut=(float)(1618+cut*236+(curtis?0:(127-cut>66?66:127-cut)*38)+t->p[P_E0]*256)/256.0f;
    c->k=(float)(res*(curtis?19200:18800)/127)/4096.0f;
    c->filter_gain=(float)(32767-res*(curtis?100:45))/32768.0f;
    c->env_amount=(float)(q[P5_ENV_FILTER]*165)/256.0f;
    c->pa_env=(float)(q[P5_POLY_ENV]*85)/4096.0f;c->pa_b=(float)(q[P5_POLY_B]*35)/4096.0f;
    c->pf_env=(float)(q[P5_POLY_ENV]*226)/256.0f;c->pf_b=(float)(q[P5_POLY_B]*226)/256.0f;
    c->pw_env=(float)(q[P5_POLY_ENV]*64)/32768.0f;c->pw_b=(float)(q[P5_POLY_B]*258)/32768.0f;
    c->pwm_a=(float)(q[P5_PW_A]*258+t->p[P_E4]*256)/32768.0f;
    c->pwm_b=(float)(q[P5_PW_B]*258+t->p[P_E5]*256)/32768.0f;
    c->la=(float)(clamp(q[P5_LEVEL_A]+t->p[P_E6],0,127)*258)/32768.0f;
    c->lb=(float)(clamp(q[P5_LEVEL_B]+t->p[P_E7],0,127)*258)/32768.0f;c->ln=(float)(q[P5_NOISE]*258)/32768.0f;
    c->wheel=s->wheel;c->wheel_pitch=s->wheel_pitch;
}


static void p5_block(track_t *t)
{
    p5_part_t *s=p5_part_of(t);const uint8_t *p=p5_raw(t);
    if(!s)return;
    /* Raw-to-DSP clamping is part-wide; envelopes and all voices share it. */
    p5_cache_update(t,s,p);
    uint32_t inc=P5_LFO_INC[p5_value(p,P5_LFO_RATE)]/P5_OVERSAMPLE;
    uint32_t live=0;for(uint32_t i=0;i<NVOICE;i++)live|=t->v[i].active;
    if(!live){
        /* Keep the wheel clock and noise sequence exact while skipping
         * stateless modulation buffers that no voice can read. */
        if(!s->mod_noise)s->mod_noise=0x517953;
        for(uint32_t i=0;i<CTL*P5_OVERSAMPLE;i++)noise32(&s->mod_noise);
        s->lfo+=inc*(CTL*P5_OVERSAMPLE);
        s->lfo_value=(int32_t)(p5_lfo_wave(s->lfo,p)*32768.0f);return;
    }
    float amount=P5_AMOUNT[clamp(p5_value(p,P5_LFO_INITIAL)+t->mw+(p[P5_PRESS_LFO]?t->at:0),0,127)];
    void (*volatile run)(p5_part_t *,const uint8_t *,uint32_t,float,float)=p5_mod_samples_run;
    run(s,p,inc,amount,(float)p5_value(p,P5_WHEEL_MIX)*(1.0f/127.0f));
}


static inline __attribute__((always_inline)) float p5_filter_core(p5_voice_t *s, float input, float cutoff, float k, float gain, int curtis)
{
    cutoff=fm_clampf(cutoff,0.0f,127.0f);
    float g,g2,g3,g4,reciprocal;
    if(s->coeff_valid && cutoff==s->coeff_cut && k==s->coeff_k){
        g=s->coeff_g[0];g2=s->coeff_g[1];g3=s->coeff_g[2];g4=s->coeff_g[3];reciprocal=s->coeff_inv;
    }else{
        uint32_t i=(uint32_t)cutoff;g=P5_TPT_G[i];
        if(i<127u)g+=(P5_TPT_G[i+1u]-g)*(cutoff-(float)i);
        g2=g*g;g3=g2*g;g4=g3*g;
        reciprocal=1.0f/(1.0f+k*g4);
        s->coeff_g[0]=g;s->coeff_g[1]=g2;s->coeff_g[2]=g3;s->coeff_g[3]=g4;
        s->coeff_cut=cutoff;s->coeff_k=k;s->coeff_inv=reciprocal;s->coeff_valid=1;
    }
    float sigma=(1.0f-g)*(g3*s->z[0]+g2*s->z[1]+g*s->z[2]+s->z[3]);
    float u=p5_fast_softclip((input*gain-k*sigma)*reciprocal);
#define P5_STAGE(j, clip) do { \
    float delta=g*(u-s->z[j]); \
    float y=s->z[j]+delta; \
    s->z[j]=fm_clampf(y+delta,-1.83105469f,1.83105469f); \
    if(fm_fabsf(s->z[j])<1e-20f)s->z[j]=0.0f; \
    u=clip(y); \
} while(0)
#define P5_LINEAR(y) (y)
    if(curtis){P5_STAGE(0,P5_LINEAR);P5_STAGE(1,P5_LINEAR);P5_STAGE(2,P5_LINEAR);P5_STAGE(3,P5_LINEAR);}
    else {P5_STAGE(0,p5_fast_softclip);P5_STAGE(1,p5_fast_softclip);P5_STAGE(2,p5_fast_softclip);P5_STAGE(3,p5_fast_softclip);}
#undef P5_LINEAR
#undef P5_STAGE
    return p5_fast_softclip(u);
}
static float p5_filter(p5_voice_t *s,float input,float cutoff,float resonance,int curtis)
{
    return p5_filter_core(s,input,cutoff,resonance*(curtis?19200.0f:18800.0f)/(127.0f*4096.0f),
                         1.0f-resonance*(curtis?100.0f:45.0f)/32768.0f,curtis);
}
static inline __attribute__((always_inline)) float p5_wave(uint32_t phase, uint32_t inc, uint32_t pw, int saw, int pulse, int tri, float *triangle)
{
    if(!saw && !pulse && !tri)return 0.0f;
    float y=0.0f,a=p5_fast_osc_saw(phase,inc),square=0.0f;
    if(saw)y+=a*0.5f;
    if(pulse){square=(a-p5_fast_osc_saw(phase+pw,inc))*0.5f;y+=square;}
    if(tri){
        if(!pulse || pw!=0x80000000u)square=(a-p5_fast_osc_saw(phase+0x80000000u,inc))*0.5f;
        *triangle=fm_clampf(*triangle*(32767.0f/32768.0f)+square*(float)inc*(8.0f/4294967296.0f),-1.220703125f,1.220703125f);
        y+=*triangle*0.5f;
    }
    return y;
}
static inline __attribute__((always_inline)) float p5_sync_fraction(uint32_t distance,uint32_t inc)
{
    return inc ? fm_minf((float)distance/(float)inc,1.0f) : 0.0f;
}
static inline __attribute__((always_inline)) uint32_t p5_pw(float value)
{
    return (uint32_t)(fm_clampf(value,0.03125f,31743.0f/32768.0f)*4294967296.0f);
}
/* Exponential Poly-Mod, x in octaves; cap below Nyquist before conversion. */
static inline __attribute__((always_inline)) uint32_t p5_inc(uint32_t base,float x)
{
    if(!x)return base;
    float y=(float)base*p5_pitch_ratio(fm_clampf(x,-8.0f,6.0f));
    return (uint32_t)fm_clampf(y,1.0f,1932735232.0f);
}
static inline __attribute__((always_inline)) uint32_t p5_wheel_inc(uint32_t base,float ratio)
{
    if(ratio==1.0f)return base;
    return (uint32_t)fm_minf((float)base*ratio,1932735232.0f);
}
static  void p5_samples(p5_voice_t *restrict s,const uint8_t *restrict p,int32_t *restrict out,uint32_t n,const vmod_t *m,const p5_render_params_t *c)
{
    int32_t last=0;
    /* Oscillators do not depend on filter state. Separate the passes to
     * reduce register pressure while retaining each sample's arithmetic. */
    float inputs[CTL*P5_OVERSAMPLE],cuts[CTL*P5_OVERSAMPLE];
    uint32_t fixed_pw_b=p5_pw(c->pwm_b),fixed_pw_a=p5_pw(c->pwm_a);
    for(uint32_t i=0;i<n;i++){
        float time=(float)i*(1.0f/CTL);
        float fe=c->f0+(c->f1-c->f0)*time;
        for(uint32_t os=0;os<P5_OVERSAMPLE;os++){
            float noise=(float)(noise32(&s->noise)>>8)*(1.0f/16777216.0f)-0.5f;
            float lfo=c->wheel[i*P5_OVERSAMPLE+os],wheel_pitch=c->wheel_pitch[i*P5_OVERSAMPLE+os];
            uint32_t db=p[P5_WHEEL_FREQ_B]?p5_wheel_inc(c->ib,wheel_pitch):c->ib;
            float b=p5_wave(s->phase[1],db,(p[P5_WHEEL_PW_B]?p5_pw(c->pwm_b+lfo):fixed_pw_b),p[P5_SAW_B],p[P5_PULSE_B],p[P5_TRI_B],&s->triangle);
            float bn=b*2.0f;
            uint32_t da=p[P5_POLY_FREQ]?p5_inc(c->ia,fe*c->pa_env+bn*c->pa_b):c->ia;
            if(p[P5_WHEEL_FREQ_A])da=p5_wheel_inc(da,wheel_pitch);
            uint32_t pw=!(p[P5_POLY_PW] || p[P5_WHEEL_PW_A])?fixed_pw_a:p5_pw(c->pwm_a+(p[P5_POLY_PW]?fe*c->pw_env+b*c->pw_b:0.0f)+(p[P5_WHEEL_PW_A]?lfo:0.0f));
            float unused=0.0f;
            float a=p5_wave(s->phase[0],da,pw,p[P5_SAW_A],p[P5_PULSE_A],0,&unused)+s->sync_tail;
            s->sync_tail=0.0f;
            uint32_t nb=s->phase[1]+db,na=s->phase[0]+da;
            if(p[P5_SYNC] && nb<s->phase[1] && db){
                float frac=p5_sync_fraction(0u-s->phase[1],db),remain=1.0f-frac;
                uint32_t at=s->phase[0]+(uint32_t)((float)da*frac);
                float before=p5_wave(at,da,pw,p[P5_SAW_A],p[P5_PULSE_A],0,&unused);
                float after=p5_wave(0,da,pw,p[P5_SAW_A],p[P5_PULSE_A],0,&unused);
                float jump=(after-before)*0.5f;
                a+=jump*remain*remain;s->sync_tail=-jump*frac*frac;
                na=(uint32_t)((float)da*remain);
            }
            s->phase[0]=na;s->phase[1]=nb;
            float x=a*c->la+b*c->lb+noise*c->ln;
            float fc=c->cut+fe*c->filter_velocity*c->env_amount;
            if(p[P5_POLY_FILTER])fc+=fe*c->pf_env+bn*c->pf_b;
            if(p[P5_WHEEL_FILTER])fc+=lfo*112.0f;
            inputs[i*P5_OVERSAMPLE+os]=p5_fast_softclip(x);
            cuts[i*P5_OVERSAMPLE+os]=fc;
        }
    }
    for(uint32_t i=0;i<n;i++){
        float time=(float)i*(1.0f/CTL);
        float ae=c->a0+(c->a1-c->a0)*time,sum=0.0f;
        for(uint32_t os=0;os<P5_OVERSAMPLE;os++)
            sum+=p5_filter_core(s,inputs[i*P5_OVERSAMPLE+os],cuts[i*P5_OVERSAMPLE+os],c->k,c->filter_gain,!!p[P5_FILTER_REV]);
        sum*=1.0f/P5_OVERSAMPLE;
        float gain=ae*c->amp_velocity*(1.0f+(float)s->amp_drift/32768.0f);
        float amp=((float)m->amp0+(float)(m->amp1-m->amp0)*time)*(1.0f/32768.0f);
        last=(int32_t)(sum*gain*amp*(2.0f*VOICE_FS));out[i]+=last;
    }
    s->last_pcm=last;
}

#define P5_DC_K 1072976913                       /* (1 - 2 pi 5 / FS) << 30 */
_Static_assert(FS == 44100, "P5_DC_K: the sample rate");
static __attribute__((noinline)) void p5_dc_samples(p5_part_t *P,int32_t *out,uint32_t n)
{
    int32_t x1=P->dc_x1,y=P->dc_y1;
    for(uint32_t i=0;i<n;i++){
        int32_t x=out[i];
        y=(int32_t)((int64_t)(x-x1)*256+(((int64_t)y*P5_DC_K)>>30));
        x1=x;
        out[i]=(y+128)>>8;
    }
    P->dc_x1=x1;P->dc_y1=y;
}
static void p5_post(track_t *t,int32_t *out,uint32_t n,uint32_t nr)
{
#if MELODEE_DUAL_CORE
    p5_join();
#endif
    p5_part_t *P=p5_part_of(t);
    if(!P)return;
    if(!nr){P->dc_x1=P->dc_y1=0;return;}
    void (*volatile run)(p5_part_t *,int32_t *,uint32_t)=p5_dc_samples;
    run(P,out,n);
}

/* XIP stalls dominated the first hardware run. This bounded hot path uses
 * the existing RAMTEXT region; startup copies it before audio starts. */


static void p5_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    p5_voice_t *s=p5_voice(t,v);
    p5_part_t *part=p5_part_of(t);
    const uint8_t *p=p5_raw(t);
    if (!s || !part) return;
    /* A budget victim is already inactive when the common renderer delivers
     * its final fade block. Fade its last PCM sample to zero instead of running
     * an extra complete Prophet voice alongside the replacement track. This
     * keeps the first sample continuous and ends exactly at zero. Engine-switch
     * fades and active native releases continue through the full synth. */
    if(!v->active && !m->amp1){
#if MELODEE_DUAL_CORE
        p5_join();
#endif
        if(n>1u){
            int32_t step=s->last_pcm/(int32_t)(n-1u);
            for(uint32_t i=0;i<n-1u;i++)out[i]+=s->last_pcm-step*(int32_t)i;
        }
        s->last_pcm=0;return;
    }
    if(!part->base_valid)p5_cache_update(t,part,p);
    const uint8_t *q=part->value;
    float f0=s->filter_prev, a0=s->amp_prev;
    int curtis=!!p[P5_FILTER_REV];
    float f1=p5_env_tick(&s->filter,v->gate,p,P5_ATTACK_FILTER,P5_DECAY_FILTER,P5_SUSTAIN_FILTER,P5_RELEASE_FILTER,s->env_drift,q,!curtis,0u);
    float a1=p5_env_tick(&s->amp,v->gate,p,P5_ATTACK_AMP,P5_DECAY_AMP,P5_SUSTAIN_AMP,P5_RELEASE_AMP,s->env_drift,q,0,0u);
    s->filter_prev=f1; s->amp_prev=a1;
    int32_t glide=0;
    if(p[P5_GLIDE]){
        int32_t target=v->pitch16,d=target-s->glide_pitch;
        int32_t step=(int32_t)(ENV_LIN[q[P5_GLIDE]]>>14);if(step<1)step=1;
        s->glide_pitch+=clamp(d,-step,step);glide=s->glide_pitch-v->pitch_cur;
    }else s->glide_pitch=v->pitch16;
    /* Keyed coarse tuning has semitone detents, with adjacent raw values
     * selecting the same detent (24/25 are both the C1 anchor). Its four
     * octaves end at raw 96. B's keyboard-off knob instead spans nine octaves
     * continuously. Only the rendered pitch is quantized; patch bytes stay exact. */
    int32_t pitch_a=m->pitch16+glide+part->coarse_a;
    int32_t pitch_b=p[P5_KEY_B]?m->pitch16+glide+part->coarse_b:part->fixed_b;
    uint32_t ia = cents_inc(pitch_a, s->drift, m->fine) / P5_OVERSAMPLE;
    uint32_t ib = cents_inc(pitch_b, part->fine_b-s->drift, m->fine) / P5_OVERSAMPLE;
    /* Lo Freq drops B seven octaves: Pickle Pincher's keyboard-off B (raw 48,
     * 173 Hz) moves its filter at the demo's 1.35 Hz (ten octaves: 0.17 Hz). */
    if (p[P5_LOW_B]) ib >>= 7;
    int32_t filter_velocity=p[P5_VEL_FILTER] ? v->mvel*258 : 32767;
    int32_t amp_velocity=p[P5_VEL_AMP] ? v->mvel*258 : 32767;
    /* Cutoff in Q8 steps of the coefficient table (14.02 per octave, 30 Hz
     * at 0). Fitted to Rev-4 recordings: the Curtis knob puts the lowest C
     * (MIDI 36) near 870 Hz * 2^((raw-67)/15.2); SSI sits ~0.7 octave higher
     * below the middle of the knob, converging at the top. */
    int32_t cut=m->cutoff+s->filter_drift;
    cut+=(m->pitch16-36*16)*clamp(p[P5_KEY_FILTER],0,2)*P5_KEYTRACK_HALF_Q7/128;
    if(p[P5_PRESS_FILTER])cut+=t->at*96;
    const p5_render_params_t *base=&part->base;
    float width_mod=(float)(m->shape-(64<<8))/32768.0f;
    const p5_render_params_t c={f0,a0,f1,a1,base->cut+(float)cut/256.0f,base->k,base->filter_gain,
        (float)filter_velocity/32768.0f,(float)amp_velocity/32768.0f,base->env_amount,
        base->pa_env,base->pa_b,base->pf_env,base->pf_b,base->pw_env,base->pw_b,
        base->pwm_a+width_mod,base->pwm_b+width_mod,base->la,base->lb,base->ln,
        ia,ib,part->wheel,part->wheel_pitch};
    p5_samples(s,p,out,n,m,&c);
}

/* ---- the engine */
#define P5P(name, tag, mono) {name, {0, 0, 0, 0, 0, 0, 0, 0}, {0, 0, 127, 0}, 0, mono, FX(0, 0, 0, 0), TAG(tag)}
#define P5B(nm) P5P(nm, PT_KEYS, 0),
static const preset_t PRO5_PRESETS[P5_NALL] = {
    P5P("P5 INIT", PT_LEAD, 0),
    P5P("P5 SYNC LEAD", PT_LEAD, 1),
    P5P("P5 BRASS", PT_KEYS, 0),
    P5P("P5 STRINGS", PT_PAD, 0),
    P5P("P5 BELL", PT_PLUCK, 0),
    P5P("P5 FUNK BASS", PT_BASS, 1),
    P5P("P5 UNI LEAD", PT_LEAD, 1),
    P5P("P5 PWM KEYS", PT_KEYS, 0),
    P5P("P5 SWEEP", PT_FX, 0),
    PRO5_BANK_LIST(P5B)
};
static const engine_t ENG_PRO5 = {
    .name = "PRO5",
    .page_title = {"FILTER", "LEVEL"},
    .edit = {
        {"CUTOFF", 0, -63, 63, 0, F_INT, 0},
        {"RES", 0, -63, 63, 0, F_INT, 0},
        {"TUNE A", 0, -24, 24, 0, F_SEMI, 0},
        {"TUNE B", 0, -24, 24, 0, F_SEMI, 0},
        {"PW A", 0, -63, 63, 0, F_INT, 0},
        {"PW B", 0, -63, 63, 0, F_INT, 0},
        {"LEVEL A", 0, -63, 63, 0, F_INT, 0},
        {"LEVEL B", 0, -63, 63, 0, F_INT, 0},
    },
    .presets = PRO5_PRESETS,
    .npresets = P5_NALL,
    .poly = P5_POLY,
    .ownenv = 1,
    .note_on = p5_note_on,
    .render = p5_render,
    .done = p5_done,
    .block = p5_block,
    .post = p5_post,
    .knob = {P_E0, P_E1, P_E6, P_E7},
    .seed = p5_seed,
    .xedit = P5_X,
    .xtitle = P5_XT,
    .nx = NXSLOT,
};
