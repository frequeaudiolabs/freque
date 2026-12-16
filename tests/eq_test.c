/* SPDX-License-Identifier: GPL-3.0-only */
/* Host test of the track EQ and SPACE (firmware/src/eq.c), driven on synthetic blocks through the functions mix_part
 * and mix_block call (eq_track, space_tap, space_block): a sine's gain is measured with a Goertzel filter.
 * 1. EQ: LOW +12 dB lifts 60 Hz by ~10 dB and leaves 1 kHz and 10 kHz; HIGH -12 dB takes 10 kHz down and leaves 100 Hz;
 *    MID +9 dB at FREQ 64 (709 Hz) lifts 709 Hz by ~8 dB, not 100 Hz nor 10 kHz; all at 0: the block untouched, bit for bit.
 * 2. EQ stays stable while FREQ is swept over the whole range with every gain at its extreme (noise, bounded).
 * 3. SPACE: another track's 60 Hz sound takes 60 Hz out of this one (>= 12 dB at AMOUNT 100 %), a 1 kHz tone beside
 *    it stays (< 1.5 dB); the other track silent: nothing is taken out, bit for bit; it comes back in RELEASE after the
 *    other track stops; AMOUNT 0 or BY OFF: nothing.
 * Built and run by tests/run_tests.sh. */
#define main hostsim_main
#include "hostsim.c"
#undef main

static int check(const char *what, int ok)
{
    printf("eq: %-84s %s\n", what, ok ? "ok" : "FAIL");
    return ok ? 0 : 1;
}

#define FS 44100.0
static double goertzel(const int32_t *x, uint32_t n, double f)    /* amplitude of f in x[0..n) */
{
    double w = 2.0 * M_PI * f / FS, c = 2.0 * cos(w), s1 = 0, s2 = 0, s;
    uint32_t i;
    for (i = 0; i < n; i++) {
        s = (double)x[i] + c * s1 - s2;
        s2 = s1;
        s1 = s;
    }
    return 2.0 * sqrt(s1 * s1 + s2 * s2 - c * s1 * s2) / (double)n;
}
static double db(double a, double b) { return 20.0 * log10((a + 1e-9) / (b + 1e-9)); }

static void fresh(void)
{
    memset(trk, 0, sizeof trk);
    memset(eqs, 0, sizeof eqs);
    memset(sp_peak, 0, sizeof sp_peak);
    memset(sp_cur, 0, sizeof sp_cur);
    sp_use = 0;
    host_tracks_init();
}

/* a sine of frequency f (and a second one, f2, if not 0) of amplitude a, block b of blocks */
static void sines(int32_t *buf, uint32_t at, double f, double a, double f2, double a2)
{
    uint32_t i;
    for (i = 0; i < CTL; i++) {
        double t = (double)(at + i) / FS;
        buf[i] = (int32_t)(a * sin(2.0 * M_PI * f * t) + (f2 > 0 ? a2 * sin(2.0 * M_PI * f2 * t) : 0.0));
    }
}

/* the gain eq_track gives f (track 0's p as set): 1 s settled, then 4096 samples measured */
static double gain_at(double f)
{
    enum { N = 4096 };
    static int32_t in[N], out[N];
    uint32_t at = 0, i;
    int32_t b[CTL];
    memset(eqs, 0, sizeof eqs);
    for (i = 0; i < (uint32_t)(FS / CTL); i++, at += CTL) {
        sines(b, at, f, 8000, 0, 0);
        eq_track(&trk[0], b, CTL);
    }
    for (i = 0; i < N / CTL; i++, at += CTL) {
        sines(&in[i * CTL], at, f, 8000, 0, 0);
        memcpy(&out[i * CTL], &in[i * CTL], sizeof(int32_t) * CTL);
        eq_track(&trk[0], &out[i * CTL], CTL);
    }
    return db(goertzel(out, N, f), goertzel(in, N, f));
}

static int eq_response(void)
{
    int bad = 0;
    double g60, g1k, g10k, g100, g709;
    fresh();
    trk[0].p[P_EQLO] = 12;
    g60 = gain_at(60);
    g1k = gain_at(1000);
    g10k = gain_at(10000);
    bad += check("LOW +12 dB: 60 Hz up 9..13 dB, 1 kHz within 2 dB, 10 kHz within 0.5", g60 > 9 && g60 < 13 && fabs(g1k) < 2 && fabs(g10k) < 0.5);
    fresh();
    trk[0].p[P_EQHI] = -12;
    g10k = gain_at(10000);
    g100 = gain_at(100);
    bad += check("HIGH -12 dB: 10 kHz down 9..15 dB, 100 Hz within 1 dB", g10k < -9 && g10k > -15 && fabs(g100) < 1);
    fresh();
    trk[0].p[P_EQMID] = 9;
    trk[0].p[P_EQFRQ] = 64;
    g709 = gain_at(709);
    g100 = gain_at(100);
    g10k = gain_at(10000);
    bad += check("MID +9 dB at FREQ 64 (709 Hz): up 7..10 dB there, 100 Hz and 10 kHz within 1.5 dB", g709 > 7 && g709 < 10 && fabs(g100) < 1.5 && fabs(g10k) < 1.5);
    {
        int32_t a[CTL], b[CTL];
        uint32_t i;
        int same = 1;
        fresh();
        for (i = 0; i < 40; i++) {
            sines(a, i * CTL, 300, 9000, 5000, 3000);
            memcpy(b, a, sizeof a);
            eq_track(&trk[0], b, CTL);
            same &= memcmp(a, b, sizeof a) == 0;
        }
        bad += check("all three at 0 dB: the block untouched, bit for bit", same);
    }
    return bad;
}

