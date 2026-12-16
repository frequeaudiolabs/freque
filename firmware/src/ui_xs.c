/* SPDX-License-Identifier: GPL-3.0-only */
/* (Sheets for JUN6, PRO5 and AJ6) EDIT > SOUND on a JUN6, PRO5 or AJ6 track (ui.c page_visible): the engine's slots (P_X0.., what the
 * pages ENGINE 1.. held, four to a page) as one sheet of groups, the way DRUM-X's sound sheet is (ui_dx.c). Included by
 * ui_input.c.
 *   PRESETS: the group, sideways (OSC A, OSC B, MIX, FILTER ...: the chips on the panel's top).
 *   SELECT:  the group's rows of four, down and up (past the ends, the pages either side: ui.c sheet_rows, select_turn).
 *   KNOB 1..4: the row's four values, as any knob does it (the automation, MIDI learn); a "-" is a knob with nothing.
 * The panel: the chips, then every value of the group, a line each: its name, a bar, its number; the row the knobs are on
 * on a band with a mark at the left, a scroll bar at the right. A group is a table of slots (xs_group_t): the ones below
 * hold each slot once; a different grouping is a different table */
#define XS_NONE 0xFFu
typedef struct {
    const char *name, *abbr;                     /* the header's (J6 OSC), the chip's */
    uint8_t nrow, slot[3][4];                    /* its rows, each four slots (P_X0 + n), XS_NONE: a knob with nothing */
} xs_group_t;
typedef struct {
    const char *pre;                             /* the header's start ("J6 ", "P5 ") */
    uint8_t n;
    const xs_group_t *g;
} xs_t;
#define XS_MAXW 3u                               /* the most rows a group has */
static uint8_t xs_grp[3], xs_win[3];             /* [0] JUN6, [1] PRO5, [2] AJ6: the group, the row */

static const xs_group_t XS_J6[4] = {
    {"OSC", "OSC", 2, {{0, 1, 2, 3}, {4, 5, 6, XS_NONE}}},                      /* WAVE RANGE SUB NOISE / PW PW BY HPF */
    {"VCF", "VCF", 1, {{8, 9, 10, 11}}},                                         /* CUTOFF RES ENV AMT KEY FLW */
    {"LFO", "LFO", 1, {{12, 13, 14, 15}}},                                       /* RATE DELAY VIBRATO VCF LFO */
    {"ENV", "ENV", 2, {{16, 17, 18, 19}, {22, 20, 21, XS_NONE}}},                /* A D S R / ENV POL VCA VCA LVL */
};
static const xs_group_t XS_P5[9] = {
    {"OSC A", "OSA", 1, {{0, 1, 2, 3}}},                                         /* FREQ SAW PULSE PW */
    {"OSC B", "OSB", 2, {{5, 6, 7, 12}, {8, 9, 10, 11}}},                        /* FREQ FINE LOW KEY / SAW TRI PULSE PW */
    {"MIX", "MIX", 1, {{13, 14, 15, 4}}},                                        /* LEVEL A, B, NOISE, SYNC */
    {"FILTER", "FLT", 2, {{16, 17, 18, 19}, {50, 46, 44, 43}}},                  /* CUTOFF RES ENV AMT KEY / REV, VEL, PRESS, WHEEL */
    {"ENV", "ENV", 2, {{20, 21, 22, 23}, {24, 25, 26, 27}}},                     /* FILTER's A D S R, AMP's */
    {"LFO", "LFO", 2, {{33, 34, 35, 36}, {37, 45, XS_NONE, XS_NONE}}},          /* RATE INIT SAW TRI / PULSE, PRESS */
    {"POLY MOD", "PM", 2, {{28, 29, 30, 31}, {32, XS_NONE, XS_NONE, XS_NONE}}},  /* ENV B FREQ PW / FILTER */
    {"WHEEL", "WHL", 2, {{38, 39, 40, 41}, {42, XS_NONE, XS_NONE, XS_NONE}}},    /* MIX FA FB PWA / PWB */
    {"PLAY", "PLY", 1, {{48, 49, 51, 47}}},                                      /* GLIDE VINTAGE RELEASE ON, VEL AMP */
};
static const xs_group_t XS_AJ[6] = {
    {"DCO1", "DC1", 2, {{0, 1, 2, 3}, {4, 5, 6, 7}}},                            /* RANGE SAW PULSE SUB WV / SUB LVL NOISE PWM PWM RATE */
    {"DCO2", "DC2", 1, {{8, 9, 10, XS_NONE}}},                                   /* ENV AMT ENV POL PORTA */
    {"VCF", "VCF", 2, {{11, 12, 13, 14}, {15, 16, XS_NONE, XS_NONE}}},           /* HPF CUTOFF RES ENV AMT / ENV POL KEY FLW */
    {"LFO", "LFO", 1, {{17, 18, 19, 20}}},                                       /* RATE DELAY >DCO >VCF */
    {"ENV", "ENV", 2, {{21, 22, 23, 24}, {25, 26, 27, XS_NONE}}},                /* T1 L1 T2 L2 / T3 L3 T4 */
    {"VCA", "VCA", 1, {{28, 29, 30, 31}}},                                       /* VCA LVL MODE CHORUS CHO RATE */
};
static const xs_t XS[3] = {{"J6 ", 4, XS_J6}, {"P5 ", 9, XS_P5}, {"AJ ", 6, XS_AJ}};

