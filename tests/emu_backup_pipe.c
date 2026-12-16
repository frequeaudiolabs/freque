/* SPDX-License-Identifier: GPL-3.0-only */
/* The emulator's backup (web_bk) on stdin / stdout, for tests/emu_backup_test.mjs. "S": a song to carry. */
#include "../web/emu/felucca_web.c"
static void run(uint32_t ms) { uint32_t i; for (i = 0; i < ms * 44u / 128u; i++) web_render(128); }
int main(void)
{
    static char line[8192];
    web_nor_erase();
    web_boot();
    run(1000);
    while (fgets(line, sizeof line, stdin)) {
        if (line[0] == 'S') {
            web_test_heavy();
            mic_set_div(&trk[0], 3, 5);
            trk[0].engine = trk[0].eng_req = ENGI_PRO5;/* (an engine with its own slots) */
            p5_seed(trk[0].p, 0);
            memset(trk[0].p + P_E0, 0, 8 * sizeof trk[0].p[0]);
            trk[0].p[P_X0] = 77;
        } else {
            char *p = line;
            uint32_t cmd = (uint32_t)strtoul(p, &p, 10), n = 0, len, i;
            while (*p && *p != '\n')
                web_bk_req[n++] = (uint8_t)strtoul(p, &p, 10);
            len = web_bk(cmd, n);
            for (i = 0; i < len; i++)
                printf("%u ", ed_out[i]);
        }
        printf("\n");
        fflush(stdout);
        run(5);
    }
    return 0;
}
