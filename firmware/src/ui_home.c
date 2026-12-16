/* SPDX-License-Identifier: GPL-3.0-only
 * Skiff: HOME's panel, the tracks at a glance (DESIGN.md rule 10). Included by ui_graph.c (draw_graph). ((Skiff U3, N1)
 * all six: the selected one at today's size, the others compact; phase 6 showed four with a scroll bar)
 * A lane per track: its number (never the colour alone), its sound's name over its engine's, and the bar its sequencer
 * is in: 16 cells in fours, a note or a hit filled in the track's colour, a tie half filled; the step playing marked.
 * STYLE BLOCKS (direction B): each lane a tile on BG, the number big in the track's colour, an empty step a block of
 * LINE, the step playing a line before its cell; the selected track a band of its colour, all on it INK (its empty
 * steps the colour half way to INK). Else in the panel: the number on its cushion, an empty step a stub, the step
 * playing a bar under its cell, the selected track a RAISE row. A muted track's cells DIM. HOME tapped on HOME shows
 * the scope instead (ui.home_scope). Redrawn only when what it shows changes (home_sig), not every other frame. */
#define HL_H 31                                       /* a lane: the B mockup's 31, 3 between them from the panel's top */
#define HL_NUM_X 9                                    /* the number's ink (BLOCKS), the cushion's cell */
#define HL_NAME_X 28                                  /* the sound's name (M) over its engine's (S), to the steps */
#define HL_NAME_CY 2                                  /* their capitals' tops in the lane: 2..13, 16..25 */
#define HL_ENG_CY 16
#define HL_STEP_X 100                                 /* the 16 cells: 6 px, 2 between, 2 more between the fours */
#define HL_CELL_W 6
#define HL_CELL_H 16
static void sound_name(const track_t *t, char *b);   /* (ui_draw.c) */
static int32_t hl_cell_x(uint32_t i) { return HL_STEP_X + (int32_t)i * (HL_CELL_W + 2) + (int32_t)(i / 4u) * 2; }

/* the bar track k shows: the one its sequencer is in (from its first step), and how many of its cells exist */
static uint32_t hl_bar(const track_t *t, uint32_t *n)
{
    uint32_t len = t->p[P_SLEN] > 0 ? (uint32_t)t->p[P_SLEN] : 16u, first = (t->seq_idx % len) / 16u * 16u;
    *n = len - first > 16u ? 16u : len - first;
    return first;
}

/* (songs UX) track k's pattern number as the SONG page writes it: "P12", none yet "P--" */
static void home_pat(uint32_t k, char *b)
{
    uint32_t id = trk_pat(k);
    b[0] = 'P';
    if (id == PAT_NONE) {
        b[1] = b[2] = '-';
    } else {
        b[1] = (char)('0' + (id + 1u) / 10u % 10u);
        b[2] = (char)('0' + (id + 1u) % 10u);
    }
    b[3] = 0;
}

/* what the overview shows: a change of it redraws the panel (draw_graph's signature) */
static uint32_t home_sig(void)
{
    uint32_t h = 2166136261u ^ song.sel * 7919u ^ (uint32_t)song.playing * 104729u ^ ux.gen * 131u, k, i, n;
    for (k = 0; k < NTRK; k++) {
        const track_t *t = &trk[k];
        const step_t *s = t->step;
        uint32_t first = hl_bar(t, &n);
        h = (h ^ (first + 977u * n + 7u * (uint32_t)t->p[P_MUTE] + 31u * t->eng_req + 257u * t->preset + 65537u * t->user +
                  (uint32_t)midi_mark(k) * 0x40000000u)) * 16777619u;
        h = (h ^ (uint32_t)(trk_pid[k] + 1u) * 40503u) * 16777619u;   /* (songs UX) the steps are not shown: the number is */
        (void)s; (void)n; (void)i;
    }
    return h;
}

/* (Skiff U3, the review's N1; design/mock_u3.py, the user's pick A) every track at once: the selected one's lane as
 * before (HL_H, its name over its engine's), the others compact (HL_C_H: the number in M, the name in S, the cells
 * HL_C_CELL_H); where all fit at today's size (four tracks) all as before */