static const xs_group_t *xs_g(uint32_t e) { return &XS[e].g[xs_grp[e] % XS[e].n]; }
static uint8_t xs_rows(uint32_t e) { return xs_g(e)->nrow; }
static const param_desc_t *xs_desc(uint32_t slot) { return slot == XS_NONE ? 0 : track_desc(TSEL, P_X0 + slot); }

static void xs_pick(uint32_t e, int32_t s)               /* PRESETS: the group, the ends where they are */
{
    uint32_t was = xs_grp[e] % XS[e].n;
    xs_grp[e] = (uint8_t)clamp((int32_t)was + s, 0, (int32_t)XS[e].n - 1);   /* (a detent a group) */
    if (xs_grp[e] != was)
        xs_win[e] = 0;
}
static const char *xs_title(uint32_t e)
{
    static char t[16];
    str_cpy(t, XS[e].pre, sizeof t);
    str_cpy(t + str_len(t), xs_g(e)->name, sizeof t - str_len(t));
    return t;
}
static void xs_knob(uint32_t e, uint32_t k, int32_t s)
{
    uint32_t slot = xs_g(e)->slot[xs_win[e] % xs_g(e)->nrow][k & 3u];
    const param_desc_t *d = xs_desc(slot);
    int16_t *vp;
    int32_t v;
    if (!d || d->max == d->min)
        return;
    vp = &TSEL->p[P_X0 + slot];
    v = param_turn(d, *vp, accel(EN_K1 + k, s, d->fmt == F_ENUM ? 0 : d->max - d->min));
    *vp = (int16_t)v;
    motion_capture(TSEL, P_X0 + slot, *vp);              /* (as any knob: its automation, MIDI learn) */
    ml_knob(TSEL, P_X0 + slot);
}
static void xs_cards(uint32_t e)
{
    uint32_t k;
    char val[12];
    const char *unit;
    const xs_group_t *g = xs_g(e);
    for (k = 0; k < 4u; k++) {
        uint32_t slot = g->slot[xs_win[e] % g->nrow][k];
        const param_desc_t *d = xs_desc(slot);
        int16_t v;
        if (!d || !d->label || d->label[0] == '-') {
            draw_column(k, "", "", "", VR_THEME, -1, ICON_AUTO);
            continue;
        }
        v = TSEL->p[P_X0 + slot];
        param_format(d, v, val, &unit);
        card_mot_of(&TSEL->p[P_X0 + slot]);
        draw_column(k, d->label, val, unit, VR_LIVE, d->fmt == F_ENUM && d->max < 2 ? -1 : RATIO(d, enum_rank(d, v)),
                    param_icon(d, v));
    }
}
static uint32_t xs_sig(uint32_t e)
{
    const xs_group_t *g = xs_g(e);
    uint32_t h = (uint32_t)xs_grp[e] * 31u + xs_win[e] * 977u + e, r, k;
    for (r = 0; r < g->nrow; r++)
        for (k = 0; k < 4u; k++)
            if (g->slot[r][k] != XS_NONE)
                h = (h ^ (uint32_t)(uint16_t)TSEL->p[P_X0 + g->slot[r][k]]) * 16777619u;
    return h;
}

