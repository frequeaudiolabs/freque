/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Freque Audio Labs (Skiff), on tests/aj6_test.c's harness */
/* The SAMPLE engine's LOFI KIT (assets/lofi-kit/, tools/gen_samples.py): the only built-in set; 16 hits a key from F3, each
 * sounds and ends; the keys outside are silent; the retired set numbers play the kit; HOLD and BITS change the sound;
 * the data is what the flash can spare.   build/host/lofikit_test */
#include <stdarg.h>
#define main hostsim_main
#include "hostsim.c"
#undef main

static int fails;
static void check(const char *what, int ok, const char *fmt, ...)
{
    printf("lofikit: %-70s %s", what, ok ? "ok" : "FAIL");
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
#define MAXN (FS * 3u)
static int32_t buf[MAXN];
static track_t *tk(uint32_t pi)
{
    track_t *t = &trk[0];
    uint32_t i;
    host_tracks_init();
    memset(eng_mem, 0, sizeof eng_mem);
    memset(eng_lite, 0, sizeof eng_lite);
    memset(t->v, 0, sizeof t->v);
    host_preset(t, 4, pi);                     /* SAMPLE is engine 4 */
    for (i = 0; i < 4u; i++)
        t->p[P_DIST + i] = 0;
    return t;
}
static void run(uint32_t n)
{
    uint32_t i, k;
    for (k = 0; k < n; k += CTL) {
        int32_t o[2 * CTL];
        mix_block(o, CTL);
        for (i = 0; i < CTL && k + i < n; i++)
            buf[k + i] = o[2 * i];
    }
}
static int32_t peak(uint32_t a, uint32_t b)
{
    int32_t p = 0;
    uint32_t i;
    for (i = a; i < b; i++)
        p = abs(buf[i]) > p ? abs(buf[i]) : p;
    return p;
}
static double hf(uint32_t a, uint32_t b)
{
    double s = 0;
    uint32_t i;
    for (i = a + 1; i < b; i++)
        s += (double)(buf[i] - buf[i - 1]) * (buf[i] - buf[i - 1]);
    return sqrt(s / (b - a));
}
static uint32_t last_loud(int32_t lim)
{
    uint32_t i, last = 0;
    for (i = 0; i < MAXN; i++)
        if (abs(buf[i]) > lim)
            last = i;
    return last;
}

int main(void)
{
    track_t *t;
    uint32_t k, ok = 1, bad_key = 0, bad_end = 0;
    int32_t pk;
    check("one built-in set (SMP_NSETS 5: the kit and four aliases), 16 zones", SMP_NSETS == 5 && NELEM(SMP_ZONES) == 16 && SMP_SET_ORIG[3] == 0 &&
              !strcmp(SMP_SETS[0].name, "LOFI KIT"), "%u zones", (unsigned)NELEM(SMP_ZONES));
    check("the data fits what the flash can spare (under 60 KB)", sizeof SMP_DATA < 60000u, "%u B", (unsigned)sizeof SMP_DATA);
    check("SAMPLE's presets: the kit's own, then the aliases (hidden), then four more", SMP_NPRESETS == 9 && SMP_NALIAS == 4 &&
              !strcmp(SMP_PRESET_TABLE[0].name, "LOFI KIT") && !strcmp(SMP_PRESET_TABLE[8].name, "TAPE KIT"), 0);
    for (k = 0; k < 16u; k++) {
        t = tk(0);
        trk_note_on(t, (uint8_t)(53u + k), 110);
        run(FS * 2u);
        pk = peak(0, FS / 4u);
        if (pk < 1500 || pk >= 32000)
            bad_key++;
        if (last_loud(60) > FS + FS / 4u)
            bad_end++;
    }
    check("each of the 16 hits (keys F3..G#4) sounds, under full scale", bad_key == 0, "%u bad", (unsigned)bad_key);
    check("each hit ends within 1.25 s (a one-shot)", bad_end == 0, "%u bad", (unsigned)bad_end);
    t = tk(0);
    trk_note_on(t, 52, 110);                    /* below the kit */
    trk_note_on(t, 70, 110);                    /* above it */
    run(FS / 2u);
    check("keys outside the kit are silent", peak(0, FS / 2u) < 20, "peak %d", (int)peak(0, FS / 2u));
    t = tk(0);
    t->p[P_E0] = 2;                              /* once FLUTE */
    trk_note_on(t, 53, 110);
    run(FS / 2u);
    check("a retired set number (2, once FLUTE) plays the kit", peak(0, FS / 4u) > 1500, "peak %d", (int)peak(0, FS / 4u));
    {
        double a, b;
        t = tk(0);
        t->p[P_E1] = -12;                        /* an octave down: every sample twice, the steps show */
        t->p[P_E2] = 0;
        t->p[P_E5] = 0;
        trk_note_on(t, 63, 110);                 /* a snare-ish key */
        run(FS / 2u);
        a = hf(0, FS / 4u);
        t = tk(0);
        t->p[P_E1] = -12;
        t->p[P_E2] = 0;
        t->p[P_E5] = 1;
        trk_note_on(t, 63, 110);
        run(FS / 2u);
        b = hf(0, FS / 4u);
        check("HOLD (no interpolation) adds the high end of the steps", b > a * 1.15, "hf %.0f -> %.0f", a, b);
        {
            static int32_t keep[FS / 4u];
            double d = 0;
            uint32_t i;
            t = tk(0);
            t->p[P_E2] = 0;
            t->p[P_E5] = 0;
            trk_note_on(t, 56, 110);
            run(FS / 2u);
            memcpy(keep, buf, sizeof keep);
            t = tk(0);
            t->p[P_E2] = 110;                    /* BITS: 11 bits off */
            t->p[P_E5] = 0;
            trk_note_on(t, 56, 110);
            run(FS / 2u);
            for (i = 0; i < FS / 4u; i++)
                d += fabs((double)buf[i] - keep[i]);
            check("BITS changes the sound (a crushed hit differs from the clean one)", d / (FS / 4u) > 50.0, "mean difference %.0f", d / (FS / 4u));
        }
    }
    printf("lofikit: %d FAILED\n", fails);
    return fails != 0;
}
