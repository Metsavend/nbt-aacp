/* Host test of nbt_screen_nav.h's sn_hangs(): Waze's card that stands still while the car drives on.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 *   gcc -std=gnu99 -Wall -Wextra -Wno-unused-function -Isrc/android_auto/decoder \\
 *       src/android_auto/decoder/test_screen_nav_hang_host.c -lm -o test_hang && ./test_hang
 */
#include <stdio.h>
#include "nbt_screen_nav.h"

static int g_failed, g_checks;
static struct sn_hang H;
static long long T;

static void check(const char* what, int ok)
{
    ++g_checks;
    if (!ok) {
        printf("FAIL %s\n", what);
        g_failed = 1;
    }
}

static struct sn_result card(const char* text, int unit, int type)
{
    struct sn_result r;
    memset(&r, 0, sizeof(r));
    snprintf(r.dist_text, sizeof(r.dist_text), "%s", text);
    r.unit = unit;
    r.type = type;
    return r;
}

/* the same card for s seconds at kmh, a reading a second: the seconds until it counts as hung, -1 = never */
static int hold(const char* text, int unit, double kmh, int s)
{
    const struct sn_result r = card(text, unit, 8);
    int i;
    for (i = 1; i <= s; ++i) {
        T += 1000;
        if (sn_hangs(&H, &r, kmh, T))
            return i;
    }
    return -1;
}

static void fresh(void)
{
    memset(&H, 0, sizeof(H));
    T = 1000;
}

static int unit_of2(int h, int w0, int h0, int d0, int w1, int h1, int d1)
{
    const int base = 100, l[2] = {0, 1};
    memset(&sn, 0, sizeof(sn));
    sn.c[0].x0 = 10; sn.c[0].x1 = 10 + w0 - 1; sn.c[0].y1 = base + d0; sn.c[0].y0 = sn.c[0].y1 - h0 + 1;
    sn.c[1].x0 = 40; sn.c[1].x1 = 40 + w1 - 1; sn.c[1].y1 = base + d1; sn.c[1].y0 = sn.c[1].y1 - h1 + 1;
    return sn_unit(l, 2, h, base);
}

static int unit_of1(int h, int w0, int h0, int d0)
{
    const int base = 100, l[1] = {0};
    memset(&sn, 0, sizeof(sn));
    sn.c[0].x0 = 10; sn.c[0].x1 = 10 + w0 - 1; sn.c[0].y1 = base + d0; sn.c[0].y0 = sn.c[0].y1 - h0 + 1;
    return sn_unit(l, 1, h, base);
}

static void check_units(void)
{
    /* Real units at digit height h = 30 (measured across Windows bold sans-serif fonts) */
    check("unit: m", unit_of1(30, 31, 22, 0) == 1);
    check("unit: merged ft", unit_of1(30, 29, 31, 0) == 6);
    check("unit: km", unit_of2(30, 20, 31, 0, 31, 22, 0) == 3);
    check("unit: mi", unit_of2(30, 31, 22, 0, 7, 31, 0) == 5);
    check("unit: yd", unit_of2(30, 22, 31, 8, 22, 31, 0) == 7);
    check("unit: ft (clean)", unit_of2(30, 16, 31, 0, 15, 28, 0) == 6);
    check("unit: ft (slightly blurred/short t)", unit_of2(30, 19, 30, 0, 17, 25, 0) == 6);
    /* Street abbreviations without a trailing dot must not match ft */
    check("unit: Rd (no dot) rejected", unit_of2(30, 24, 30, 0, 21, 31, 0) == 0);
    check("unit: Ln rejected", unit_of2(30, 19, 30, 0, 21, 22, 0) == 0);
    check("unit: Dr rejected", unit_of2(30, 24, 30, 0, 14, 22, 0) == 0);
    check("unit: Av rejected", unit_of2(30, 27, 30, 0, 22, 22, 0) == 0);
    check("unit: Ct rejected", unit_of2(30, 23, 30, 0, 15, 28, 0) == 0);
}

int main(void)
{
    char t[12];
    int i, n, bad = 0;
    check_units();
    fresh();   /* the car's: 480 m at 40 to 65 km/h */
    n = hold("480", 1, 45, 300);
    check("Waze hung at 480 m, 45 km/h: seen after 150 m", n >= 12 && n <= 15);
    {
        const struct sn_result r = card("470", 1, 8);
        T += 1000;
        check("it changes: used again at once", !sn_hangs(&H, &r, 45, T));
    }
    fresh();
    check("standing at a light for 10 minutes: not hung", hold("120", 1, 0, 600) == -1);
    fresh();
    check("the speed not known: never", hold("480", 1, -1, 600) == -1);
    fresh();   /* a whole approach: 10 m steps at 50 km/h, a reading a second */
    for (i = 990; i > 0; i -= 14) {
        snprintf(t, sizeof(t), "%d", i / 10 * 10);
        bad += hold(t, 1, 50, 1) != -1;
    }
    check("a normal countdown under 1 km", !bad);
    fresh();   /* 12.3 km and down in 0.1 steps at 130 km/h */
    for (i = 123; i > 10; --i) {
        snprintf(t, sizeof(t), "%d.%d", i / 10, i % 10);
        bad += hold(t, 3, 130, 3) != -1;
    }
    check("a normal countdown in 0.1 km", !bad);
    fresh();   /* 45 km and down in whole km at 130 km/h: 28 s each */
    for (i = 45; i > 10; --i) {
        snprintf(t, sizeof(t), "%d", i);
        bad += hold(t, 3, 130, 28) != -1;
    }
    check("a normal countdown in whole km", !bad);
    fresh();
    n = hold("2.4", 3, 90, 60);
    check("2.4 km hung: after 300 m", n >= 12 && n <= 14);
    fresh();
    n = hold("35", 3, 120, 200);
    check("35 km hung: after 3 km", n >= 89 && n <= 93);
    fresh();   /* miles */
    for (i = 30; i > 2; --i) {
        snprintf(t, sizeof(t), "%d.%d", i / 10, i % 10);
        bad += hold(t, 5, 110, 5) != -1;
    }
    check("a normal countdown in 0.1 mi", !bad);
    fresh();   /* the turn changes while the number happens to be the same */
    hold("200", 1, 50, 10);
    {
        const struct sn_result r = card("200", 1, 7);
        T += 1000;
        check("another turn, the same number: from the start", !sn_hangs(&H, &r, 50, T) && H.m == 0);
    }
    fresh();
    hold("300", 1, 50, 2);
    T += 600000;   /* ten minutes without a card: Waze was not on screen */
    check("a long pause counts as 5 s", hold("300", 1, 50, 1) == -1);
    printf("%d checks, %s\n", g_checks, g_failed ? "FAILED" : "all passed");
    return g_failed;
}
