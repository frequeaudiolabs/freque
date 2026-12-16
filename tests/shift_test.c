/* SPDX-License-Identifier: GPL-3.0-only */
/* (Micro) SEQ held, KNOB 2: the whole pattern rotated, automation and parts with it. */
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"
static int fails;
#define CHK(c, msg) do { if (!(c)) { printf("FAIL: %s\n", msg); fails++; } } while (0)
int main(void)
{
    track_t *t;
    step_t was[NSTEP];
    mic_set_t mw;
    uint32_t len, i;
    ui_power_on();
    t = TSEL;
    for (len = 1; len <= 64u; len++) {                     /* right then left: as before */
        t->p[P_SLEN] = (int16_t)len;
        for (i = 0; i < NSTEP; i++) { memset(&t->step[i], 0, sizeof t->step[i]); t->step[i].note[0] = (uint8_t)i; }
        memset(mic, 0, sizeof mic);
        memcpy(was, t->step, sizeof was);
        CHK(seq_rotate1(t, 1), "right");
        CHK(t->step[0].note[0] == len - 1u, "end wraps to the start");
        for (i = len; i < NSTEP; i++) CHK(t->step[i].note[0] == i, "past LEN stays");
        CHK(seq_rotate1(t, 0) && !memcmp(was, t->step, sizeof was), "left puts it back");
    }
    t->p[P_SLEN] = 16; memset(mic, 0, sizeof mic);          /* parts and automation move along */
    mic_set_div(t, 15, 4);
    CHK(motion_set_event(t, 15, P_LEVEL, 50) == 0, "event");
    mw = mic[0];
    CHK(seq_rotate1(t, 1), "parts right");
    CHK(mic[0].div[0] == 4 && !mic[0].div[15] && (mic[0].made & 1u) && !(mic[0].made >> 15), "parts wrapped");
    CHK((motion.event[0].place & 63u) == 0u, "automation wrapped");
    CHK(seq_rotate1(t, 0) && !memcmp(&mw, &mic[0], sizeof mw), "parts back");
    t->p[P_SLEN] = 32;                                      /* parts never past step 16 */
    CHK(!seq_rotate1(t, 1) && mic[0].div[15] == 4, "refused: nothing changed");
    /* the real controls: SEQ held, KNOB 2, OCT- */
    ui_power_on(); t = TSEL; t->p[P_SLEN] = 16; track_defaults_steps(t); memset(mic, 0, sizeof mic);
    t->step[0].n = 1; t->step[0].time = ST_NOTE; t->step[0].note[0] = 60;
    go_page(GR_ROLL); frame();
    layer_opened(LAYER_SEQ); seq_shift_knob(3);
    CHK(t->step[3].n == 1 && sh_n == 3, "+3");
    seq_shift_undo();
    CHK(t->step[0].n == 1 && !t->step[3].n && !sh_n, "undone");
    ui_power_on(); t = TSEL; t->p[P_SLEN] = 16; track_defaults_steps(t); memset(mic, 0, sizeof mic);
    t->step[0].n = 1; t->step[0].time = ST_NOTE; t->step[0].note[0] = 60;
    go_page(GR_ROLL); frame();
    btn_down(B_SEQ); frames(800);
    turn(EN_K2, 1); frame(); turn(EN_K2, 1); frame();
    btn_up(B_SEQ); frames(400);
    CHK(t->step[2].n == 1 && !t->step[0].n, "SEQ held + KNOB 2 twice, let go: kept at step 3");
    btn_down(B_SEQ); frames(800);
    turn(EN_K2, -1); frame(); turn(EN_K2, -1); frame();
    btn_up(B_SEQ); frames(400);
    CHK(t->step[0].n == 1 && !t->step[2].n, "the same the other way: back");
    printf("shift_test: %d failures\n", fails);
    return fails != 0;
}