static int eq_stable(void)
{
    uint32_t i, j;
    int32_t b[CTL], mx = 0;
    uint32_t seed = 12345;
    fresh();
    trk[0].p[P_EQLO] = 12;
    trk[0].p[P_EQMID] = 12;
    trk[0].p[P_EQHI] = 12;
    for (i = 0; i < 4000u; i++) {
        trk[0].p[P_EQFRQ] = (int16_t)((i / 8u) % 128u);               /* the whole range, 16 blocks a step */
        for (j = 0; j < CTL; j++) {
            seed = seed * 1664525u + 1013904223u;
            b[j] = (int32_t)(seed >> 16) % 30000 - 15000;
        }
        eq_track(&trk[0], b, CTL);
        for (j = 0; j < CTL; j++)
            mx = b[j] > mx ? b[j] : b[j] < -mx ? -b[j] : mx;
    }
    return check("EQ at +12 dB everywhere while FREQ sweeps 0..127: bounded (no blow-up)", mx < 400000);
}

/* SPACE: track 1 (the other) plays 60 Hz for `on` blocks then stops; track 0 (this) plays 60 Hz + 1 kHz. out[] = track 0's
 * blocks; returns the number of blocks */
#define SB 700u
static int32_t sp_out[SB * CTL], sp_in[SB * CTL];
static void space_run(uint32_t on_from, uint32_t on_to, int32_t amt, int32_t src)
{
    uint32_t b;
    fresh();
    trk[0].p[P_SPSRC] = (int16_t)src;
    trk[0].p[P_SPAMT] = (int16_t)amt;
    trk[0].p[P_SPREL] = 64;                                            /* 104 ms */
    trk[0].p[P_SPSENS] = 64;
    for (b = 0; b < SB; b++) {
        int32_t o[CTL], me[CTL];
        space_block();
        if (b >= on_from && b < on_to)
            sines(o, b * CTL, 60, 20000, 0, 0);
        else
            memset(o, 0, sizeof o);
        space_tap(1, o, 4096, CTL);
        sines(me, b * CTL, 60, 8000, 1000, 8000);
        memcpy(&sp_in[b * CTL], me, sizeof me);
        eq_track(&trk[0], me, CTL);
        memcpy(&sp_out[b * CTL], me, sizeof me);
    }
}
static double win(const int32_t *x, uint32_t from_b, uint32_t nb, double f) { return goertzel(&x[from_b * CTL], nb * CTL, f); }

static int space_tests(void)
{
    int bad = 0;
    double r60, r1k, back60, silent60;
    int same = 1;
    uint32_t i;
    space_run(100, 500, 127, 2);                                       /* T2 plays 60 Hz in blocks 100..499 */
    r60 = db(win(sp_out, 300, 100, 60), win(sp_in, 300, 100, 60));
    r1k = db(win(sp_out, 300, 100, 1000), win(sp_in, 300, 100, 1000));
    bad += check("SPACE, the other track on 60 Hz: 60 Hz taken out >= 12 dB, the 1 kHz beside it within 1.5 dB", r60 < -12 && fabs(r1k) < 1.5);
    silent60 = db(win(sp_out, 20, 60, 60), win(sp_in, 20, 60, 60));
    for (i = 0; i < 90u * CTL; i++)
        same &= sp_out[i] == sp_in[i];
    bad += check("  the other track silent (blocks 0..89): nothing taken out, bit for bit", same && fabs(silent60) < 0.01);
    back60 = db(win(sp_out, 640, 50, 60), win(sp_in, 640, 50, 60));
    bad += check("  and back after it stops (RELEASE 104 ms: 140 blocks later whole again, within 1 dB)", fabs(back60) < 1.0);
    space_run(100, 500, 0, 2);
    bad += check("AMOUNT 0: nothing taken out", fabs(db(win(sp_out, 300, 100, 60), win(sp_in, 300, 100, 60))) < 0.01);
    space_run(100, 500, 127, 0);
    bad += check("BY OFF: nothing taken out", fabs(db(win(sp_out, 300, 100, 60), win(sp_in, 300, 100, 60))) < 0.01);
    space_run(100, 500, 127, 1);
    bad += check("BY the track itself: nothing taken out", fabs(db(win(sp_out, 300, 100, 60), win(sp_in, 300, 100, 60))) < 0.01);
    return bad;
}

int main(void)
{
    int bad = eq_response() + eq_stable() + space_tests();
    printf("%s\n", bad ? "EQ TEST FAILED" : "EQ and SPACE tests passed");
    return bad != 0;
}
