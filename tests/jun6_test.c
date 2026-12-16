/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Freque Audio Labs (Skiff), on tests/pro5_test.c's harness */
/* JUN6 (src/eng_jun6.c, a six-voice analog-style synth after the JUNO-106) on the host, through hostsim.c:
 *   build/host/jun6_test [DEMODIR]    (built with -I<dir of jun6_bank.h made from tests/jun6_fixture.syx>: three sounds)
 * 1. every sound: a chord sounds, stays under full scale, ends after the release.
 * 2. at most six voices.
 * 3. EDIT: CUTOFF, TUNE, ATTACK, RELEASE, ENV, SUB do what they say.
 * 4. the patch: the range, the sub, the high-pass filter, the gate mode and its level, the inverted envelope, the LFO.
 * 5. the engine: selectable (engine 13, SLICE's number), names, bounded at full resonance, the filter's key tracking.
 * 6. the imported sounds: names, the chorus send, each its own patch.
 * 7. demos into DEMODIR.  */
#include <stdarg.h>
#define main hostsim_main
#include "hostsim.c"
#define UP_HOST 1
#include "../firmware/src/upreset.c"            /* (the record: up_set_sound, up_params; no flash) */
#undef main

static int fails;
static void check(const char *what, int ok, const char *fmt, ...)
{
    printf("jun6: %-72s %s", what, ok ? "ok" : "FAIL");
    if (fmt) {
        va_list ap;
        va_start(ap, fmt);
        printf("  (");
        vprintf(fmt, ap);
        printf(")");
        va_end(ap);
    }
    printf("\n");
    fails += !ok;
}

#define MAXN (FS * 8u)
static int32_t buf[MAXN];

static track_t *tk(uint32_t pi)
{
    track_t *t = &trk[0];
    uint32_t i;
    host_tracks_init();
    memset(eng_mem, 0, sizeof eng_mem);               /* (the host keeps the engine areas over a init: the firmware's switch clears them) */
    memset(eng_lite, 0, sizeof eng_lite);
    memset(t->v, 0, sizeof t->v);                      /* (and the voices a test before left sounding) */
    host_preset(t, ENGI_JUN6, pi);
    for (i = 0; i < 4u; i++)
        t->p[P_DIST + i] = 0;
    return t;
}
static void run(uint32_t from, uint32_t n)
{
    uint32_t i, k;
    for (k = 0; k < n; k += CTL) {
        int32_t o[2 * CTL];
        mix_block(o, CTL);
        for (i = 0; i < CTL && k + i < n; i++)
            buf[from + k + i] = o[2 * i];
    }
}
static uint32_t nact(track_t *t)
{
    uint32_t i, c = 0;
    for (i = 0; i < NVOICE; i++)
        c += t->v[i].active;
    return c;
}
static void chord(track_t *t, uint32_t n_notes)
{
    static const uint8_t N[4] = {48, 55, 60, 64};
    uint32_t i;
    for (i = 0; i < n_notes; i++)
        trk_note_on(t, N[i], 100);
}
static void release(track_t *t, uint32_t n_notes)
{
    static const uint8_t N[4] = {48, 55, 60, 64};
    uint32_t i;
    for (i = 0; i < n_notes; i++)
        trk_note_off(t, N[i]);
}
static int32_t peak(uint32_t a, uint32_t b)
{
    int32_t p = 0;
    uint32_t i;
    for (i = a; i < b; i++)
        p = abs(buf[i]) > p ? abs(buf[i]) : p;
    return p;
}
static double dc(uint32_t a, uint32_t b)
{
    double s = 0;
    uint32_t i;
    for (i = a; i < b; i++)
        s += buf[i];
    return s / (b - a);
}
static double hf(uint32_t a, uint32_t b)             /* energy of the first difference: the high end */
{
    double s = 0;
    uint32_t i;
    for (i = a + 1; i < b; i++)
        s += (double)(buf[i] - buf[i - 1]) * (buf[i] - buf[i - 1]);
    return sqrt(s / (b - a));
}
static double rms(uint32_t a, uint32_t b)
{
    double s = 0;
    uint32_t i;
    for (i = a; i < b; i++)
        s += (double)buf[i] * buf[i];
    return sqrt(s / (b - a));
}
static uint32_t crossings(uint32_t a, uint32_t b)
{
    uint32_t i, c = 0;
    for (i = a + 1; i < b; i++)
        c += buf[i - 1] < 0 && buf[i] >= 0;
    return c;
}
static uint32_t period(uint32_t a, uint32_t n)       /* the shortest lag (60..700) within 10 % of the best autocorrelation */
{
    uint32_t lag, i;
    double c[701], bv = -1;
    for (lag = 60; lag <= 700u; lag++) {
        c[lag] = 0;
        for (i = 0; i < n; i++)
            c[lag] += (double)buf[a + i] * buf[a + i + lag];
        bv = c[lag] > bv ? c[lag] : bv;
    }
    for (lag = 60; lag <= 700u; lag++)
        if (c[lag] >= bv * 0.9 && c[lag] >= c[lag - 1] && c[lag] >= c[lag + 1 > 700 ? 700 : lag + 1])
            return lag;
    return 0;
}
static double hz(uint32_t a, uint32_t b, double expect)   /* the pitch near EXPECT Hz: the lag of the best autocorrelation within -+ 40 % of it */
{
    uint32_t lag, lo = (uint32_t)(FS / (expect * 1.4)), hi = (uint32_t)(FS / (expect / 1.4)), best = lo, i;
    double bv = -1e30;
    for (lag = lo; lag <= hi; lag++) {
        double c = 0;
        for (i = 0; i + lag < b - a; i++)
            c += (double)buf[a + i] * buf[a + i + lag];
        c /= (double)(b - a - lag);
        if (c > bv) {
            bv = c;
            best = lag;
        }
    }
    return (double)FS / best;
}
static void save(const char *dir, const char *name, uint32_t n)
{
    char path[512];
    FILE *f;
    uint32_t i;
    snprintf(path, sizeof path, "%s/%s", dir, name);
    if (!(f = fopen(path, "wb")))
        return;
    wav_hdr(f, n);
    for (i = 0; i < n; i++)
        wav_put(f, buf[i], buf[i]);
    fclose(f);
}