/* the panel, from its top (as graph_dx: BLOCKS' 138 px, rows at most 14) */
static void graph_xs(uint32_t e, const track_t *t, uint16_t c)
{
    const xs_group_t *g = xs_g(e);
    uint32_t i, r, k, nl = 0, line = 0, w = xs_win[e] % g->nrow, n = XS[e].n, first = 0, cnt = 0;
    int32_t tw = (222 - 2 * ((int32_t)n - 1)) / (int32_t)n, rh, y0 = 26, y;
    uint16_t band = ux_mix(cv_bg, c, 22);
    char b[24];
    const char *unit;
    for (i = 0; i < n; i++) {                             /* the groups' chips, the one edited in the track's colour */
        int32_t x = 9 + (int32_t)i * (tw + 2);
        int on = i == xs_grp[e] % n;
        uint16_t f = on ? c : T_RAISE;
        cv_rect(x, 4, tw, 16, f);
        cv_text_in(x, 4 + CAP_IN(S, 16), (uint32_t)tw, &AF_S, XS[e].g[i].abbr, on ? T_INK : T_MID, f);
    }
    for (r = 0; r < g->nrow; r++)
        for (k = 0; k < 4u; k++)
            if (g->slot[r][k] != XS_NONE) {
                nl++;
                if (r < w)
                    first++;
                else if (r == w)
                    cnt++;
            }
    if (!nl)
        return;
    rh = ((int32_t)cv_h - 30) / (int32_t)nl;
    if (rh > 14)
        rh = 14;
    for (i = 0; i < cnt; i++) {                           /* the knobs' lines: a band, a mark */
        y = y0 + (int32_t)(first + i) * rh;
        cv_rect(3, y, 231, rh, band);
        cv_rect(3, y, 2, rh, c);
    }
    for (r = 0; r < g->nrow; r++)
        for (k = 0; k < 4u; k++) {
            const param_desc_t *d = xs_desc(g->slot[r][k]);
            int on = r == w;
            uint16_t bg = on ? band : cv_bg;
            int16_t v;
            if (!d)
                continue;
            y = y0 + (int32_t)line++ * rh;
            v = t->p[P_X0 + g->slot[r][k]];
            cv_text_on(10, y + CAP_IN(S, rh), &AF_S, d->label, on ? T_TEXT : T_MID, bg);
            if (d->fmt != F_ENUM && d->max > 1) {                  /* (a switch: its word alone) */
                cv_rect(76, y + (rh - 4) / 2, 100, 4, T_RAISE);
                cv_rect(76, y + (rh - 4) / 2, RATIO(d, v) * 100 / 1000, 4, on ? c : T_MID);
            }
            param_format(d, v, b, &unit);
            str_cpy(b + str_len(b), unit, sizeof b - str_len(b));
            cv_text_r(230, y + CAP_IN(S, rh), &AF_S, b, on ? T_TEXT : T_MID, bg);
        }
    cv_rect(236, y0, 2, (int32_t)nl * rh, T_RAISE);        /* where the knobs are on the sheet */
    cv_rect(236, y0 + (int32_t)first * rh, 2, (int32_t)cnt * rh, T_MID);
}

#define XS_HOOKS(E, N)                                                                                                   \
    static void N##_knob(uint32_t k, int32_t s) { xs_knob(E, k, s); }                                                    \
    static void N##_cards(void) { xs_cards(E); }                                                                         \
    static uint32_t N##_sig(void) { return xs_sig(E); }                                                                  \
    static void N##_draw(const track_t *t, uint16_t c) { graph_xs(E, t, c); }                                           \
    static const char *N##_title(void) { return xs_title(E); }                                                           \
    static void N##_pick(int32_t s) { xs_pick(E, s); }                                                                   \
    static uint8_t N##_rows(void) { return xs_rows(E); }
XS_HOOKS(0, j6x)
XS_HOOKS(1, p5x)
XS_HOOKS(2, ajx)
