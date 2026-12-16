/* SPDX-License-Identifier: GPL-3.0-only */
/* The emulator's .syx export (web/emu/felucca_web.c web_syx): every PRO5, JUN6 and AJ6 preset out and back in. */
#include "../web/emu/felucca_web.c"
int main(void)
{
    track_t *t;
    int16_t want[P_X0 + NXSLOT], got[P_X0 + NXSLOT];
    uint32_t pi, n, fails = 0;
    web_nor_erase();
    web_boot();
    t = TSEL;
    memset(t->p + P_E0, 0, 8 * sizeof t->p[0]);
    t->engine = ENGI_PRO5;
    for (pi = 0; pi < P5_NALL; pi++) {
        p5_patch_t back;
        t->preset = (uint8_t)pi;
        p5_seed(t->p, pi);
        memcpy(web_syx_nm, "TEST", 5);
        n = web_syx();
        p5_patch_init(&back);
        if (n != 159u || !p5_patch_decode(&back, web_syx_out, n)) { fails++; continue; }
        memcpy(want, t->p, sizeof want);
        memcpy(got, t->p, sizeof got);
        for (uint32_t k = 0; k < NXSLOT; k++) {
            int32_t v = back.raw[P5_XMAP[k]];
            got[P_X0 + k] = (int16_t)(P5_X[k].max == 1 ? v != 0 : clamp(v, P5_X[k].min, P5_X[k].max));
        }
        fails += memcmp(want, got, sizeof want) != 0 || memcmp(back.raw + 65, "TEST ", 5) != 0;
    }
    t->engine = ENGI_JUN6;
    for (pi = 0; pi < J6_NALL; pi++) {
        t->preset = (uint8_t)pi;
        j6_seed(t->p, pi);
        t->p[P_CHOR] = (int16_t)(pi % 3u == 0u ? 0 : pi % 3u == 1u ? 45 : 70);
        n = web_syx();
        if (n != 24u || web_syx_out[23] != 0xF7) { fails++; continue; }
        memcpy(want, t->p, sizeof want);
        j6_seed_raw(t->p, web_syx_out + 5);
        fails += memcmp(want, t->p, sizeof want) != 0 || ((web_syx_out[5 + J6_SW1] & 32) != 0) != (pi % 3u == 0u);
    }
    t->engine = ENGI_AJ6;
    for (pi = 0; pi < AJ_NALL; pi++) {                 /* AJ6's own frame: F0 7D 41 4A 36 <32 values> F7 */
        t->preset = (uint8_t)pi;
        aj_seed(t->p, pi);
        n = web_syx();
        if (n != 38u || web_syx_out[37] != 0xF7 || web_syx_out[1] != 0x7D || web_syx_out[2] != 0x41 || web_syx_out[3] != 0x4A ||
            web_syx_out[4] != 0x36) { fails++; continue; }
        memcpy(want, t->p, sizeof want);
        aj_seed_raw(t->p, web_syx_out + 5);
        fails += memcmp(want, t->p, sizeof want) != 0;
    }
    t->p[P_E0] = 10; t->p[P_E6] = 5; t->p[P_E7] = 7;        /* EDIT's offsets are folded in: CUTOFF, T1, T4 */
    aj_seed(t->p, 0);
    n = web_syx();
    fails += n != 38u || web_syx_out[5 + 12] != 110 || web_syx_out[5 + 21] != 5 || web_syx_out[5 + 27] != 37;
    memset(t->p + P_E0, 0, 8 * sizeof t->p[0]);
    t->engine = 0;
    fails += web_syx() != 0u;
    /* two sample files for the bank generators */
    for (pi = 0; pi < 3u; pi++) {
        FILE *f = fopen(pi == 2u ? "build/syxt/ajuno/01_A.syx" : pi ? "build/syxt/jun6/01_A.syx" : "build/syxt/pro5/01_A.syx", "wb");
        t->engine = pi == 2u ? ENGI_AJ6 : pi ? ENGI_JUN6 : ENGI_PRO5;
        t->preset = 0;
        if (pi == 2u) aj_seed(t->p, 0); else if (pi) j6_seed(t->p, 0); else p5_seed(t->p, 0);
        n = web_syx();
        if (f) { fwrite(web_syx_out, 1, n, f); fclose(f); }
    }
    printf("syx_export_test: %u presets + %u presets + %u presets, %u failures\n", (unsigned)P5_NALL, (unsigned)J6_NALL, (unsigned)AJ_NALL,
           (unsigned)fails);
    return fails != 0;
}