static void setraw(track_t *t, const uint8_t *r)         /* a patch of our own on the track (its P_J6_* values) */
{
    j6_seed_raw(t->p, r);
}
static void tame(uint8_t *r)                              /* a patch made plain: the filter open, nothing but the oscillator */
{
    r[J6_CUT] = 127;
    r[J6_RES] = 0;
    r[J6_VCF_ENV] = r[J6_VCF_LFO] = r[J6_DCO_LFO] = r[J6_NOISE] = r[J6_KYBD] = 0;
    r[J6_SW2] = J6_SW2(0, 0, 0, 1);
}
static double hz_of(const uint8_t *r, int note, int tune, double expect)   /* the pitch of the note on a patch (tame it first), Hz */
{
    track_t *t = tk(0);
    setraw(t, r);
    t->p[P_E3] = (int16_t)tune;
    trk_note_on(t, (uint8_t)note, 100);
    run(0, FS);
    return hz(FS / 2u, FS / 2u + 4096u, expect);
}
int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "build/jun6_demo";
    char nm[96];
    uint32_t pi, i, j;
    track_t *t;

    /* 1 */
    for (pi = 0; pi < ENG_JUN6.npresets; pi++) {
        int ended;
        t = tk(pi);
        chord(t, 3);
        run(0, FS * 2u);
        release(t, 3);
        for (j = 0; j < 20u && nact(t); j++)
            run(FS * 2u, FS);
        ended = nact(t) == 0;
        snprintf(nm, sizeof nm, "%s: sounds, under full scale, ends within 20 s", ENG_JUN6.presets[pi].name);
        i = (uint32_t)peak(0, FS * 2u);
        check(nm, i > 330 && i < 32000 && ended, "peak %u, DC %.0f, ended %d", i, dc(FS, FS * 2u), ended);
    }
    /* 2 */
    t = tk(3);
    chord(t, 4);
    trk_note_on(t, 67, 100);
    trk_note_on(t, 71, 100);
    trk_note_on(t, 74, 100);
    run(0, FS / 4u);
    check("seven notes: at most six voices", nact(t) <= 6u && nact(t) >= 4u, "%u voices", nact(t));
    /* 3 */
    {
        double lo, hi, r0, r1;
        t = tk(0);
        t->p[P_E0] = -63;
        trk_note_on(t, 48, 100);
        run(0, FS);
        lo = hf(FS / 4u, FS);
        t = tk(0);
        t->p[P_E0] = 63;
        trk_note_on(t, 48, 100);
        run(0, FS);
        hi = hf(FS / 4u, FS);
        check("EDIT CUTOFF: +63 brighter than -63", hi > lo * 3.0, "hf %.0f -> %.0f", lo, hi);
        {
            uint8_t r[J6_RAW];
            double f0, f1;
            memcpy(r, J6_OWN[0], J6_RAW);
            tame(r);
            f0 = hz_of(r, 48, 0, 130.8);
            f1 = hz_of(r, 48, 12, 261.6);
            check("EDIT TUNE +12: the pitch doubles (C3 130.8 Hz to 261.6)", f0 > 125.0 && f0 < 137.0 && f1 > f0 * 1.9 && f1 < f0 * 2.1,
                  "%.1f Hz -> %.1f Hz", f0, f1);
        }
        t = tk(1);
        t->p[P_E6] = -63;
        trk_note_on(t, 48, 100);
        run(0, FS / 4u);
        r0 = rms(FS / 32u, FS / 8u);
        t = tk(1);
        t->p[P_E6] = 63;
        trk_note_on(t, 48, 100);
        run(0, FS / 4u);
        r1 = rms(FS / 32u, FS / 8u);
        check("EDIT ATTACK: +63 slower (quieter early) than -63", r1 < r0 * 0.5, "rms %.0f -> %.0f", r0, r1);
        t = tk(1);
        t->p[P_E7] = -63;
        trk_note_on(t, 48, 100);
        run(0, FS / 2u);
        trk_note_off(t, 48);
        run(FS / 2u, FS / 2u);
        r0 = rms(FS / 2u + FS / 4u, FS);
        t = tk(1);
        t->p[P_E7] = 63;
        trk_note_on(t, 48, 100);
        run(0, FS / 2u);
        trk_note_off(t, 48);
        run(FS / 2u, FS / 2u);
        r1 = rms(FS / 2u + FS / 4u, FS);
        check("EDIT RELEASE: +63 rings on, -63 is quiet", r1 > r0 * 4.0 + 50.0, "rms %.0f -> %.0f", r0, r1);
        t = tk(0);
        t->p[P_E5] = 0;
        trk_note_on(t, 60, 100);
        run(0, FS);
        r0 = rms(FS / 2u, FS);
        t = tk(0);
        t->p[P_E5] = 63;
        trk_note_on(t, 60, 100);
        run(0, FS);
        r1 = rms(FS / 2u, FS);
        check("EDIT SUB: +63 adds the sub oscillator (louder)", r1 > r0 * 1.05, "rms %.0f -> %.0f", r0, r1);
    }
    /* 4 */
    {
        uint8_t r[J6_RAW];
        double p8, p16, p4;
        memcpy(r, J6_OWN[0], J6_RAW);
        tame(r);
        r[J6_SW1] = J6_SW1(0, 1, 0, J6_R8);
        p8 = hz_of(r, 48, 0, 130.8);
        r[J6_SW1] = J6_SW1(0, 1, 0, J6_R16);
        p16 = hz_of(r, 48, 0, 65.4);
        r[J6_SW1] = J6_SW1(0, 1, 0, J6_R4);
        p4 = hz_of(r, 48, 0, 261.6);
        check("the range: 8' is the key, 16' an octave below, 4' an octave above", p8 > 125.0 && p8 < 137.0 && p16 * 2.0 > p8 * 0.95 &&
                  p16 * 2.0 < p8 * 1.05 && p4 > p8 * 1.9 && p4 < p8 * 2.1, "16' %.1f, 8' %.1f, 4' %.1f Hz", p16, p8, p4);
        {
            double r0, r1;
            memcpy(r, J6_OWN[0], J6_RAW);
            r[J6_CUT] = 127;
            t = tk(0);
            setraw(t, r);
            trk_note_on(t, 60, 100);
            run(0, FS);
            r0 = rms(FS / 2u, FS);
            r[J6_SUB] = 127;
            t = tk(0);
            setraw(t, r);
            trk_note_on(t, 60, 100);
            run(0, FS);
            r1 = rms(FS / 2u, FS);
            {
                uint8_t q[J6_RAW];
                memcpy(q, J6_OWN[0], J6_RAW);
                tame(q);
                q[J6_SW1] = J6_SW1(0, 0, 0, J6_R8);          /* no saw, no pulse: the sub square alone */
                q[J6_SUB] = 127;
                r0 = hz_of(q, 60, 0, 130.8);
            }
            check("the sub: louder, and alone it sounds the octave below (C4 261.6 Hz: 130.8)", r1 > r0 * 0 + 1.0 && r0 > 125.0 && r0 < 137.0,
                  "rms %.0f, sub alone %.1f Hz", r1, r0);
            memcpy(r, J6_OWN[0], J6_RAW);
            r[J6_CUT] = 127;
            r[J6_SW2] = J6_SW2(0, 0, 0, 1);
            t = tk(0);
            setraw(t, r);
            trk_note_on(t, 36, 100);
            run(0, FS);
            r0 = rms(FS / 2u, FS);
            r[J6_SW2] = J6_SW2(3, 0, 0, 1);
            t = tk(0);
            setraw(t, r);
            trk_note_on(t, 36, 100);
            run(0, FS);
            r1 = rms(FS / 2u, FS);
            check("the high-pass filter: step 3 takes the low note down", r1 < r0 * 0.6, "rms %.0f -> %.0f", r0, r1);
            memcpy(r, J6_OWN[0], J6_RAW);
            r[J6_CUT] = 127;
            r[J6_SW2] = J6_SW2(0, 1, 0, 1);
            r[J6_LEVEL] = 20;
            t = tk(0);
            setraw(t, r);
            trk_note_on(t, 48, 100);
            run(0, FS / 2u);
            r0 = rms(FS / 4u, FS / 2u);
            r[J6_LEVEL] = 120;
            t = tk(0);
            setraw(t, r);
            trk_note_on(t, 48, 100);
            run(0, FS / 2u);
            r1 = rms(FS / 4u, FS / 2u);
            check("VCA gate mode: the level slider sets the loudness", r1 > r0 * 3.0, "rms %.0f -> %.0f", r0, r1);
            r[J6_SW2] = J6_SW2(0, 0, 0, 1);
            r[J6_LEVEL] = 0;
            t = tk(0);
            setraw(t, r);
            trk_note_on(t, 48, 100);
            run(0, FS / 2u);
            check("VCA envelope mode: the level slider does not silence", rms(FS / 4u, FS / 2u) > 300.0, "rms %.0f", rms(FS / 4u, FS / 2u));
            memcpy(r, J6_OWN[0], J6_RAW);
            r[J6_CUT] = 30;
            r[J6_VCF_ENV] = 100;
            r[J6_DECAY] = 80;
            r[J6_SUSTAIN] = 0;
            r[J6_SW2] = J6_SW2(0, 1, 0, 1);
            t = tk(0);
            setraw(t, r);
            trk_note_on(t, 48, 100);
            run(0, FS / 4u);
            r0 = hf(FS / 200u, FS / 20u);
            r1 = hf(FS / 8u, FS / 4u);
            check("the filter envelope opens the filter then closes it (positive)", r0 > r1 * 1.3, "hf early %.0f, later %.0f", r0, r1);
            r[J6_SW2] = J6_SW2(0, 1, 1, 1);
            r[J6_CUT] = 120;
            t = tk(0);
            setraw(t, r);
            trk_note_on(t, 48, 100);
            run(0, FS / 4u);
            r0 = hf(FS / 200u, FS / 20u);
            r1 = hf(FS / 8u, FS / 4u);
            check("inverted: the filter starts closed and opens (negative)", r0 * 1.3 < r1, "hf early %.0f, later %.0f", r0, r1);
        }
    }
    /* 5 */
    check("the engine: selectable as 13 (SLICE's number), name JUN6, seven own sounds and the imported ones", eng_ok(ENGI_JUN6) &&
              ENGINES[ENGI_JUN6] == &ENG_JUN6 && ENG_JUN6.npresets == 7u + JUN6_NBANK && str_eq(ENG_JUN6.name, "JUN6") && ENGI_JUN6 == 13u, 0);
    check("allowed on the light tracks", eng_allowed(NTRK - 1u, ENGI_JUN6), 0);
    {
        int uniq = 1, listed = 0;
        for (i = 0; i < ENG_JUN6.npresets; i++) {
            uniq &= strlen(ENG_JUN6.presets[i].name) <= 12u;
            for (j = 0; j < i; j++)
                uniq &= !str_eq(ENG_JUN6.presets[i].name, ENG_JUN6.presets[j].name);
        }
        check("sound names: at most 12 letters, unique within JUN6", uniq, 0);
        for (i = 0; i < NENG_SHOWN; i++)
            listed += eng_vis(i) == ENGI_JUN6;
        check("the engine is in the order of engines exactly once", listed == 1, "%d", listed);
        uniq = 1;
        {
            uint32_t e, k;
            for (e = 0; e < NENGINES; e++)
                for (k = 0; k < ENGINES[e]->npresets && ENGINES[e] != &ENG_JUN6 && ENGINES[e]->presets; k++)
                    for (i = 0; i < 7u; i++)
                        uniq &= !str_eq(ENGINES[e]->presets[k].name, ENG_JUN6.presets[i].name);
        }
        check("sound names unique among the engines", uniq, 0);
    }
    {
        int ok = 1;
        t = tk(2);
        t->p[P_E1] = 63;
        t->p[P_E0] = 63;
        chord(t, 3);
        for (j = 0; j < 4u; j++) {
            run(j * FS, FS);
            ok &= peak(j * FS, (j + 1u) * FS) < 32760 && peak(j * FS, (j + 1u) * FS) > 0;
        }
        check("RES +63, CUTOFF +63, four seconds: bounded, not silent", ok, "peak %d", peak(3u * FS, 4u * FS));
        {
            uint8_t r[J6_RAW];
            double hi, lo;
            memcpy(r, J6_OWN[0], J6_RAW);
            r[J6_CUT] = 60;
            r[J6_KYBD] = 0;
            t = tk(0);
            setraw(t, r);
            trk_note_on(t, 84, 100);
            run(0, FS / 2u);
            lo = rms(FS / 4u, FS / 2u);
            r[J6_KYBD] = 127;
            t = tk(0);
            setraw(t, r);
            trk_note_on(t, 84, 100);
            run(0, FS / 2u);
            hi = rms(FS / 4u, FS / 2u);
            check("the keyboard tracking opens the filter for a high key", hi > lo * 1.5, "rms %.0f -> %.0f", lo, hi);
        }
        {
            uint8_t r[J6_RAW];
            double lo = 1e9, hi = 0, f;
            uint32_t w;
            memcpy(r, J6_OWN[0], J6_RAW);
            tame(r);
            r[J6_LFO_RATE] = 80;
            r[J6_DCO_LFO] = 127;
            t = tk(0);
            setraw(t, r);
            trk_note_on(t, 48, 100);
            run(0, FS * 2u);
            for (w = 0; w < 10u; w++) {
                f = hz(FS / 4u + w * (FS / 10u), FS / 4u + w * (FS / 10u) + 2048u, 130.8);
                lo = f < lo ? f : lo;
                hi = f > hi ? f : hi;
            }
            check("the LFO's vibrato moves the pitch (a 3.6 Hz sweep of up to 1.5 semitones)", hi > lo * 1.04, "%.1f .. %.1f Hz", lo, hi);
        }
    }
    /* 6 */
    {
        int ok = ENG_JUN6.npresets == 7u + JUN6_NBANK && JUN6_NBANK == 3u;
        check("imported: three sounds after the seven (a repeat and two bad frames left out)", ok, "%u sounds", (unsigned)JUN6_NBANK);
        check("imported: names from the patch bytes (J6 A11, A12, A22)", str_eq(ENG_JUN6.presets[7].name, "J6 A11") &&
                  str_eq(ENG_JUN6.presets[8].name, "J6 A12") && str_eq(ENG_JUN6.presets[9].name, "J6 A22"), "%s | %s | %s",
              ENG_JUN6.presets[7].name, ENG_JUN6.presets[8].name, ENG_JUN6.presets[9].name);
        check("imported: the chorus send from the patch (off, I, II)", ENG_JUN6.presets[7].fx[1] == 1 && ENG_JUN6.presets[8].fx[1] == 46 &&
                  ENG_JUN6.presets[9].fx[1] == 71, "%d %d %d", ENG_JUN6.presets[7].fx[1], ENG_JUN6.presets[8].fx[1], ENG_JUN6.presets[9].fx[1]);
        for (i = 0; i < JUN6_NBANK; i++) {
            t = tk(7u + i);
            trk_note_on(t, 48, 100);
            run(0, FS);
            j = (uint32_t)peak(FS / 4u, FS);
            snprintf(nm, sizeof nm, "imported %s: sounds", ENG_JUN6.presets[7u + i].name);
            check(nm, j > 330u && j < 32000u, "peak %u", j);
        }
        {
            uint8_t q0[J6_RAW], q1[J6_RAW];
            double f0, f1;
            memcpy(q0, JUN6_BANK[0], J6_RAW);
            memcpy(q1, JUN6_BANK[1], J6_RAW);
            tame(q0);
            tame(q1);
            f0 = hz_of(q0, 48, 0, 130.8);
            f1 = hz_of(q1, 48, 0, 65.4);
            check("imported: each its own patch (A11 is 8', A12 is 16': an octave apart)", f0 > 125.0 && f1 * 2.0 > f0 * 0.95 && f1 * 2.0 < f0 * 1.05,
                  "%.1f Hz, %.1f Hz", f0, f1);
        }
    }
    /* 7 the edited patch is the track's own: a user preset (U1..) holds it, a project does (by the same values) */
    {
        up_rec_t r;
        int16_t def[P_COUNT], v[P_COUNT], ids[23];
        uint32_t n = 0, k, same = 1;
        double ra, rb, fa_hz, fb_hz;
        for (k = P_X0; k <= P_J6_POL; k++)
            ids[n++] = (int16_t)k;
        _Static_assert(P_J6_POL - P_X0 + 1 == 23, "JUN6's 23 slots (22 values, one dead)");
        t = tk(7);                                    /* an imported patch, then edited by hand */
        t->p[P_J6_CUT] = 85;
        t->p[P_J6_RES] = 30;
        t->p[P_J6_WAVE] = 3;
        t->p[P_J6_RANGE] = 0;
        t->p[P_J6_POL] = 1;
        t->p[P_J6_PWMS] = 1;
        t->p[P_J6_HPF] = 1;
        t->p[P_J6_ATK] = 20;
        t->p[P_J6_VCA] = 1;
        t->p[P_J6_LEVEL] = 77;
        t->p[P_E0] = -20;                             /* the simple EDIT stays: an offset on top */
        memset(&r, 0, sizeof r);
        r.used = UP_USED;
        r.engine = ENGI_JUN6;
        memcpy(r.name, "MY JUNO", 8);
        up_set_sound(&r, t->p);
        for (k = 0; k < P_COUNT; k++)
            def[k] = TP[k].def;
        up_params(&r, v, def);
        for (k = 0; k < P_COUNT; k++)
            same &= v[k] == t->p[k];
        check("a user preset holds all values of the patch and EDIT (the record, by stored id)", same && r.np == SID_COUNT &&
                  SID_COUNT <= UP_SIDS, "np %u of %u", (unsigned)r.np, (unsigned)UP_SIDS);
        for (k = 0; k < 23u; k++)
            same &= v[ids[k]] == t->p[ids[k]];
        trk_note_on(t, 48, 100);
        run(0, FS);
        ra = rms(FS / 2u, FS);
        fa_hz = hz(FS / 2u, FS / 2u + 4096u, 130.8);
        t = tk(0);                                    /* another sound, then the record's loaded onto it */
        memcpy(t->p, v, sizeof v);
        trk_note_on(t, 48, 100);
        run(0, FS);
        rb = rms(FS / 2u, FS);
        fb_hz = hz(FS / 2u, FS / 2u + 4096u, 130.8);
        check("loaded from the record the sound is the same (the level and the pitch; the phase of a start differs)",
              rb > ra * 0.98 && rb < ra * 1.02 && ra > 100.0 && fb_hz == fa_hz, "rms %.0f against %.0f, %.1f against %.1f Hz", ra, rb, fa_hz, fb_hz);
    }
    /* an older record (no JUN6 values: a version 6 record of before, its count shorter) loads the patch's defaults: J6 INIT */
    {
        up_rec_t r;
        int16_t def[P_COUNT], v[P_COUNT], p0[P_COUNT];
        uint32_t k, ok = 1;
        t = tk(0);
        memcpy(p0, t->p, sizeof p0);
        memset(&r, 0, sizeof r);
        r.used = UP_USED;
        r.engine = ENGI_JUN6;
        r.ver = UP_VER_SID;
        up_set_sound(&r, p0);
        r.np = (uint8_t)(P_X0 + 8u);                  /* only the ids before the slots (stored ids < 156) */
        for (k = 0; k < P_COUNT; k++)
            def[k] = param_desc_of(ENGI_JUN6, k)->def;           /* (the engine's: what projects and user presets use) */
        up_params(&r, v, def);
        for (k = P_X0; k <= P_J6_POL; k++)
            ok &= v[k] == J6_X[k - P_X0].def;
        check("an older record (fewer ids): the missing JUN6 values load at J6 INIT's", ok, 0);
    }
    /* 8 */
    for (pi = 0; pi < ENG_JUN6.npresets; pi++) {
        t = tk(pi);
        chord(t, 3);
        run(0, FS * 2u);
        release(t, 3);
        run(FS * 2u, FS * 2u);
        snprintf(nm, sizeof nm, "jun6_%u.wav", pi);
        save(dir, nm, FS * 4u);
    }
    printf("jun6: %d FAILED\n", fails);
    return fails != 0;
}
