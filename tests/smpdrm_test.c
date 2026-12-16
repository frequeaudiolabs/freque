/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Freque Audio Labs (Skiff), on tests/lofikit_test.c's harness */
/* SMP-DRM (src/eng_smpdrm.c: the LOFI KIT on a drum track's lanes) and its pair SMP-SYN (the SAMPLE engine), on the host.
 * 1. the engines: names, a drum track (drum_engine), picked in the list after SMP-SYN.
 * 2. each of the eight lanes sounds from its General MIDI keys and ends; kit B is another sound; a hit takes its lane's voice again.
 * 3. the lane mixer's LEVEL and mute (drum_mute), the closed hat choking the open hat, eight lanes at once, a panned lane.
 * 4. EDIT: PITCH, HOLD, BITS reach the player.   build/host/smpdrm_test   */
#include <stdarg.h>
#define main hostsim_main
#include "hostsim.c"
#undef main

static int fails;
static void check(const char *what, int ok, const char *fmt, ...)
{
    printf("smpdrm: %-72s %s", what, ok ? "ok" : "FAIL");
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
static int32_t buf[MAXN], bufr[MAXN];
static track_t *tk(uint32_t eng, uint32_t pi)
{
    track_t *t = &trk[0];
    uint32_t i;
    host_tracks_init();
    memset(eng_mem, 0, sizeof eng_mem);
    memset(eng_lite, 0, sizeof eng_lite);
    memset(t->v, 0, sizeof t->v);
    drum_mute[0] = 0;
    host_preset(t, eng, pi);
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
        for (i = 0; i < CTL && k + i < n; i++) {
            buf[from + k + i] = o[2 * i];
            bufr[from + k + i] = o[2 * i + 1];
        }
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
static double rms(uint32_t a, uint32_t b)
{
    double s = 0;
    uint32_t i;
    for (i = a; i < b; i++)
        s += (double)buf[i] * buf[i];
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
static uint32_t nact(track_t *t)
{
    uint32_t i, c = 0;
    for (i = 0; i < NVOICE; i++)
        c += t->v[i].active;
    return c;
}
static uint32_t note_of_lane(uint32_t lane)
{
    uint32_t n;
    for (n = 35; n <= 81; n++)
        if (drum_lane(n) == lane)
            return n;
    return 36;
}

int main(void)
{
    track_t *t;
    uint32_t k, bad_snd = 0, bad_end = 0;
    int32_t pk;
    check("SMP-DRM is engine 17, SMP-SYN (SAMPLE) engine 4: their names", ENGINES[ENGI_SMPDRM] == &ENG_SMPDRM && ENGI_SMPDRM == 17u &&
              !strcmp(ENG_SMPDRM.name, "SMP-DRM") && !strcmp(N_ENGNAME[17], "SMP-DRM") && !strcmp(ENG_SAMPLE.name, "SMP-SYN") &&
              !strcmp(N_ENGNAME[4], "SMP-SYN"), 0);
    check("SMP-DRM is a drum track (drum_engine: the sequence's lanes, EDIT's lane mixer); SMP-SYN is not", drum_engine(ENGI_SMPDRM) &&
              !drum_engine(4) && eng_ok(ENGI_SMPDRM), 0);
    {
        uint32_t n, pos4 = 99, pos17 = 99;
        for (n = 0; n < NENG_SHOWN; n++) {
            pos4 = eng_vis(n) == 4u ? n : pos4;
            pos17 = eng_vis(n) == 17u ? n : pos17;
        }
        check("SMP-DRM comes after SMP-SYN in the list", pos17 == pos4 + 1u, "positions %u and %u of %u", (unsigned)pos4, (unsigned)pos17, (unsigned)NENG_SHOWN);
    }
    check("its presets: SP KIT first, six of them", ENG_SMPDRM.npresets == 6u && !strcmp(ENG_SMPDRM.presets[0].name, "SP KIT"), 0);
    for (k = 0; k < DV_NLANE; k++) {
        t = tk(ENGI_SMPDRM, 0);
        trk_note_on(t, (uint8_t)note_of_lane(k), 110);
        run(0, FS * 2u);
        pk = peak(0, FS / 4u);
        if (pk < 1500 || pk >= 32000)
            bad_snd++;
        if (last_loud(60) > FS + FS / 4u)
            bad_end++;
    }
    check("each of the 8 lanes sounds from its keys, under full scale", bad_snd == 0, "%u bad", (unsigned)bad_snd);
    check("each hit ends (a one-shot, 1.25 s at most)", bad_end == 0, "%u bad", (unsigned)bad_end);
    {
        double a, b;
        t = tk(ENGI_SMPDRM, 0);
        trk_note_on(t, 36, 110);
        run(0, FS / 4u);
        a = rms(0, FS / 4u);
        t = tk(ENGI_SMPDRM, 0);
        t->p[P_E0] = 1;                                  /* KIT B: KICK2 */
        trk_note_on(t, 36, 110);
        run(0, FS / 4u);
        b = rms(0, FS / 4u);
        check("KIT B is another sound (its KICK is KICK2)", fabs(a - b) > a * 0.05 && b > 500.0, "rms %.0f / %.0f", a, b);
        t = tk(ENGI_SMPDRM, 0);
        trk_note_on(t, 36, 110);
        run(0, FS / 16u);
        trk_note_on(t, 36, 110);
        run(FS / 16u, FS / 16u);
        check("a hit on a lane that rings takes its voice again", nact(t) == 1u, "%u voices", (unsigned)nact(t));
    }
    {
        double a, b;
        t = tk(ENGI_SMPDRM, 0);
        t->p[P_LN0] = 127;
        trk_note_on(t, 36, 110);
        run(0, FS / 4u);
        a = (double)peak(0, FS / 4u);
        t = tk(ENGI_SMPDRM, 0);
        t->p[P_LN0] = 64;                                /* a quarter (the square law, as DRUM's) */
        trk_note_on(t, 36, 110);
        run(0, FS / 4u);
        b = (double)peak(0, FS / 4u);
        check("the lane mixer's LEVEL (64 is about a quarter)", b > a * 0.15 && b < a * 0.4, "peak %.0f / %.0f", a, b);
        t = tk(ENGI_SMPDRM, 0);
        drum_mute[0] = 1u << 0;                          /* KICK muted */
        trk_note_on(t, 36, 110);
        run(0, FS / 4u);
        check("a muted lane is silent (the effects' tails of the hit before aside)", (double)peak(0, FS / 4u) < a * 0.01, "peak %d of %.0f",
              (int)peak(0, FS / 4u), a);
        drum_mute[0] = 0;
    }
    {
        double alone, choked;
        t = tk(ENGI_SMPDRM, 0);
        trk_note_on(t, 46, 110);                         /* the open hat alone */
        run(0, FS / 2u);
        alone = rms(FS / 5u, FS / 3u);
        t = tk(ENGI_SMPDRM, 0);
        trk_note_on(t, 46, 110);
        run(0, FS / 10u);
        trk_note_on(t, 42, 110);                         /* the closed hat chokes it */
        run(FS / 10u, FS * 2u / 5u);
        choked = rms(FS / 5u, FS / 3u);
        check("a closed hat chokes the open hat", choked < alone * 0.4, "rms %.0f -> %.0f", alone, choked);
    }
    {
        uint32_t n, vo;
        t = tk(ENGI_SMPDRM, 0);
        for (k = 0; k < DV_NLANE; k++)
            trk_note_on(t, (uint8_t)note_of_lane(k), 100);
        run(0, FS / 100u);
        vo = nact(t);
        run(FS / 100u, FS / 4u - FS / 100u);
        pk = peak(0, FS / 4u);
        check("eight lanes at once: eight voices, under full scale", vo == 8u && pk < 32000 && pk > 3000, "%u voices, peak %d", (unsigned)vo, (int)pk);
        t = tk(ENGI_SMPDRM, 0);
        t->p[P_LPAN0] = 40;                              /* KICK to the right */
        trk_note_on(t, 36, 110);
        run(0, FS / 4u);
        for (n = 0, pk = 0; n < FS / 4u; n++)
            pk = abs(bufr[n]) > pk ? abs(bufr[n]) : pk;
        check("a panned lane (the right of a kick) sounds", pk > 1000 && peak(0, FS / 4u) < pk, "right %d, left %d", (int)pk, (int)peak(0, FS / 4u));
    }
    {
        double a, b;
        t = tk(ENGI_SMPDRM, 0);
        t->p[P_E5] = 0;
        t->p[P_E2] = 0;
        trk_note_on(t, 38, 110);
        run(0, FS / 4u);
        a = rms(0, FS / 4u);
        t = tk(ENGI_SMPDRM, 0);
        t->p[P_E1] = 12;                                 /* PITCH +12: an octave up: shorter (the sample runs twice as fast) */
        t->p[P_E5] = 0;
        t->p[P_E2] = 0;
        trk_note_on(t, 38, 110);
        run(0, FS);
        b = (double)last_loud(60);
        t = tk(ENGI_SMPDRM, 0);
        trk_note_on(t, 38, 110);
        run(0, FS);
        check("EDIT PITCH +12: the snare is over sooner", b < (double)last_loud(60) * 0.7 && a > 500.0, "ends at %.0f and %u", b, (unsigned)last_loud(60));
        t = tk(4, 0);                                    /* SMP-SYN: SAMPLE, as it was, plays the kit across the keys */
        trk_note_on(t, 53, 110);
        run(0, FS / 4u);
        check("SMP-SYN (SAMPLE) plays as it did (the kit across the keys)", peak(0, FS / 4u) > 1500, "peak %d", (int)peak(0, FS / 4u));
    }
    printf("smpdrm: %d FAILED\n", fails);
    return fails != 0;
}
