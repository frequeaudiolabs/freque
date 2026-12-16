/* SPDX-License-Identifier: GPL-3.0-only */
/* Skiff's pattern pool (firmware/src/bank.c) against simulated NOR flash, with storage.c, user presets and projects
 * as the firmware has them:
 *   a pattern kept exactly as played (every step field, NUDGE, LEN DIV SWING GATE DIR, automation and locks) and
 *   loaded back whole, over a power cycle; the pool's sectors inside the store, apart from every other object and from
 *   the package's BTIF; a write torn at any page leaves the pattern as it was; a damaged newest copy falls back to the
 *   copy before; writes go round the spare sectors; the sequence wraps; nothing is written while the transport runs.
 *   (phase 5) Each track's list names pool patterns; what a track has is kept as the pattern it is on (waiting, then
 *   written at the quiet stop), a new one gets the first free id and the entry it is on (or the first empty one);
 *   PATTERNS FULL; an erased entry; a pattern without room for its automation keeps its own. Live switching: an entry
 *   staged while playing comes in at its launch point (LOOP BAR BEAT NOW) whole, with its automation, what went out
 *   kept; cancelled, replaced, at once when stopped first, never over a project loaded; a switch only with room to
 *   keep what goes out. Scenes.
 * The SAVE > PATTERNS page: tests/ui_test.c test_bank. Built and run by tests/run_tests.sh. */
#ifndef BOARD_SMK37
#define BOARD_SMK37 0                                   /* -DBOARD_SMK37=1: the pool on the SMK-37 Pro layout */
#endif
#define main hostsim_main
#include "hostsim.c"
#undef main

static int32_t fm1_enc_take(uint32_t e) { (void)e; return 0; }
static void fm1_irq_off(void) {}
static void fm1_irq_on(void) {}
static void lcd_sync(void) {}
static void lcd_power(uint32_t s) { (void)s; }
static void lcd_wake_now(void) {}
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *p)
{ (void)x; (void)y; (void)w; (void)h; (void)p; }
#define FELUCCA_FLASH 1
#include "../firmware/src/gfx.c"
#include "../firmware/src/panel.c"
#include "../firmware/src/ui.c"
#include "../firmware/src/menu_items.c"
static void panel_setup(void) {}

static uint8_t nor[0x100000], flash_ok = 1;
static int fail_after = -1, erase_fail;
static uint32_t erases[256];                      /* per sector (offset >> 12) */
static int st_read(uint32_t off, void *dst, uint32_t n) { memcpy(dst, nor + off, n); return 0; }
static int st_erase(uint32_t off)
{
    erases[(off >> 12) & 255u]++;
    if (erase_fail)
        return -8;
    memset(nor + off, 0xFF, 4096);
    return 0;
}
static int st_prog(uint32_t off, const void *src, uint32_t n)   /* (fail_after: the power goes after that many) */
{
    const uint8_t *s = src;
    uint32_t i;
    if (fail_after == 0)
        return -9;
    if (fail_after > 0)
        fail_after--;
    for (i = 0; i < n; i++)
        nor[off + i] &= s[i];
    return 0;
}
static uint32_t irq_save(void) { return 0; }
static void irq_restore(uint32_t f) { (void)f; }
static void fm1_wdt_feed(void) {}
static uint32_t fl_jedec_ram(void) { return 0; }
static void fl_plain_window_init(void) {}
#define FL_FAR(fn) (fn)
#include "../firmware/src/storage.c"
#include "../firmware/src/upreset.c"
#include "../firmware/src/project.c"
#include "../firmware/src/bank.c"


/* the parts of the UI this test does not include (the pattern bank is what it is about) */
static int32_t accel(uint32_t role, int32_t s, int32_t range) { (void)role; (void)range; return s; }
static void ed_open(step_t *w, const track_t *t, uint32_t len) { (void)w; (void)t; (void)len; }
static void ed_close(track_t *t, step_t *w, uint32_t len, uint64_t keep) { (void)t; (void)w; (void)len; (void)keep; }
static void tl_undo_take(track_t *t, const char *name) { (void)t; (void)name; }
static void sound_name(const track_t *t, char *b) { (void)t; b[0] = 0; }
static const sheet_t *sheet_of(uint32_t g) { (void)g; return 0; }

static int check(const char *what, int ok)
{
    printf("bank: %-72s %s\n", what, ok ? "ok" : "FAIL");
    return ok ? 0 : 1;
}

