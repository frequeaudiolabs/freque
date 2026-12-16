/* SPDX-License-Identifier: GPL-3.0-only */
/* (songs EQ) A track's EQ and SPACE. Included by fx.c (after duck.c): mix_part runs eq_track on the track's block after its
 * INSERT and space_tap on what it plays just before its level, mix_block runs space_block once a block, before the tracks
 * split between the two cores.
 *
 * EQ: three bands added to the signal, y = x + (G - 1) * band(x), G the gain asked: LOW (a one-pole low-pass at ~130 Hz:
 * a smooth shelf), HIGH (the signal less a 2-pole low-pass at ~6 kHz, damped: a steeper shelf) and MID (a bell: the
 * band-pass at FREQ, level-matched, 1.0 at its centre). dsp.c's trapezoidal state-variable filter, as the FILTR insert's: stable as FREQ is turned. All at 0 dB:
 * nothing runs and the track's signal is untouched, bit for bit.
 *
 * SPACE (Trackspacer's idea): while the track named by BY plays, the bands it fills are taken out of this one. Six
 * bands (60 150 400 1k 2.5k 6k Hz, Q 1). The other track's block is looked at after its mute, its ducking and its level
 * (space_tap: what it adds to the mix), the peak of each band; this track takes each band out by that much:
 * y = x - sum(a_b * band_b(x)), a_b (0..1) the band's peak against a threshold (SENS), at once on the way up, back in
 * RELEASE on the way down, times AMOUNT. The other track silent: a_b = 0, nothing is taken out.
 * The peaks cross from track to track a block late: space_block copies the last block's between the blocks, as the two
 * cores render the tracks in parallel and a number read while the other core writes it would differ from run to run. */
#define EQ_NB 6u                                                   /* SPACE's bands */
static const uint8_t SP_CUT[EQ_NB] = {15, 33, 52, 71, 89, 107};            /* dsp.c SVF_G index: 62 151 391 1002 2443 5949 Hz */
#define EQ_LO_CUT 30u                                              /* 131 Hz: LOW's one-pole shelf */
#define EQ_HI_CUT 107u                                             /* 5949 Hz */
/* the gain asked, G - 1 in Q12: 10^(dB / 20) - 1 for -12 .. +12 dB */
static const int16_t EQ_A[25] = {-3067, -2942, -2801, -2643, -2465, -2266, -2043, -1793, -1512, -1196, -842, -445, 0, 500, 1061, 1690, 2396, 3188, 4077, 5074, 6193, 7448, 8857, 10437, 12210};

typedef struct {
    int32_t lo[2], mid[2], hi[2];                                  /* EQ's three filters' states */
    int32_t sp[EQ_NB][2];                                          /* SPACE's band bank's states */
    int32_t an[EQ_NB][2];                                          /* space_tap's bank: what this track plays */
    int32_t a[EQ_NB];                                              /* each band's reduction as the block ended (Q12) */
    uint8_t eq_on, sp_on;
} eqs_t;
static eqs_t eqs[NTRK];
static int32_t sp_peak[NTRK][EQ_NB];                               /* this block's peaks (space_tap) */
static int32_t sp_cur[NTRK][EQ_NB];                                /* the last block's, what the tracks read (space_block) */
static uint8_t sp_use;                                             /* the tracks some track's SPACE is under */
static tsvf_t sp_c[EQ_NB];
static uint8_t sp_ready;

/* one trapezoidal state-variable step (dsp.c tsvf_lp, with the band-pass too): the low-pass out, v1 the band-pass */
static inline int32_t eq_svf(const tsvf_t *c, int32_t in, int32_t *z, int32_t *v1o)
{
    int32_t v3 = in - z[1];
    int32_t v1 = (c->a1 * z[0] + c->a2 * v3 + 4096) >> 13;
    int32_t v2 = z[1] + ((c->a2 * z[0] + c->a3 * v3 + 4096) >> 13);
    z[0] = clamp(2 * v1 - z[0], -150000, 150000);
    z[1] = clamp(2 * v2 - z[1], -150000, 150000);
    *v1o = v1;
    return v2;
}

/* a trapezoidal one-pole low-pass (m = g / (1 + g), Q12; g as dsp.c's SVF_G): s[0] its state */
static inline int32_t eq_lp1(int32_t m, int32_t in, int32_t *s)
{
    int32_t v = (int32_t)(((int64_t)(in - s[0]) * m) >> 12), lp = v + s[0];
    s[0] = clamp(lp + v, -150000, 150000);
    return lp;
}

/* once a block, before the tracks: which tracks are listened to, the last block's peaks passed on */
static __attribute__((noinline)) void space_block(void)
{
    uint32_t k, use = 0;
    if (!sp_ready) {
        for (k = 0; k < EQ_NB; k++)
            tsvf_coef_k(&sp_c[k], (int32_t)SP_CUT[k] << 8, 4096);
        sp_ready = 1;
    }
    for (k = 0; k < NTRK; k++) {
        uint32_t src = (uint32_t)trk[k].p[P_SPSRC];
        if (src >= 1u && src <= NTRK && src - 1u != k && trk[k].p[P_SPAMT] > 0)
            use |= 1u << (src - 1u);
    }
    sp_use = (uint8_t)use;
    memcpy(sp_cur, sp_peak, sizeof sp_cur);
    memset(sp_peak, 0, sizeof sp_peak);
}