#define HL_C_H 18
#define HL_C_CELL_H 12
static void graph_tracks(void)
{
    uint32_t k, i, n;
    int32_t tx = -1, ty = 0;                          /* (Skiff C3) CRYPT: the torch's place (the selected track's playhead) */
    int32_t qx = -1, qy = 0;                          /* (Skiff Q3) QUARK: the collision's (the same) */
    int six = (int32_t)NTRK * (HL_H + 3) - 3 > (int32_t)graph_h();
    int32_t y = six ? ((int32_t)graph_h() - (HL_H + ((int32_t)NTRK - 1) * (HL_C_H + 3))) / 2 : 0;
    cv_rect(0, 0, 240, (int32_t)graph_h(), T_BG);      /* (over the panel: the lanes are its tiles) */
    for (k = 0; k < NTRK; k++) {
        const track_t *t = &trk[k];
        const step_t *s = t->step;
        uint32_t first = hl_bar(t, &n), play = t->seq_idx % 16u;
        int sel = k == song.sel, muted = t->p[P_MUTE] != 0, big = sel || !six;
        int32_t h = big ? HL_H : HL_C_H, ch = big ? HL_CELL_H : HL_C_CELL_H, b[4];
        int ib = sel && !ux.quark;                    /* (the selected lane a band, INK on it; (Skiff Q3) QUARK: a beam,
                                                       * its colour faint, the colours as on the others) */
        uint16_t col = muted ? T_DIM : T_TRK(k), lane = sel ? (ux.quark ? ux_mix(col, T_BG, 80) : col) : ux.quark ? T_BG : T_SURF;
        uint16_t ink = ib ? T_INK : T_TEXT, on = ib ? T_INK : col, off = ib ? ux_mix(col, T_INK, 55) : T_LINE;
        char name[20], d[2] = {(char)('1' + k), 0};
        if (ux.crypt && !sel)                         /* (Skiff C3) CRYPT: the lanes stone */
            cr_stone(3, y, 234, h, lane);
        else if (ux.neon && sel) {                    /* (Skiff N3) NEON: the selected lane a neon sign (its colour into
                                                       * violet), the others asphalt, the lane's paint between them */
            uint16_t st[2] = {col, ux_mix(col, NE_VIOLET, 70)};
            ne_hgrad(3, y, 234, h, st, 2);
        } else
            cv_rect(3, y, 234, h, lane);
        if (ux.quark && sel) {                        /* (Skiff Q3) QUARK: the beam's walls lit; the others two rails */
            cv_rect(3, y, 234, 1, col);
            cv_rect(3, y + h - 1, 234, 1, col);
        } else if (ux.quark) {
            cv_rect(HL_STEP_X - 2, y + h / 2 - 3, 236 - HL_STEP_X + 2, 1, T_LINE);
            cv_rect(HL_STEP_X - 2, y + h / 2 + 3, 236 - HL_STEP_X + 2, 1, T_LINE);
        }
        if (ux.neon && k + 1u < NTRK)
            for (i = 6; i < 234u; i += 10u)
                cv_rect((int32_t)i, y + h + 1, 5, 1, ux_mix(NE_YELLOW, T_BG, 65));
        text_ink(big ? &AF_V : &AF_M, d, b);             /* the number itself: the colour on SURF, INK on the band */
        GFX_HOOK_ALIGN(0, y, 0, y + h, AL_V, "home lane number on its middle");
        cv_text_on(HL_NUM_X - b[0], y + (big ? CAP_IN(V, HL_H) : CAP_IN(M, HL_C_H)), big ? &AF_V : &AF_M, d,
                   ib ? T_INK : col, lane);
        if (midi_mark(k))                             /* ((Skiff U4, F4) MIDI IN playing it: a mark after the number) */
            cv_rect(HL_NUM_X + (big ? 14 : 10), y + h / 2 - 2, 4, 4, ib ? T_INK : T_THEME);
        sound_name(t, name);
        if (big) {
            cv_free_text(HL_NAME_X, y + HL_NAME_CY - AF_M_CAP_Y, &AF_M, name[0] ? name : "--", muted && !sel ? T_DIM : ink,
                         lane, HL_STEP_X - 4 - HL_NAME_X);
            cv_free_text(HL_NAME_X, y + HL_ENG_CY - AF_S_CAP_Y, &AF_S, ENGINES[t->eng_req % NENGINES]->name,
                         ib ? T_INK : T_MID, lane, HL_STEP_X - 4 - HL_NAME_X);
        } else {
            GFX_HOOK_ALIGN(0, y, 0, y + h, AL_V, "home compact lane name on its middle");
            cv_free_text(HL_NAME_X, y + CAP_IN(S, HL_C_H), &AF_S, name[0] ? name : "--", muted ? T_DIM : T_TEXT, lane,
                         HL_STEP_X - 4 - HL_NAME_X);
        }
        {   /* (songs UX) no steps here (the SEQ pages show them): the pattern the track's steps are on, as the SONG
             * page numbers it ("P12"; "P--" none yet). Shown only: the SONG page changes it */
            char pn[4];
            home_pat(k, pn);
            if (big)
                cv_text_on(HL_STEP_X, y + CAP_IN(V, HL_H), &AF_V, pn, muted && !sel ? T_DIM : ib ? T_INK : T_TEXT, lane);
            else
                cv_text_on(HL_STEP_X, y + CAP_IN(M, HL_C_H), &AF_M, pn, muted ? T_DIM : T_TEXT, lane);
            (void)first; (void)n; (void)s; (void)play; (void)ch; (void)on; (void)off; (void)i;
        }
        y += h + 3;
    }
    if (ux.crypt && tx >= 0)                          /* (Skiff C3) CRYPT: a torch on it, flickering a step to the next */
        cr_torch(tx, ty, ui.frame / 6u, 2);
    if (ux.quark && qx >= 0)                          /* (Skiff Q3) QUARK: its tracks a new way each step */
        qk_burst(qx, qy, 8, TSEL->seq_idx * 2654435761u + 7u, 24, T_BG);
    if (ux.neon && tx >= 0) {                         /* (Skiff N3) NEON: the car, its nose at the playhead (on the steps
                                                       * just played), its light trails back to the lane's first step */
        int32_t cx = tx + 7 - 24;
        if (cx < HL_STEP_X - 6)
            cx = HL_STEP_X - 6;
        ne_car(cx, ty + 8, SPR_CAR24, 1, T_TEXT, cx - (HL_STEP_X - 4), T_TRK(song.sel));
    }
}