static void fresh(void)                           /* a new unit: flash erased, the tracks at power-on, the lists empty */
{
    memset(nor, 0xFF, sizeof nor);
    memset(erases, 0, sizeof erases);
    memset(&song, 0, sizeof song);
    sel_set(0);
    memset(trk, 0, sizeof trk);
    memset(&ui, 0, sizeof ui);
    memset(&motion, 0, sizeof motion);
    memset(proj_slot, 0, sizeof proj_slot);
    host_tracks_init();
    undo_clear();
    flash_ok = 1;
    fail_after = -1;
    erase_fail = 0;
    bk_song = 0;                                  /* (songs) the music's bank: song A's */
    bank_boot();
    lists_clear();
    motion_lost = 0;
    memset(launch_q, 0, sizeof launch_q);
    memset((void *)mute_arm, 0, sizeof mute_arm);
    transport_req = 0;
}
static void power_cycle(void) { bank_boot(); }    /* (the RAM gone: the pool read from flash again) */
static uint32_t erases_total(void)
{
    uint32_t i, n = 0;
    for (i = 0; i < 256u; i++)
        n += erases[i];
    return n;
}


static void qmic(mic_set_t *m) { mic_get_s(m, launch_q[0].ms + MIC_Q - 1u, MIC_Q); }
static int fails;
#define CHK(c, msg) do { if (!(c)) { printf("FAIL: %s\n", msg); fails++; } } while (0)

static void note_step(track_t *t, uint32_t i, uint32_t n)
{
    step_t *s = &t->step[i];
    s->time = ST_NOTE; s->n = 1; s->note[0] = (uint8_t)n; s->vel = 90;
}
static void mic_note(uint32_t k, uint32_t i, uint32_t j, uint32_t note, uint32_t len)
{
    mic[k].d[i][j].note = (uint8_t)note; mic[k].d[i][j].vel = 80; mic[k].d[i][j].len = (uint8_t)len;
}