/* track k's block as the mix gets it (level lvl): its peak in each band, for the tracks whose SPACE is under it */
static __attribute__((noinline)) void space_tap(uint32_t k, const int32_t *b, int32_t lvl, uint32_t n)
{
    eqs_t *s = &eqs[k % NTRK];
    int32_t pk[EQ_NB] = {0, 0, 0, 0, 0, 0};
    uint32_t i, j;
    if (!((sp_use >> k) & 1u))
        return;
    for (i = 0; i < n; i++) {
        int32_t in = clamp(lvl_mul(b[i], lvl), -262143, 262143) >> 1;
        for (j = 0; j < EQ_NB; j++) {
            int32_t v1, a;
            (void)eq_svf(&sp_c[j], in, s->an[j], &v1);
            a = v1 < 0 ? -v1 : v1;
            if (a > pk[j])
                pk[j] = a;
        }
    }
    for (j = 0; j < EQ_NB; j++)
        sp_peak[k % NTRK][j] = pk[j];
}

/* the track's EQ and SPACE on its block b (mix_part, after the INSERT) */
static __attribute__((noinline)) void eq_track(track_t *t, int32_t *b, uint32_t n)
{
    uint32_t k = (uint32_t)(t - trk) % NTRK, i, j;
    eqs_t *s = &eqs[k];
    int32_t g_lo = EQ_A[clamp(t->p[P_EQLO], -12, 12) + 12], g_mid = EQ_A[clamp(t->p[P_EQMID], -12, 12) + 12],
            g_hi = EQ_A[clamp(t->p[P_EQHI], -12, 12) + 12];
    uint32_t src = (uint32_t)t->p[P_SPSRC];
    int eq_on = (g_lo | g_mid | g_hi) != 0, sp_on = src >= 1u && src <= NTRK && src - 1u != k && t->p[P_SPAMT] > 0;
    tsvf_t c_mid, c_hi;
    int32_t m_lo = 0;
    int32_t a0[EQ_NB], da[EQ_NB], amt = t->p[P_SPAMT] * 4096 / 127;
    if (!eq_on && s->eq_on) {
        memset(s->lo, 0, sizeof s->lo);
        memset(s->mid, 0, sizeof s->mid);
        memset(s->hi, 0, sizeof s->hi);
    }
    if (!sp_on && s->sp_on) {
        memset(s->sp, 0, sizeof s->sp);
        memset(s->a, 0, sizeof s->a);
    }
    s->eq_on = (uint8_t)eq_on;
    s->sp_on = (uint8_t)sp_on;
    if (!eq_on && !sp_on)
        return;
    if (eq_on) {
        m_lo = (int32_t)((int64_t)SVF_G[EQ_LO_CUT] * 4096 / (4096 + SVF_G[EQ_LO_CUT]));
        tsvf_coef_k(&c_hi, EQ_HI_CUT << 8, 8192);                  /* damped: no peak at the corner */
        tsvf_coef_k(&c_mid, clamp(t->p[P_EQFRQ], 0, 127) << 8, 2896);   /* Q 1.4 */
    }
    if (sp_on) {
        int32_t thr = 1000 << ((127 - clamp(t->p[P_SPSENS], 0, 127)) >> 4);   /* the band's peak that takes it all out */
        uint32_t len = TIME_MS_X10[t->p[P_SPREL] & 127] * 441u / 100u;
        int32_t step = (int32_t)(4096u * n / (len ? len : 1u));
        for (j = 0; j < EQ_NB; j++) {
            int32_t inst = (int32_t)(((int64_t)sp_cur[src - 1u][j] << 12) / thr), e = s->a[j] - step;
            inst = clamp(inst, 0, 4096);
            a0[j] = s->a[j];
            e = inst > e ? inst : e;                               /* at once up, RELEASE down */
            e = e > 0 ? e : 0;
            da[j] = ((e - a0[j]) << 8) / (int32_t)n;              /* the block's ramp, Q8 finer */
            s->a[j] = e;
            a0[j] <<= 8;
        }
    }
    for (i = 0; i < n; i++) {
        int32_t x = b[i], in = clamp(x, -262143, 262143) >> 1, y = 0;
        if (eq_on) {
            int32_t v1h, v1m, lo, hi, bp;
            lo = eq_lp1(m_lo, in, s->lo);                          /* below the corner 1.0, above 0 */
            hi = in - eq_svf(&c_hi, in, s->hi, &v1h);              /* what the damped 2-pole low-pass leaves */
            (void)eq_svf(&c_mid, in, s->mid, &v1m);
            bp = (2896 * v1m) >> 12;                               /* k v1: 1.0 at the centre */
            y += ((g_lo * lo) >> 12) + ((g_mid * bp) >> 12) + ((g_hi * hi) >> 12);
        }
        if (sp_on) {
            int32_t acc = 0;
            for (j = 0; j < EQ_NB; j++) {
                int32_t band;
                (void)eq_svf(&sp_c[j], in, s->sp[j], &band);       /* band-pass, 1.0 at its centre (damping 1) */
                a0[j] += da[j];
                acc += (int32_t)(((int64_t)(a0[j] >> 8) * amt >> 12) * band >> 12);
            }
            y -= acc;
        }
        b[i] = x + (y << 1);                                       /* (the half the filters ran at, back) */
    }
}
