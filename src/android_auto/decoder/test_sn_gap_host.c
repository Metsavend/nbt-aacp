/* Host test of nbt_screen_nav.h's sn_gap_ms(): how often the Waze reader takes a picture.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 *   gcc -std=gnu99 -Wall -Wextra -Wno-unused-function -Isrc/android_auto/decoder \
 *       src/android_auto/decoder/test_sn_gap_host.c -lm -o test_gap && ./test_gap
 */
#include <stdio.h>
#include "nbt_screen_nav.h"

static int g_bad, g_n;
static void check(const char* what, int ok) { ++g_n; if (!ok) { ++g_bad; printf("FAIL %s\n", what); } }

int main(void)
{
    /* key frames and the software decoder: as before readback */
    check("to confirm, a key frame asked for", sn_gap_ms(1, 1, 400, 1, 0) == 0);
    check("to confirm", sn_gap_ms(1, 0, 0, 0, 0) == 500);
    check("near the turn", sn_gap_ms(0, 1, 999, 0, 0) == 500 && sn_gap_ms(0, 1, 999, 1, 0) == 500);
    check("far from it", sn_gap_ms(0, 1, 1000, 0, 0) == 2500);
    check("no card", sn_gap_ms(0, 0, 0, 0, 0) == 2500 && sn_gap_ms(0, 0, 0, 1, 0) == 2500);
    /* readback */
    check("readback: to confirm", sn_gap_ms(1, 1, 400, 0, 1) == 250);
    check("readback: near the turn", sn_gap_ms(0, 1, 999, 0, 1) == 350);
    check("readback: no card", sn_gap_ms(0, 0, 0, 0, 1) == 500);
    check("readback: far from it", sn_gap_ms(0, 1, 1000, 0, 1) == 1000);
    printf("%d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