int main(void)
{
    track_t *t;
    uint32_t a, b;
    static mic_set_t keep;
    fresh();
    t = &trk[0];
    t->p[P_SLEN] = 16;
    note_step(t, 1, 60); note_step(t, 3, 64); note_step(t, 5, 67);
    mic_clear_all();
    mic[0].div[1] = 4;  mic_note(0, 1, 0, 60, 2); mic_note(0, 1, 2, 62, 1); mic_note(0, 1, 3, 65, 1);
    mic[0].div[3] = 16; mic_note(0, 3, 0, 64, 16);
    mic[0].div[5] = 3;  mic_note(0, 5, 1, 70, 2); mic[0].made = 1u << 5;
    memcpy(&keep, &mic[0], sizeof keep);
    CHK(keep_all() == 0, "keep_all");
    a = trk_pat(0);
    CHK(a != PAT_NONE, "the track is on a pattern");
    power_cycle();
    mic_clear_all();
    CHK(pat_load(&trk[0], a) == 0, "the pattern loads");
    CHK(!memcmp(&mic[0], &keep, sizeof keep), "PERSIST: the steps in parts come back whole from flash after a power cycle");
    /* a pattern without them: the working data goes with the pattern */
    trk_pid[0] = 0; lists.cur[0] = 1;                  /* a new pattern on the next entry */
    t = &trk[0];
    track_defaults_steps(t);
    note_step(t, 1, 60); note_step(t, 3, 64); note_step(t, 5, 67);       /* the same steps, none in parts */
    CHK(keep_all() == 0, "keep B");
    b = trk_pat(0);
    CHK(b != PAT_NONE && b != a, "PERSIST: the same steps without steps in parts is another pattern, not the same one");
    {
        mic_set_t zero;
        memset(&zero, 0, sizeof zero);
        CHK(!memcmp(&mic[0], &zero, sizeof zero), "  and the track has none");
    }
    CHK(pat_load(&trk[0], a) == 0 && !memcmp(&mic[0], &keep, sizeof keep), "PERSIST: loading A brings them back");
    CHK(pat_load(&trk[0], b) == 0 && !mic[0].div[1] && !mic[0].div[3] && !mic[0].div[5], "PERSIST: loading B leaves none");
    /* an edit is kept: the pattern is changed (a hash of its record) */
    CHK(pat_load(&trk[0], a) == 0, "A again");
    mic_note(0, 1, 1, 61, 1);
    CHK(keep_all() == 0, "keep the edit");
    mic_clear_all();
    power_cycle();
    CHK(pat_load(&trk[0], a) == 0 && mic[0].d[1][1].vel == 80 && mic[0].d[1][1].note == 61,
        "PERSIST: a part's note edited is kept in the same pattern");
    /* too big: 16 steps of 16 parts, every one a note: partly saved, said so, the earlier steps whole */
    track_defaults_steps(&trk[0]);
    {
        uint32_t i, j;
        for (i = 0; i < 16u; i++) {
            note_step(&trk[0], i, 50u + i);
            mic[0].div[i] = 16;
            for (j = 0; j < 16u; j++)
                mic_note(0, i, j, 40u + j, 1);
        }
    }
    mic_big = 0; mic_big_sig = 0;
    CHK(keep_all() == 0, "keep the big one");
    CHK(mic_big == 1, "PERSIST: a pattern too big says so (MICRO TOO BIG)");
    {
        uint32_t id = trk_pat(0), i, kept = 0;
        mic_clear_all();
        CHK(pat_load(&trk[0], id) == 0, "load the big one");
        for (i = 0; i < 16u; i++)
            kept += mic[0].div[i] != 0u;
        CHK(kept >= 4u && kept < 16u, "  the first steps are whole, the later ones left out");
        for (i = 0; i < kept; i++)
            CHK(mic[0].div[i] == 16 && mic[0].d[i][15].note == 55u, "  a kept step is whole");
    }
    /* a record written before steps in parts: its stream bytes 0: none; and automation takes the room first */
    {
        uint8_t r[BK_REC];
        mic_set_t m;
        memset(r, 0, sizeof r);
        r[0] = BK_VER;
        mic_get(&m, r, BK_REC);
        CHK(!m.div[1] && !m.made, "PERSIST: a record before: no steps in parts");
        r[7] = 64;                                  /* 64 events: no room */
        memset(&m, 0, sizeof m);
        m.div[0] = 2; mic_note(0, 0, 0, 60, 2);
        memcpy(&m, &mic[0], 0);
        mic_put(r, BK_REC, &mic[0]);
        mic_get(&m, r, BK_REC);
        CHK(!m.div[0], "PERSIST: a pattern with its 64 events full has no room: none kept");
    }

    /* live switching: B is staged while A plays; at the swap A's go out into the queue (kept with A), B's come in */
    {
        uint32_t ida, idb;
        mic_set_t zero, qm;
        memset(&zero, 0, sizeof zero);
        fresh();
        mic_clear_all();
        t = &trk[0];
        t->p[P_SLEN] = 16;
        note_step(t, 1, 60); note_step(t, 3, 64);
        mic[0].div[1] = 4; mic_note(0, 1, 0, 60, 4);
        mic[0].div[3] = 2; mic_note(0, 3, 1, 67, 1);
        memcpy(&keep, &mic[0], sizeof keep);
        CHK(keep_all() == 0, "live: keep A");
        ida = trk_pat(0);
        trk_pid[0] = 0; lists.cur[0] = 1;
        track_defaults_steps(t);
        note_step(t, 2, 62);
        CHK(keep_all() == 0, "live: keep B");
        idb = trk_pat(0);
        CHK(idb != ida && ent_go(0, 0) == 0 && trk_pat(0) == ida && !memcmp(&mic[0], &keep, sizeof keep), "live: on A, its parts in");
        song.playing = 1;
        CHK(bank_switch(0, 1) == 0, "live: B staged");
        qmic(&qm);
        CHK(qm.div[1] == 0 && qm.div[3] == 0, "live: B's queue holds none");
        launch_swap(&trk[0]);
        CHK(!memcmp(&mic[0], &zero, sizeof zero), "live: B in: the track has none");
        qmic(&qm);
        CHK(!memcmp(&qm, &keep, sizeof keep), "live: A's parts went out into the queue");
        song.playing = 0;
        CHK(keep_all() == 0, "live: what went out kept");
        CHK(pat_load(&trk[0], ida) == 0 && !memcmp(&mic[0], &keep, sizeof keep), "live: A still has its parts after going out");
        song.playing = 1;
        CHK(bank_switch(0, 1) == 0, "live: B staged again");
        launch_swap(&trk[0]);
        song.playing = 0;
        CHK(keep_all() == 0, "live: kept");
        song.playing = 1;
        CHK(bank_switch(0, 0) == 0, "live: A staged");
        qmic(&qm);
        CHK(!memcmp(&qm, &keep, sizeof keep), "live: A staged: its parts are in the queue");
        launch_swap(&trk[0]);
        song.playing = 0;
        CHK(!memcmp(&mic[0], &keep, sizeof keep), "live: A swapped in: its parts are the track's");
    }
    printf(fails ? "micro_persist_test: %d FAILED\n" : "micro_persist_test: ok\n", fails);
    return fails != 0;
}
