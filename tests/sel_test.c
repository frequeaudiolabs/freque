/* SPDX-License-Identifier: GPL-3.0-only */
/* (SEL redesign) KEY / SCALE / CHORD / POLY against the real keyboard code: the Freque Step Sequencer's scales and
 * chord tables, keys outside a SCALE silent, POLY 1 = no chord, the chord built on the key, steps written. */
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"

static const struct { uint8_t n, v[8]; } SC[] = {
    {12, {0,1,2,3,4,5,6,7}}, {7, {0,2,4,5,7,9,11}}, {7, {0,2,3,5,7,8,10}}, {7, {0,2,3,5,7,8,11}},
    {7, {0,2,3,5,7,9,11}}, {5, {0,2,4,7,9}}, {5, {0,3,5,7,10}}, {6, {0,3,5,6,7,10}}, {7, {0,1,3,5,7,8,10}},
    {7, {0,2,4,6,7,9,11}}, {7, {0,2,4,5,7,9,10}}, {7, {0,1,3,5,6,8,10}},
};
static const int8_t C3[10][3] = {{0,4,7},{0,3,7},{0,4,10},{0,4,11},{0,3,10},{0,4,9},{0,5,7},{0,3,6},{0,4,8},{0,4,14}};
static const int8_t C4[10][4] = {{0,4,7,12},{0,3,7,10},{0,4,10,14},{0,4,7,11},{0,3,10,14},{0,4,9,14},{0,5,7,10},{0,3,6,9},{0,4,8,10},{0,4,7,14}};

static int page_by_title(const char *title)             /* a page with this title the selected track offers */
{
    uint32_t i;
    for (i = 0; i < NPAGES; i++)
        if (str_eq(PAGES[i].title, title) && page_visible(i))
            return 1;
    return 0;
}
static int fails;
#define CHK(c, msg) do { if (!(c)) { printf("FAIL: %s\n", msg); fails++; } } while (0)

int main(void)
{
    uint32_t s, k, ty, poly, i, r;
    int root;
    track_t *t;
    ui_power_on();
    t = &trk[0];
    t->p[P_VOICE] = V_POLY;
    CHK(TP[P_SCALE].max + 1 == 12 && TP[P_CHRD].max == 9 && TP[P_VOIC].max == 3, "param ranges");
    for (s = 0; s < 12u; s++)
        for (root = 0; root < 12; root++) {
            uint32_t mask = 0;
            for (i = 0; i < SC[s].n && s; i++) mask |= 1u << SC[s].v[i];
            if (!s) mask = 0xFFFu;
            t->p[P_SCALE] = (int16_t)s; t->p[P_ROOT] = (int16_t)root; song.octave = 0;
            CHK(scale_mask(t) == mask, "scale mask");
            for (k = 0; k < 27u; k++) {
                uint32_t n = kb_map(t, k), pc = (53u + k + 120u - (uint32_t)root) % 12u;
                if (!s || (mask >> pc & 1u)) CHK(n == 53u + k, "in-scale key plays its own note");
                else CHK(n == KB_SILENT, "out-of-scale key is silent");
            }
        }
    t->p[P_SCALE] = 0; t->p[P_ROOT] = 0;
    for (ty = 0; ty < 10u; ty++)
        for (poly = 1; poly <= 4u; poly++) {
            uint8_t out[CHORD_MAX]; int32_t rr; uint16_t m; uint32_t n;
            t->p[P_CHRD] = (int16_t)ty; t->p[P_VOIC] = (int16_t)(poly - 1u);
            n = chord_make(t, 60, out, &rr, &m);
            if (poly == 1u) { CHK(n == 1u && out[0] == 60, "POLY 1: the key alone"); continue; }
            CHK(n == poly, "chord size = POLY");
            for (i = 0; i < n; i++) {
                int want = 60 + (poly == 4u ? C4[ty][i] : C3[ty][i]);
                CHK(out[i] == want, "chord tone");
            }
        }
    /* key into steps: SCALE C major, POLY 3 maj: C4 writes 60 64 67; C#4 writes nothing */
    t->p[P_SCALE] = 1; t->p[P_ROOT] = 0; t->p[P_CHRD] = 0; t->p[P_VOIC] = 2;
    track_defaults_steps(t); go_page(GR_ROLL); cursor_set(0); frame(); song.rec = 1;
    key_down(8); frame(); key_up(8); frame();
    CHK(t->step[0].n == 0u && ui.cursor == 0u, "C#4 outside C major: nothing stepped in");
    key_down(7); frame(); r = t->step[0].n; key_up(7); frame();
    CHK(r == 3u && t->step[0].note[0] == 60 && t->step[0].note[1] == 64 && t->step[0].note[2] == 67, "C4: C E G stepped in");
    song.rec = 0;

    /* (SEL redesign) RDM: a key asks for a new random fill (silent); notes in LOW..HI and in the scale; DENSITY the share */
    {
        uint32_t d, any, cnt, same, k2, bad = 0;
        step_t old[NSTEP];
        ui_power_on();
        t = TSEL;
        t->p[P_VOICE] = V_POLY; t->p[P_SLEN] = 32; t->p[P_SCALE] = 1; t->p[P_ROOT] = 0; t->p[P_VOIC] = 0;
        t->p[P_RHI] = 72; t->p[P_RLO] = 48; t->p[P_RDM] = 1;
        go_page(GR_ROLL); frame();
        for (d = 0; d < 3u; d++) {
            uint32_t tot = 0, pass;
            t->p[P_RDEN] = (int16_t)d;
            for (pass = 0; pass < 20u; pass++) {
                key_down(7); frame(); CHK(!gates(), "RDM: the key itself is silent"); key_up(7); frame();
                for (cnt = 0, k2 = 0; k2 < 32u; k2++) {
                    const step_t *st = &t->step[k2];
                    if (st->n) {
                        cnt++;
                        CHK(st->time == ST_NOTE && st->n == 1u && st->note[0] >= 48u && st->note[0] <= 72u &&
                            ((0xAB5u >> (st->note[0] % 12u)) & 1u), "RDM: a note in range and in C major");
                    }
                }
                tot += cnt;
            }
            CHK(tot > 640u * (15u + 25u * d) / 100u / 1u * 0u + 0u, "RDM: notes");
            CHK(tot * 100u / 640u >= 10u + 25u * d && tot * 100u / 640u <= 40u + 25u * d, d == 0 ? "RDM LOW ~25%" : d == 1 ? "RDM MID ~50%" : "RDM HIGH ~75%");
        }
        memcpy(old, t->step, sizeof old);
        key_down(7); frame(); key_up(7); frame();
        for (same = 1, k2 = 0; k2 < 32u; k2++) same &= old[k2].note[0] == t->step[k2].note[0] && old[k2].n == t->step[k2].n;
        CHK(!same, "RDM: every key press makes a new random pattern");
        t->p[P_SCALE] = 0; t->p[P_VOIC] = 2; t->p[P_CHRD] = 1; t->p[P_RDEN] = 2;
        key_down(7); frame(); key_up(7); frame();
        for (any = 0, k2 = 0; k2 < 32u; k2++) if (t->step[k2].n) { any = 1; CHK(t->step[k2].n == 3u && t->step[k2].note[1] == t->step[k2].note[0] + 3u && t->step[k2].note[2] == t->step[k2].note[0] + 7u, "RDM + POLY 3 min: a chord a step"); }
        CHK(any, "RDM: steps written");
        t->p[P_RDM] = 0; bad = 0;
        key_down(7); frame(); CHK(gates() > 0u, "RDM OFF: the key plays"); key_up(7); frame();
    }

    /* (Micro) a step in parts: the data, then the sequencer plays the parts */
    {
        uint32_t seen60 = 0, seen64 = 0, seen67 = 0, f;
        mic_t *m;
        ui_power_on();
        t = TSEL;
        t->p[P_VOICE] = V_POLY; t->p[P_SLEN] = 16;
        track_defaults_steps(t);
        t->step[0].time = ST_NOTE; t->step[0].n = 1; t->step[0].note[0] = 60; t->step[0].vel = 100;
        mic_set_div(t, 0, 4);
        CHK(mic_divs(t, 0) == 4 && mic[0].d[0][0].vel == 100 && mic[0].d[0][0].len == 4 && mic[0].d[0][0].note == 60,
            "MICRO: 4 parts from a note step: one long note");
        mic_cur = 0; mic_length(t, 0, -2);
        CHK(mic[0].d[0][0].len == 2, "MICRO: LENGTH 2");
        mic_cur = 2; m = mic_pick(t, 0, 1); m->note = 64; m->len = 2; m->vel = 90;
        mic_cur = 3; m = mic_pick(t, 0, 1);
        CHK(m == &mic[0].d[0][2] && m->note == 64, "MICRO: the note covering a part is the one picked");
        mic_set_div(t, 0, 8);
        CHK(mic_divs(t, 0) == 8 && mic[0].d[0][0].len == 4 && mic[0].d[0][4].note == 64 && mic[0].d[0][4].len == 4,
            "MICRO: 4 -> 8 parts keeps the notes in proportion");
        mic_set_div(t, 0, 4);
        mic_cur = 0; mic_vel(t, 0, -200);
        CHK(!mic[0].d[0][0].vel, "MICRO: VELOCITY 0 removes the note");
        mic_cur = 0; mic_pitch(t, 0, 7);
        CHK(mic[0].d[0][0].vel == 96 && mic[0].d[0][0].note == 67, "MICRO: PITCH on an empty part makes a note");
        mic_cur = 0; mic_start(t, 0, 1);
        CHK(!mic[0].d[0][0].vel && mic[0].d[0][1].note == 67, "MICRO: START moves it one part");
        mic_set_div(t, 0, 0);
        CHK(!mic_divs(t, 0) && !mic[0].d[0][1].vel, "MICRO: 0 parts: the step as ever, data gone");
        /* play: a one-step loop of 4 parts: 60, a rest, 64, 67, each a 1 part note */
        t->p[P_SLEN] = 1; t->p[P_SGATE] = 64; t->p[P_SSWING] = 0; song.g[G_SWING] = 0;
        memset(mic[0].d[0], 0, sizeof mic[0].d[0]);
        mic[0].div[0] = 4;
        mic[0].d[0][0].note = 60; mic[0].d[0][0].vel = 100; mic[0].d[0][0].len = 1;
        mic[0].d[0][2].note = 64; mic[0].d[0][2].vel = 100; mic[0].d[0][2].len = 1;
        mic[0].d[0][3].note = 67; mic[0].d[0][3].vel = 100; mic[0].d[0][3].len = 1;
        seq_start();
        {
            uint32_t sl = step_samples(t, div_samples((uint32_t)t->p[P_SDIV]), 0), b, at[4] = {0}, n = 0, v0;
            uint8_t nt[4] = {0};
            for (b = 0; b < sl / CTL * 2u; b++) {
                v0 = vage;
                seq_tick(t, CTL);
                for (; v0 < vage && n < 4u; v0++, n++) {
                    at[n] = b * CTL;
                    nt[n] = t->seq_n ? t->seq_notes[t->seq_n - 1u] : 0u;
                }
            }
            CHK(n >= 3u && nt[0] == 60u && nt[1] == 64u && nt[2] == 67u, "MICRO: the parts play 60 64 67 in order");
            CHK(n >= 3u && at[1] > at[0] + sl / 3u && at[1] < at[0] + sl * 2u / 3u + CTL, "MICRO: the third part starts half a step in");
            CHK(n >= 3u && at[2] > at[1] + sl / 8u && at[2] < at[1] + sl / 3u, "MICRO: the fourth a part (a quarter step) later");
        }
    }

    /* (Micro) the screens: SEQ page 2, the layer's KNOB 1, the micro page's knobs */
    {
        track_t *t2;
        mic_clear_all();
        ui_power_on();
        t2 = TSEL;
        t2->p[P_VOICE] = V_POLY; t2->p[P_SLEN] = 16;
        track_defaults_steps(t2);
        t2->step[2].time = ST_NOTE; t2->step[2].n = 1; t2->step[2].note[0] = 62; t2->step[2].vel = 80;
        go_title("NOTES"); frame();
        ui.cursor = 2;
        go_title("MICRO"); frame();
        CHK(str_eq(cur_page()->title, "MICRO") && cur_page()->graph == GR_MICRO, "MICRO is SEQ page 2");
        memset(host_screen, 0, sizeof host_screen); ui.force = 1; ui_draw();
        turn(EN_K1, 1); frame();
        CHK(!mic_divs(t2, 2), "MICRO page: no division: the knobs only say how");
        btn_down(B_SEQ); frames(800);
        CHK(ui.layer == LAYER_SEQ, "SEQ held opens the layer");
        turn(EN_K1, 4); frame();
        CHK(mic_divs(t2, 2) == 4 && mic[0].d[2][0].note == 62 && mic[0].d[2][0].len == 4, "SEQ held, KNOB 1: 4 parts of the step, its note long");
        memset(host_screen, 0, sizeof host_screen); ui.force = 1; ui_draw();
        turn(EN_K1, 40); frame();
        CHK(mic_divs(t2, 2) == 16, "  up to 16 parts");
        turn(EN_K1, -40); frame();
        CHK(!mic_divs(t2, 2) && !mic[0].d[2][0].vel, "  down to 0: the step as ever");
        turn(EN_K1, 4); frame();
        btn_up(B_SEQ); frames(300);                  /* (a layer letting go: its knobs are quiet a moment) */
        turn(EN_PRESET, 1); frame();
        turn(EN_K1, 2); frame();
        turn(EN_K3, 1); frame();
        CHK(mic_cur == 1 && mic[0].d[2][0].note == 64 && mic[0].d[2][0].len == 4, "MICRO page: PRESETS the part, KNOB 1 the pitch of the note over it");
        memset(host_screen, 0, sizeof host_screen); ui.force = 1; ui_draw();
        go_title("NOTES"); frame();
    }

    /* (Micro) the main screen and the micro page: a step in parts is white and kept; REC + EDIT on the micro page clears
     * a part's note and goes on; the last note gone clears the step */
    {
        track_t *t3;
        mic_clear_all();
        ui_power_on();
        t3 = TSEL;
        t3->p[P_VOICE] = V_POLY; t3->p[P_SLEN] = 16;
        track_defaults_steps(t3);
        t3->step[1].time = ST_NOTE; t3->step[1].n = 1; t3->step[1].note[0] = 60; t3->step[1].vel = 90;
        t3->step[2].time = ST_NOTE; t3->step[2].n = 1; t3->step[2].note[0] = 62; t3->step[2].vel = 90;
        go_title("NOTES"); frame();
        ui.cursor = 1;
        mic_set_div(t3, 1, 4);
        mic_cur = 0; mic_length(t3, 1, -2);                    /* the long note 2 parts, then a second note on part 3 */
        mic_cur = 2; mic_pitch(t3, 1, 4);
        song.rec = 1u << song.sel;
        press(B_EDIT); frames(300);
        CHK(t3->step[1].time == ST_NOTE && t3->step[1].n == 1 && mic_divs(t3, 1) == 4 && ui.cursor == 2,
            "MAIN: REC + EDIT on a step in parts: kept, the cursor goes on");
        ui.cursor = 2;
        press(B_EDIT); frames(300);
        CHK(t3->step[2].time == ST_REST || !t3->step[2].n, "MAIN: REC + EDIT clears a plain step as ever");
        ui.cursor = 1;
        go_title("MICRO"); frame();
        mic_cur = 0;
        press(B_EDIT); frames(300);
        CHK(!mic[0].d[1][0].vel && mic[0].d[1][2].vel && mic_cur == 1 && mic_divs(t3, 1) == 4,
            "MICRO: REC + EDIT clears the part's note (the long one) and goes on to the next part");
        mic_cur = 2;
        press(B_EDIT); frames(300);
        CHK(!mic_divs(t3, 1) && !t3->step[1].n, "MICRO: the last note cleared: the step goes, as a plain step");
        song.rec = 0;
        t3->step[3].time = ST_NOTE; t3->step[3].n = 1; t3->step[3].note[0] = 65; t3->step[3].vel = 90;
        mic_set_div(t3, 3, 2);
        ui.cursor = 3;
        go_title("NOTES"); frame();
        key_down(7); frame(); key_up(7); frame();
        CHK(t3->step[3].note[0] == 65 && mic_divs(t3, 3) == 2, "MAIN: keys on a step in parts change nothing");
        go_title("MICRO"); frame();
        mic_cur = 0; mic_vel(t3, 3, -200);
        CHK(mic_divs(t3, 3) == 2, "MICRO: the step lives while a note is left (none yet here)");
    }

    /* (Micro) an empty step divided: it gets a note (white on NOTES); back to 0 parts: empty again */
    {
        track_t *t4;
        mic_clear_all();
        ui_power_on();
        t4 = TSEL;
        t4->p[P_VOICE] = V_POLY; t4->p[P_SLEN] = 16;
        track_defaults_steps(t4);
        mic_set_div(t4, 5, 4);
        CHK(t4->step[5].time == ST_NOTE && t4->step[5].n == 1 && t4->step[5].note[0] == 60 && mic[0].d[5][0].vel == 96 &&
            mic[0].d[5][0].len == 4, "MICRO: an empty step divided gets a note (C4), long over the parts");
        mic_set_div(t4, 5, 8);
        CHK(t4->step[5].n == 1 && mic_divs(t4, 5) == 8, "  another division keeps it");
        mic_set_div(t4, 5, 0);
        CHK(t4->step[5].n == 0 && t4->step[5].time == ST_REST && !mic_divs(t4, 5), "  0 parts: the step is empty again");
        t4->step[6].time = ST_NOTE; t4->step[6].n = 1; t4->step[6].note[0] = 70; t4->step[6].vel = 50;
        mic_set_div(t4, 6, 3); mic_set_div(t4, 6, 0);
        CHK(t4->step[6].n == 1 && t4->step[6].note[0] == 70 && t4->step[6].vel == 50, "  a step that had a note keeps it at 0 parts");
    }

    /* (Sheets) JUN6 / PRO5: PRESETS the group, SELECT the rows, the knobs the row's four; every slot in a group once */
    {
        track_t *t5;
        uint32_t e, g, r, k, seen[NXSLOT], dead;
        for (e = 0; e < 2u; e++) {
            memset(seen, 0, sizeof seen);
            for (g = 0; g < XS[e].n; g++)
                for (r = 0; r < XS[e].g[g].nrow; r++)
                    for (k = 0; k < 4u; k++)
                        if (XS[e].g[g].slot[r][k] != XS_NONE)
                            seen[XS[e].g[g].slot[r][k]]++;
            for (k = 0, dead = 0; k < NXSLOT; k++) {
                const param_desc_t *d = &ENGINES[e ? ENGI_PRO5 : ENGI_JUN6]->xedit[k];
                if (k < ENGINES[e ? ENGI_PRO5 : ENGI_JUN6]->nx && d->label[0] != '-')
                    CHK(seen[k] == 1u, e ? "PRO5 sheet: every slot in one group, once" : "JUN6 sheet: every slot in one group, once");
                else
                    dead += seen[k];
            }
            CHK(dead == 0u, "a dead slot is in no group");
        }
        ui_power_on();
        t5 = TSEL;
        set_engine_of(t5, ENGI_PRO5); t5->engine = t5->eng_req; frames(30);
        CHK(page_by_title("P5 SOUND") && !page_by_title("ENGINE 1") && !page_by_title("J6 SOUND"), "PRO5: its sheet, not the ENGINE pages");
        go_title("P5 SOUND"); frames(30);
        CHK(xs_grp[1] == 0 && xs_win[1] == 0 && str_eq(cur_page()->title, "P5 SOUND"), "PRO5 sheet opens on OSC A");
        turn(EN_PRESET, 1); frames(30);
        CHK(xs_grp[1] == 1u && xs_win[1] == 0, "  PRESETS: the next group (OSC B)");
        turn(EN_SELECT, 1); frames(30);
        CHK(xs_win[1] == 1u && str_eq(cur_page()->title, "P5 SOUND"), "  SELECT: the group's next row");
        {
            int16_t before = t5->p[P_X0 + 11];
            turn(EN_K4, 5); frames(10);
            CHK(t5->p[P_X0 + 11] == before + 5, "  KNOB 4: the row's fourth value (PW B)");
        }
        turn(EN_PRESET, 20); frames(30);
        CHK(xs_grp[1] == 8u && xs_win[1] == 0, "  PRESETS to the last group, the row back at the first");
        memset(host_screen, 0, sizeof host_screen); ui.force = 1; ui_draw();
        set_engine_of(t5, ENGI_JUN6); t5->engine = t5->eng_req; frames(30);
        CHK(page_by_title("J6 SOUND") && !page_by_title("P5 SOUND") && !page_by_title("ENGINE 1"), "JUN6: its sheet");
        go_title("J6 SOUND"); frames(30);
        turn(EN_PRESET, 5); frames(30);
        CHK(xs_grp[0] == 3u, "JUN6: four groups, the last ENV");
        turn(EN_SELECT, 1); frames(30);
        turn(EN_K1, 3); frames(10);
        CHK(xs_win[0] == 1u && t5->p[P_X0 + 22] == 1, "  ENV's second row: KNOB 1 is ENV POL");
        memset(host_screen, 0, sizeof host_screen); ui.force = 1; ui_draw();
        set_engine_of(t5, 0); t5->engine = t5->eng_req; frames(30);
        CHK(!page_by_title("J6 SOUND") && !page_by_title("P5 SOUND"), "another engine: neither sheet");
    }
    printf(fails ? "sel_test: %d FAILED\n" : "sel_test: ok\n", fails);
    return fails != 0;
}
