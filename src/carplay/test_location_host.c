/* nbt_carplay host test: the car's position for the iPhone (cp_location.c) and dead reckoning (cp_dr.c).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 *   gcc -std=gnu99 -Wall -Wextra -Isrc/carplay src/carplay/test_location_host.c src/carplay/cp_location.c \
 *       src/carplay/cp_dr.c -lm -o test_location && ./test_location        (exit 0 = every check passed)
 *
 * The drives are simulated (a car with made-up wheel and yaw sensors): they test our mathematics, not the car's data.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cp_location.h"

static int g_failed, g_checks;

static void check(const char* what, int ok)
{
    ++g_checks;
    if (!ok) {
        printf("FAIL %s\n", what);
        g_failed = 1;
    }
}

static void same(const char* what, const char* got, const char* want)
{
    ++g_checks;
    if (strcmp(got, want)) {
        printf("FAIL %s:\n  got      %s\n  expected %s\n", what, got, want);
        g_failed = 1;
    }
}

static int checksum_ok(const char* s)
{
    const char* star = strchr(s, '*');
    unsigned x = 0, want;
    const char* p;
    if (s[0] != '$' || !star || strlen(star) != 5 || strcmp(star + 3, "\r\n") || sscanf(star + 1, "%2X", &want) != 1)
        return 0;
    for (p = s + 1; p < star; ++p)
        x ^= (unsigned char)*p;
    return x == want;
}

#define UTC 1797345045250LL   /* 2026-12-15 14:30:45.25 */

static void lines(void)
{
    struct loc_fix f;
    check("a line", !loc_parse_fix("481234567 115678901 13889 90500000 1 51900 1\n", &f) && f.lat_e7 == 481234567 &&
                        f.lon_e7 == 115678901 && fabs(f.speed - 13.889) < 1e-9 && fabs(f.course - 90.5) < 1e-9 &&
                        f.has_alt && fabs(f.alt - 519.0) < 1e-9);
    check("speed, heading, altitude not known", !loc_parse_fix("-10 -20 -1 0 0 0 0\n", &f) && f.speed < 0 &&
                                                    f.course < 0 && !f.has_alt);
    check("heading 0 known", !loc_parse_fix("1 1 0 0 1 0 1", &f) && f.course == 0 && f.has_alt && f.speed == 0);
    check("below sea level", !loc_parse_fix("1 1 0 0 1 -350 1", &f) && fabs(f.alt + 3.5) < 1e-9);
    check("too short", loc_parse_fix("1 2 3 4 5 6\n", &f) && loc_parse_fix("", &f));
    check("out of range", loc_parse_fix("900000001 0 0 0 0 0 0", &f) && loc_parse_fix("0 1800000001 0 0 0 0 0", &f));
}

static void sentences(void)
{
    struct loc_fix f = {481173000, 115166667, 11.5235, 84.4, 545.4, 1};
    struct loc_sample s[3] = {{17877092, 0}, {17877252, 0}, {17877300, 1.2345}};
    char b[LOC_SENTENCE];
    loc_gga(b, sizeof(b), &f, 1, UTC);
    same("GGA", b, "$GPGGA,143045.25,4807.0380,N,01131.0000,E,1,08,1.0,545.4,M,,M,,*79\r\n");
    check("GGA checksum", checksum_ok(b));
    loc_rmc(b, sizeof(b), &f, 1, UTC);
    check("RMC", !strncmp(b, "$GPRMC,143045.25,A,4807.0380,N,01131.0000,E,22.40,84.40,151226,,,*", 66) && checksum_ok(b));
    loc_gga(b, sizeof(b), &f, 0, UTC);
    check("GGA without a fix", strstr(b, ",E,0,00,99.9,") && checksum_ok(b));
    f.speed = f.course = -1;
    f.lat_e7 = -338567844;
    f.lon_e7 = -1512152967;
    f.has_alt = 0;
    loc_rmc(b, sizeof(b), &f, 0, UTC);
    check("RMC: V, south, west, speed and course not known",
          strstr(b, ",V,3351.4071,S,15112.9178,W,,,151226,,,*") && checksum_ok(b));
    f.speed = f.course = 0;
    loc_rmc(b, sizeof(b), &f, 1, UTC);
    check("RMC: standing, facing north: known", strstr(b, ",W,0.00,0.00,151226,,,*") && checksum_ok(b));
    {
        static const struct { double course; const char* text; } c[] = {{359.994, ",0.00,359.99,"}, {359.995, ",0.00,0.00,"},
            {359.9999, ",0.00,0.00,"}, {360, ",0.00,0.00,"}, {0.004, ",0.00,0.00,"}, {7.05, ",0.00,7.05,"}, {84.4, ",0.00,84.40,"}};
        unsigned i;
        for (i = 0; i < sizeof(c) / sizeof(c[0]); ++i) {
            f.course = c[i].course;
            loc_rmc(b, sizeof(b), &f, 1, UTC);
            check("RMC: the course below 360", strstr(b, c[i].text) && !strstr(b, "360.00") && checksum_ok(b));
        }
    }
    f.lat_e7 = 479999999;   /* 59.999994 minutes */
    f.lon_e7 = 99999999;
    loc_gga(b, sizeof(b), &f, 1, UTC);
    check("rounds up to the next degree", strstr(b, ",4800.0000,N,01000.0000,E,") != 0);
    loc_pascd(b, sizeof(b), 'P', s, 2);
    same("PASCD: a real head unit's", b, "$PASCD,17877.092,C,P,0,2,0.00,0.000,0.16,0.000*54\r\n");
    loc_pascd(b, sizeof(b), 'R', s + 1, 2);
    check("PASCD in reverse", strstr(b, ",C,R,0,2,0.00,0.000,0.05,1.234") || strstr(b, ",C,R,0,2,0.00,0.000,0.05,1.235"));
    check("PASCD without samples", loc_pascd(b, sizeof(b), 'D', s, 0) == -1);
    s[0].v = -2.5;
    s[1].v = 0.125;
    loc_pagcd(b, sizeof(b), s, 2, LOC_GYRO_DEG, 1);
    check("PAGCD", !strncmp(b, "$PAGCD,17877.092,2,0.00,,,-2.50000,0.16,,,0.12500*", 50) && checksum_ok(b));
    loc_pagcd(b, sizeof(b), s, 1, LOC_GYRO_RAD, -1);
    check("PAGCD rad, other sign", strstr(b, ",1,0.00,,,0.04363*") != 0);
    loc_pagcd(b, sizeof(b), s, 1, LOC_GYRO_MDEG, 1);
    check("PAGCD mdeg", strstr(b, ",1,0.00,,,-2500.00000*") != 0);
    check("no room: nothing", loc_gga(b, 40, &f, 1, UTC) == -1 && loc_pascd(b, 30, 'D', s, 3) == -1);
}

/* ---- one link ---- */

static struct loc L;
static char O[LOC_MAX][LOC_SENTENCE];
static unsigned K[LOC_MAX];

static void fix_at(long long at, const char* line)
{
    struct loc_fix f;
    if (!loc_parse_fix(line, &f))
        loc_gps(&L, at, &f);
}

static unsigned due(struct loc_link* k, long long now)
{
    return loc_due(&L, k, now, UTC + now, O, K);
}

static void links(void)
{
    struct loc_link a, b;
    long long t;
    unsigned n, total = 0;
    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));
    loc_init(&L, 0);
    check("nobody asked: nothing", due(&a, 1000) == 0 && loc_wait(&L, &a, 1000) == -1);
    loc_start(&L, &a, LOC_GGA | LOC_RMC, 1000);
    check("asked, never a fix: nothing", due(&a, 1000) == 0);
    fix_at(1500, "481173000 115166667 13889 84400000 1 54540 1");
    for (t = 1010; t < 11010; t += 100) {   /* 10 s; fixes go on coming */
        if (t % 1000 == 10)
            fix_at(t, "481173000 115166667 13889 84400000 1 54540 1");
        n = due(&a, t);
        check("GGA then RMC", n == 0 || (n == 2 && K[0] == LOC_GGA && K[1] == LOC_RMC));
        total += n;
    }
    check("once a second", total == 18 || total == 20);
    check("valid, whole seconds", strstr(O[0], ".00,4807") && strstr(O[0], ",E,1,08") && strstr(O[1], ",A,"));
    check("the other link did not ask: nothing", due(&b, 11000) == 0);
    check("wait", loc_wait(&L, &a, a.next - 130) == 130 && loc_wait(&L, &a, a.next + 5) == 0);
    n = due(&a, a.next + 5000);
    check("late: one, not six", n == 2 && due(&a, a.next - 1) == 0);
    a.on = 0;
    check("stopped: nothing", due(&a, 99000) == 0);
    /* any request gets GGA + RMC; the speed only with its component (4), the yaw with 5 */
    loc_init(&L, 0);
    fix_at(1000, "481173000 115166667 13889 84400000 1 54540 1");
    loc_records(&L, "g 900 D\ns 950 13889\ny 990 1500\n");
    loc_start(&L, &a, 0, 1000);
    check("no components: GGA, RMC", due(&a, 1000) == 2);
    loc_start(&L, &a, LOC_PASCD, 1000);
    n = due(&a, 1000);
    check("component 4: PASCD too, not PAGCD", n == 3 && K[2] == LOC_PASCD);
    same("no change since: the speed as it is, now", O[2], "$PASCD,1.000,C,D,0,1,0.00,13.889*4B\r\n");
    loc_start(&L, &a, LOC_PASCD | LOC_PAGCD, 1000);
    loc_records(&L, "y 1040 1500\ny 1080 2000\n");
    n = due(&a, 1100);
    check("component 5: PAGCD too", n == 4 && K[3] == LOC_PAGCD && strstr(O[3], "$PAGCD,1.040,2,0.00,,,1.50000,0.04,,,2.00000*"));
    loc_start(&L, &a, LOC_PAGCD, 3000);
    check("the yaw is old: no PAGCD", due(&a, 3000) == 2);
}

static void no_heading(void)   /* a car that gives no heading (and, before the first one, no speed either) */
{
    struct loc_link a;
    loc_init(&L, 0);
    fix_at(1000, "481173000 115166667 -1 0 0 0 0");
    loc_start(&L, &a, LOC_RMC, 1000);
    check("neither heading nor speed: both empty, not north", due(&a, 1000) == 2 && strstr(O[1], ",01131.0000,E,,,"));
    loc_records(&L, "s 1500 13889\n");
    check("the speed from the car", due(&a, 2000) == 2 && strstr(O[1], ",E,27.00,,"));
}

static void speeds(void)
{
    struct loc_link a;
    char many[4096] = "";
    unsigned n, i;
    loc_init(&L, 0);
    check("no speed", !loc_has_speed(&L, 0));
    loc_start(&L, &a, LOC_PASCD, 1000);
    check("no speed, no fix: nothing", due(&a, 1000) == 0);
    loc_records(&L, "g 1100 R\ns 1200 1000\ns 1400 1500\ns 1700 2000\n");
    n = due(&a, 2000);
    check("no fix (a tunnel): PASCD alone", n == 1 && K[0] == LOC_PASCD);
    check("every change of the second", strstr(O[0], "$PASCD,1.200,C,R,0,3,0.00,1.000,0.20,1.500,0.50,2.000*") && checksum_ok(O[0]));
    loc_records(&L, "g 1100 R\ns 1200 1000\ns 1400 1500\ns 1700 2000\ns 2500 2100\n");
    n = due(&a, 3000);
    check("the same records again: only the new one", n == 1 && strstr(O[0], "$PASCD,2.500,C,R,0,1,0.00,2.100*"));
    n = due(&a, 4000);
    check("held", n == 1 && strstr(O[0], "$PASCD,4.000,C,R,0,1,0.00,2.100*"));
    loc_records(&L, "s 3990 2200\n");   /* read late */
    n = due(&a, 5000);
    check("never back in time", n == 1 && strstr(O[0], "$PASCD,5.000,C,R,0,1,0.00,2.200*"));
    check("moving: believed 10 s", loc_has_speed(&L, 13990) && !loc_has_speed(&L, 13991));
    check("then no PASCD", due(&a, 14000) == 0);
    loc_records(&L, "s 15000 0\ng 15001 ?\n");
    check("standing: always", loc_has_speed(&L, 9999999));
    n = due(&a, 16000);
    check("gear not known: D", n == 1 && strstr(O[0], ",C,D,0,"));
    for (i = 0; i < 100; ++i)
        snprintf(many + strlen(many), sizeof(many) - strlen(many), "s %u 100\n", 16001 + i * 9);
    loc_records(&L, many);
    n = due(&a, 17000);
    check("at most 50 samples", n == 1 && strstr(O[0], ",D,0,50,") && checksum_ok(O[0]));
    check("records with rubbish", !loc_records(&L, "s\nx 1 2\ns 99999 -5\ng\n\n12\ns 18000") && L.speed.n == 106);
    check("the GPS line's time, once", loc_records(&L, "p 5000000000\n") == 5000000000LL && !loc_records(&L, "p 5000000000\n"));
}

static void staleness(void)
{
    struct loc_link a;
    unsigned n;
    loc_init(&L, 0);
    loc_records(&L, "s 900 13889\n");
    fix_at(1000, "481173000 115166667 13889 84400000 1 54540 1");
    loc_start(&L, &a, LOC_GGA | LOC_RMC, 1000);
    check("5 s: valid", loc_update(&L, 6000) == LOC_FIX);
    check("then lost", loc_update(&L, 6001) == LOC_LOST);
    n = due(&a, 7000);
    check("the last valid one, not valid", n == 2 && strstr(O[0], "4807.0380,N,01131.0000,E,0,00") && strstr(O[1], ",V,4807.0380"));
    n = due(&a, 8000);
    check("once a second", n == 2);
    check("and its speed is not known", strstr(O[1], ",E,,84.40,") != 0);
    fix_at(9000, "481180000 115170000 13889 84400000 1 54540 1");
    n = due(&a, 9000);
    check("a fix again", n == 2 && strstr(O[0], "4807.0800,N") && strstr(O[1], ",A,"));
    /* standing at a light: the car's GPS may send nothing new, the car is where it was */
    loc_records(&L, "s 9500 0\n");
    check("standing: stays valid", loc_update(&L, 60000) == LOC_HELD);
    n = due(&a, 60000);
    check("standing: A, no speed", n == 2 && strstr(O[1], ",A,4807.0800,N") && strstr(O[1], ",0.00,84.40,"));
    check("not for ever without the wheels", loc_update(&L, 400000) == LOC_LOST);
    loc_records(&L, "r 399000 100 100\nr 399900 100 100\n");   /* nbt_carplay started long after the car stopped */
    check("the wheels stand too: as long as they do", loc_update(&L, 400000) == LOC_HELD);
    loc_records(&L, "r 400050 103 103\n");
    check("a wheel turned: no longer", loc_update(&L, 400060) == LOC_LOST);
    loc_records(&L, "s 400100 3000\n");
    fix_at(401000, "481180000 115170000 3000 0 0 0 0");
    n = due(&a, 401000);
    check("no heading now: the last one", n == 2 && strstr(O[1], ",84.40,"));
    loc_records(&L, "s 403000 0\n");   /* crept on for 2 s after the last fix (6 m), then stopped */
    check("a few metres on: stays valid", loc_update(&L, 407000) == LOC_HELD);
    loc_records(&L, "s 408000 1000\n");
    n = due(&a, 409000);
    check("creeping: valid, with its speed", n == 2 && strstr(O[1], ",A,") && strstr(O[1], ",1.94,"));
    check("15 m from the fix: lost", loc_update(&L, 416900) == LOC_HELD && loc_update(&L, 417100) == LOC_LOST);
    fix_at(420000, "481180000 115170000 20000 0 0 0 0");
    loc_records(&L, "s 420000 20000\ns 422000 0\n");
    check("stopped 40 m on: lost", loc_update(&L, 427000) == LOC_LOST);
}

static void test_shift(void)
{
    struct loc_link a;
    char b[900];
    loc_init(&L, 0);
    fix_at(1000, "481173000 115166667 0 84400000 1 54540 1");
    loc_records(&L, "s 900 0\n");
    loc_start(&L, &a, LOC_GGA | LOC_RMC, 1000);
    due(&a, 1000);
    check("no test: where the car is", strstr(O[0], "4807.0380,N,01131.0000,E,1") && !loc_shifted(&L));
    loc_report(&L, b, sizeof(b), 1000);
    check("no test: not in the report", !strstr(b, "TEST"));
    L.test_north_m = 300;   /* 0.1619 minutes */
    due(&a, 2000);
    check("the test: 300 m north, GGA and RMC", strstr(O[0], "4807.1999,N,01131.0000,E,1") && strstr(O[1], "A,4807.1999,N,01131.0000,E"));
    check("what is known stays", L.fix.lat_e7 == 481173000);
    loc_report(&L, b, sizeof(b), 2000);
    check("the test in the report", strstr(b, "TEST: positions sent 300 m north of the car: yes") != 0);
    loc_records(&L, "s 2500 500\n");
    due(&a, 3000);
    check("the car moves: its own position at once", strstr(O[0], "4807.0380,N") && strstr(O[1], "4807.0380,N"));
    loc_init(&L, 0);
    L.test_north_m = 300;
    fix_at(1000, "481173000 115166667 -1 84400000 1 54540 1");
    check("no speed known at all: no test", !loc_shifted(&L));
}

/* drives in the direction "to" for s seconds at 10 m/s, a line a second, the car's heading number by "how" */
static void straight(double* lat, double* lon, long long* t, double to, int how, int s)
{
    char line[100];
    while (s-- > 0) {
        double n = how == LOC_H_256 ? floor(fmod(360 - to, 360) / 1.40625 + 0.5) : how == LOC_H_DEG ? fmod(360 - to, 360) :
                   how == LOC_H_256_CW ? floor(to / 1.40625 + 0.5) : how == LOC_H_DEG_CW ? to : 77;
        *t += 1000;
        *lat += 10 * cos(to * M_PI / 180) / 111194.93;
        *lon += 10 * sin(to * M_PI / 180) / (111194.93 * cos(*lat * M_PI / 180));
        snprintf(line, sizeof(line), "%d %d 10000 %.0f 1 0 0", (int)(*lat * 1e7), (int)(*lon * 1e7),   /* as the plugin */
                 n > 0 ? (360 - n) * 1e6 : 0);
        fix_at(*t, line);
    }
}

static int near(double a, double b, double by)
{
    const double d = fabs(fmod(a - b + 540, 360) - 180);
    return d <= by;
}

static void headings(void)
{
    static const double ways[] = {90, 45, 180, 270, 315, 0, 135};
    static const char* const names[] = {"0..255 counter-clockwise", "degrees counter-clockwise", "0..255 clockwise",
                                        "degrees clockwise", "a number that means nothing"};
    char b[1200], what[100];
    int how;
    unsigned i;
    for (how = 0; how <= LOC_H_WAY; ++how) {
        double lat = 44.4, lon = 26.1;
        long long t = 1000;
        loc_init(&L, 0);
        straight(&lat, &lon, &t, 90, how, 12);
        straight(&lat, &lon, &t, 45, how, 12);
        if (how == LOC_H_WAY) {   /* it fits something by chance until enough directions were driven */
            straight(&lat, &lon, &t, 200, how, 20);
            straight(&lat, &lon, &t, 320, how, 20);
        }
        snprintf(what, sizeof(what), "heading, %s: found", names[how]);
        check(what, L.heading == how);
        for (i = 0; i < sizeof(ways) / sizeof(ways[0]); ++i) {
            straight(&lat, &lon, &t, ways[i], how, 8);
            snprintf(what, sizeof(what), "heading, %s: right at %.0f", names[how], ways[i]);
            check(what, near(L.fix.course, ways[i], 1.5) && L.heading == how);
        }
    }
    {   /* iDrive 4 from the first line on, before anything was driven */
        double lat = 44.4, lon = 26.1;
        long long t = 1000;
        struct loc_link a;
        loc_init(&L, 0);
        straight(&lat, &lon, &t, 90, LOC_H_256, 1);
        loc_start(&L, &a, LOC_RMC, t);
        check("east, the car's 192: 90 in the RMC", due(&a, t) == 2 && strstr(O[1], ",90.00,"));
        loc_report(&L, b, sizeof(b), t);
        check("in the report", strstr(b, "heading: 90 (the car's number: 0..255 counter-clockwise)\n") != 0);
        straight(&lat, &lon, &t, 90, LOC_H_256, 10);
        loc_report(&L, b, sizeof(b), t);
        check("checked in the report", strstr(b, "last straight driven 90, 0 off on average in 3 checks") != 0);
        dr_direction(&L.dr, 1);   /* backwards: the positions go the other way */
        straight(&lat, &lon, &t, 90, LOC_H_256, 20);
        check("backwards: not checked", L.h_checks == 3);
    }
    loc_init(&L, 0);
    loc_records(&L, "s 900 10000\ny 990 1500\n");
    {
        struct loc_link a;
        L.gyro_sign = 0;
        loc_start(&L, &a, LOC_PAGCD, 1000);
        loc_records(&L, "y 1040 1500\n");
        check("yaw off (a test): no PAGCD", due(&a, 1050) == 0);
    }
}

/* ---- simulated drives ---- */

struct sim {
    double lat, lon, heading, v, ticks;
    double scale, bias, yaw_sign, yaw_unit, noise;
    int no_wheels, no_yaw, no_gps;
    long long t;
};

static double rnd(void) { return rand() / (RAND_MAX + 1.0) * 2 - 1; }

/* drives ms at v m/s turning w deg/s (clockwise), 25 records a second, a fix each second */
static void drive(struct sim* s, int ms, double v, double w, struct loc_link* k, unsigned* dr_sent)
{
    char b[200], line[100];
    const long long end = s->t + ms;
    while (s->t < end) {
        unsigned c, n, i;
        s->t += 40;
        s->v += (v - s->v > 0.1 ? 0.1 : v - s->v < -0.1 ? -0.1 : v - s->v);
        s->heading = fmod(s->heading + w * 0.04 + 360, 360);
        s->lat += s->v * 0.04 * cos(s->heading * M_PI / 180) / 111194.93;
        s->lon += s->v * 0.04 * sin(s->heading * M_PI / 180) / (111194.93 * cos(s->lat * M_PI / 180));
        s->ticks += s->v * 0.04 / s->scale;
        c = (unsigned)fmod(s->ticks, 65535);
        b[0] = 0;
        if (!s->no_wheels)
            snprintf(b, sizeof(b), "r %lld %u %u\n", s->t, c, (c + 1000) % 65535);
        if (!s->no_yaw)
            snprintf(b + strlen(b), sizeof(b) - strlen(b), "y %lld %d\n", s->t + 1,
                     (int)(1000 * (-w * s->yaw_sign * s->yaw_unit + s->bias)));
        snprintf(b + strlen(b), sizeof(b) - strlen(b), "s %lld %d\n", s->t, (int)(s->v * 1000));
        loc_records(&L, b);
        if (s->t % 1000 == 0 && !s->no_gps) {
            snprintf(line, sizeof(line), "%d %d %d %d 1 0 0", (int)(s->lat * 1e7 + s->noise * 90 * rnd()),
                     (int)(s->lon * 1e7 + s->noise * 90 * rnd()), (int)(s->v * 1000),
                     (int)(fmod(s->heading + s->noise * rnd() + 360, 360) * 1e6));
            fix_at(s->t + (int)(s->noise * 20 * rnd()), line);
        }
        n = loc_due(&L, k, s->t + 5, UTC + s->t, O, K);
        for (i = 0; i < n; ++i)
            if (L.state == LOC_DR && (K[i] == LOC_GGA || K[i] == LOC_RMC))
                ++*dr_sent;
    }
}

static void learn(struct sim* s, struct loc_link* k, unsigned* sent)
{
    int i;
    drive(s, 10000, 0, 0, k, sent);   /* standing: the yaw's zero */
    for (i = 0; i < 6; ++i) {
        drive(s, 30000, 15, 0, k, sent);
        drive(s, 9000, 15, i & 1 ? -10 : 10, k, sent);
    }
    drive(s, 60000, 20, 0, k, sent);
}

static struct sim car(void)
{
    struct sim s = {48.1173, 11.5166667, 40, 0, 64000, 0.0213, 0.15, 1, 1, 1, 0, 0, 0, 100000};
    srand(1);
    return s;
}

static double off_m(const struct sim* s)
{
    struct dr_out p;
    dr_position(&L.dr, s->t, &p);
    return hypot((p.lat - s->lat) * 111194.93, (p.lon - s->lon) * 111194.93 * cos(s->lat * M_PI / 180));
}

static void dead_reckoning(void)
{
    struct loc_link k;
    struct sim s = car();
    unsigned sent = 0, before;
    char b[900];
    const char* why;
    double from;
    loc_init(&L, 0);
    memset(&k, 0, sizeof(k));
    loc_start(&L, &k, LOC_GGA | LOC_RMC, s.t);
    drive(&s, 30000, 15, 0, &k, &sent);
    s.no_gps = 1;
    drive(&s, 15000, 15, 0, &k, &sent);
    check("not calibrated: no dead reckoning", sent == 0 && L.state == LOC_LOST && !dr_ready(&L.dr, s.t, &why) &&
                                                   !strcmp(why, "calibrating") && dr_percent(&L.dr) < 100);
    loc_report(&L, b, sizeof(b), s.t);
    check("report: calibrating", strstr(b, "dr: calibrating ") != 0);
    s.no_gps = 0;
    learn(&s, &k, &sent);
    check("learned", dr_percent(&L.dr) == 100 && L.dr.sign == 1 && dr_save_due(&L.dr));
    if (fabs(L.dr.scale / s.scale - 1) > 0.01)
        printf("  scale %.7f, true %.7f\n", L.dr.scale, s.scale);
    check("the scale within 1 %", fabs(L.dr.scale / s.scale - 1) <= 0.01);
    {
        const unsigned n = L.dr.off_n;
        int i;
        for (i = 0; i < 10; ++i) {
            drive(&s, 40000, 20, 0, &k, &sent);
            drive(&s, 9000, 15, i & 1 ? -8 : 8, &k, &sent);
        }
        printf("  %u checks with the GPS: %.1f m off after 500 m\n", L.dr.off_n - n, dr_off(&L.dr));
        check("the accuracy check: one every 500 m", L.dr.off_n - n >= 12 && L.dr.off_n - n <= 20);
        check("a good car: a few metres", dr_off(&L.dr) > 0 && dr_off(&L.dr) < 12);
        loc_report(&L, b, sizeof(b), s.t);
        check("in the report", strstr(b, "dr accuracy: ") && strstr(b, " m off after 500 m, the median of the last 16 ("));
    }
    check("with GPS: never dead reckoning", sent == 0 && dr_ready(&L.dr, s.t, 0) && L.state == LOC_FIX);
    loc_report(&L, b, sizeof(b), s.t);
    check("report: ready, no position in it", strstr(b, "dr: off (ready") && !strstr(b, "4811") && !strstr(b, "48.1"));
    s.no_gps = 1;   /* a tunnel with a bend */
    drive(&s, 4800, 20, 0, &k, &sent);
    check("the first 5 s: still the GPS", sent == 0);
    before = sent;
    drive(&s, 10200, 20, 3, &k, &sent);
    check("then 2 a second, GGA on the whole ones", sent - before >= 28 && sent - before <= 33 && L.state == LOC_DR);
    {   /* the iPhone is told that it is an estimate */
        int i, gga = 0, rmc = 0, other = 0;
        unsigned n, j;
        for (i = 0; i < 4; ++i) {
            drive(&s, 480, 20, 0, &k, &sent);
            n = loc_due(&L, &k, s.t + 500, UTC + s.t, O, K);
            for (j = 0; j < n; ++j) {
                gga += K[j] == LOC_GGA && strstr(O[j], ",E,6,08,") && checksum_ok(O[j]);
                rmc += K[j] == LOC_RMC && strstr(O[j], ",A,") && strstr(O[j], ",,,E*") && checksum_ok(O[j]);
                other += (K[j] == LOC_GGA && !strstr(O[j], ",E,6,")) || (K[j] == LOC_RMC && !strstr(O[j], ",,,E*"));
            }
        }
        check("dead reckoning says estimated: GGA 6, RMC mode E", gga >= 1 && rmc >= 2 && !other);
    }
    drive(&s, 43000, 20, 0, &k, &sent);
    from = off_m(&s);
    printf("  tunnel: %.0f m since the last fix, %.1f m off\n", L.dr.since_m, from);
    check("1200 m on: within 3 %", L.dr.since_m > 1100 && from < 36);
    loc_report(&L, b, sizeof(b), s.t);
    check("report: active", strstr(b, "dr: active (2 Hz") != 0);
    s.no_yaw = 1;
    before = sent;
    drive(&s, 5000, 20, 0, &k, &sent);
    check("the yaw rate goes: no dead reckoning", L.state == LOC_LOST && sent - before <= 4);
    s.no_yaw = s.no_gps = 0;
    drive(&s, 3000, 20, 0, &k, &sent);
    check("the GPS again", L.state == LOC_FIX);
    check("the yaw was gone for a while: no comparison", L.dr.gone_n == 0);
    drive(&s, 60000, 20, 0, &k, &sent);
    s.no_gps = 1;
    drive(&s, 40000, 20, 2, &k, &sent);
    from = off_m(&s);
    s.no_gps = 0;
    drive(&s, 2000, 20, 0, &k, &sent);
    printf("  another: %.1f m off, measured %.1f after %.0f m\n", from, L.dr.gone_off, L.dr.gone_m);
    check("the GPS back: how far off it was", L.dr.gone_n == 1 && fabs(L.dr.gone_off - from) < 3 && L.dr.gone_m > 750 && L.dr.gone_m < 860);
    s.no_gps = 1;
    drive(&s, 650000, 20, 0, &k, &sent);
    check("10 km / 10 min at most", L.state == LOC_LOST && !dr_ready(&L.dr, s.t, &why) && !strcmp(why, "too far from the last fix"));
    s.no_gps = 0;
    k.on = 0;
    drive(&s, 2000, 20, 0, &k, &sent);
    s.no_gps = 1;
    before = sent;
    drive(&s, 8000, 20, 0, &k, &sent);
    check("nobody asked: not sent", L.state == LOC_DR && sent == before);
}

/* a sensor that is wrong is seen by the check */
static void accuracy(void)
{
    struct loc_link k;
    struct sim s = car();
    unsigned sent = 0;
    double good;
    loc_init(&L, 0);
    memset(&k, 0, sizeof(k));
    check("no check yet", dr_off(&L.dr) < 0);
    learn(&s, &k, &sent);
    drive(&s, 200000, 20, 0, &k, &sent);
    good = dr_off(&L.dr);
    L.dr.scale = s.scale * 1.05;   /* 5 % too far: 25 m after 500 */
    L.dr.ratio_n = 0;
    L.dr.off_n = 0;
    L.dr.shadow.on = 0;
    drive(&s, 35000, 20, 0, &k, &sent);
    check("5 percent too far: 25 m", L.dr.off_n >= 1 && dr_off(&L.dr) > 18 && dr_off(&L.dr) < 35 && good < 12);
    drive(&s, 60000, 20, 0, &k, &sent);
    check("measured right again: its checks only", fabs(L.dr.scale / s.scale - 1) < 0.01 && L.dr.off_n >= 1 && dr_off(&L.dr) < 12);
}

static void missing_inputs(void)
{
    struct loc_link k;
    struct sim s = car();
    unsigned sent = 0;
    const char* why;
    memset(&k, 0, sizeof(k));
    loc_init(&L, 0);
    s.no_wheels = 1;
    loc_start(&L, &k, LOC_GGA, s.t);
    learn(&s, &k, &sent);
    s.no_gps = 1;
    drive(&s, 10000, 15, 0, &k, &sent);
    check("no wheels: no dead reckoning", sent == 0 && !dr_ready(&L.dr, s.t, &why) && !strcmp(why, "no wheel ticks"));
    s = car();
    loc_init(&L, 0);
    s.no_yaw = 1;
    loc_start(&L, &k, LOC_GGA, s.t);
    learn(&s, &k, &sent);
    check("no yaw: the wheels still learned", L.dr.scale > 0);
    s.no_gps = 1;
    drive(&s, 10000, 15, 0, &k, &sent);
    check("no yaw: no dead reckoning", sent == 0 && !dr_ready(&L.dr, s.t, &why) && !strcmp(why, "no yaw rate"));
    s = car();
    loc_init(&L, 0);
    s.yaw_sign = -1;
    loc_start(&L, &k, LOC_GGA, s.t);
    learn(&s, &k, &sent);
    check("a yaw rate counting clockwise: its sign learned", L.dr.sign == -1 && dr_percent(&L.dr) == 100);
    s = car();
    loc_init(&L, 0);
    s.yaw_unit = 5;
    loc_start(&L, &k, LOC_GGA, s.t);
    learn(&s, &k, &sent);
    s.no_gps = 1;
    drive(&s, 10000, 15, 0, &k, &sent);
    check("a yaw rate in another unit: never used", sent == 0 && !L.dr.sign && dr_percent(&L.dr) < 100);
    s = car();
    loc_init(&L, 0);
    dr_restore(&L.dr, s.scale, 1);
    loc_start(&L, &k, LOC_GGA, s.t);
    drive(&s, 20000, 15, 0, &k, &sent);
    s.no_gps = 1;
    drive(&s, 10000, 15, 0, &k, &sent);
    check("kept from an earlier drive: used at once", sent > 0 && L.state == LOC_DR && off_m(&s) < 10);
    loc_init(&L, 0);
    dr_restore(&L.dr, 5, 1);
    dr_restore(&L.dr, 0.02, 0);
    check("a kept value out of range: not used", L.dr.scale == 0);
}

static void reverse(void)
{
    loc_init(&L, 0);
    loc_records(&L, "g 1000 R\n");
    check("the gear R: reverse", L.dr.reverse == 1);
    loc_records(&L, "d 900 1\n");
    check("an older direction from the bus: not taken", L.dr.reverse == 1);
    loc_records(&L, "d 1100 1\n");
    check("a newer one is", L.dr.reverse == 0);
    loc_records(&L, "d 1200 2\ng 1300 ?\n");
    check("a gear not known says nothing", L.dr.reverse == 1);
    loc_records(&L, "s 1400 1000\n");   /* a manual gearbox: the gear never known, the direction from the wheels */
    {
        struct loc_link a;
        char b[900];
        loc_start(&L, &a, LOC_PASCD, 1500);
        check("a manual backwards: R", due(&a, 1500) == 1 && strstr(O[0], ",C,R,0,"));
        loc_report(&L, b, sizeof(b), 1500);
        check("in the report", strstr(b, "gear: not known (R is sent), direction reverse\n") != 0);
        loc_records(&L, "d 1600 1\n");
        check("and forward: D", due(&a, 2500) == 1 && strstr(O[0], ",C,D,0,"));
    }
}

/* n paths of 100 m at a steady 20 m/s, the wheels with that many metres a tick */
static void paths(struct dr* d, long long* t, double* ticks, double* lat, double scale, int n)
{
    int i;
    for (i = 0; i < n * 125 + 25; ++i) {
        unsigned c;
        *t += 40;
        *lat += 0.8 / 111194.93;
        *ticks += 0.8 / scale;
        c = (unsigned)fmod(*ticks, 65535);
        dr_wheels(d, *t, DR_REAR, c, c);
        if (*t % 1000 == 0)
            dr_fix(d, *t, *lat, 26.0, 20, 0);
    }
}

static void keeping(void)
{
    struct dr d;
    long long t = 1000;
    double ticks = 0, lat = 44;
    dr_init(&d, 0);
    check("nothing learned: nothing to keep", !dr_save_due(&d) && dr_paths(&d) == 0 && dr_turns(&d) == 0);
    d.sign = 1;   /* the turns are learned elsewhere */
    paths(&d, &t, &ticks, &lat, 0.0200, 4);
    check("learning: the paths counted", dr_paths(&d) >= 3 && dr_paths(&d) <= 5 && !dr_save_due(&d));
    paths(&d, &t, &ticks, &lat, 0.0200, 8);
    check("learned: to keep", d.scale > 0 && dr_paths(&d) == 10 && dr_save_due(&d));
    dr_saved(&d);
    check("kept", !dr_save_due(&d));
    {   /* the next drive: slowly other values, each step small (the first version compared with the last one in use) */
        struct dr e;
        double s = 0.0200;
        int i, writes = 0;
        dr_init(&e, 0);
        dr_restore(&e, 0.0200, 1);
        check("from an earlier drive: nothing to keep", !dr_save_due(&e) && dr_turns(&e) == DR_TURNS);
        paths(&e, &t, &ticks, &lat, 0.0201, 40);
        check("half a percent: the measurement's noise, not kept", !dr_save_due(&e) && e.measured > 20);
        for (i = 0; i < 80; ++i) {
            s *= 1.0005;
            paths(&e, &t, &ticks, &lat, s, 1);
            if (dr_save_due(&e)) {
                dr_saved(&e);
                ++writes;
            }
        }
        check("4 percent in small steps: kept, a few times only", writes >= 2 && writes <= 4 && fabs(e.saved_scale / e.scale - 1) <= 0.0101);
        dr_init(&e, 0);
        dr_restore(&e, 0.0200, 1);
        paths(&e, &t, &ticks, &lat, 0.0203, 15);
        check("1.5 percent, 15 paths: in use, not kept yet", e.scale > 0.0202 && e.measured && !dr_save_due(&e));
        paths(&e, &t, &ticks, &lat, 0.0203, 8);
        check("after 20: kept", dr_save_due(&e));
        dr_init(&e, 0);
        dr_restore(&e, 0.0101283, 1);   /* the car's, 2026-12-15: its next drive had 10 to 19 paths */
        paths(&e, &t, &ticks, &lat, 0.0098530, 12);
        check("2.8 percent too long (updates 0): kept after the first 10", e.measured && dr_save_due(&e) && fabs(e.scale / 0.0098530 - 1) < 0.005);
        {
            struct dr u;
            dr_init(&u, 0);
            dr_restore(&u, 0.0098530, 1);
            u.saved_updates = 1;            /* already refined once: slow traffic must reach 20 paths */
            paths(&u, &t, &ticks, &lat, 0.0101283, 12);
            check("2.8 percent off after updates=1: not quick-saved at 12 paths", u.measured && !dr_save_due(&u));
            paths(&u, &t, &ticks, &lat, 0.0101283, 10);
            check("2.8 percent off after updates=1: kept once 20 paths reached", dr_save_due(&u));
        }
        e.off_n = 5;
        e.off_scale = 0.0101283;
        paths(&e, &t, &ticks, &lat, 0.0098530, 1);
        check("another scale: the accuracy checks start again", e.off_n == 0);
        e.off_n = 5;
        e.off_scale = e.scale;
        paths(&e, &t, &ticks, &lat, 0.0098530, 1);
        check("the same scale: they stay", e.off_n == 5);
        dr_direction(&e, 1);
        dr_forget(&e);
        check("forgotten: from the start, the direction stays", e.scale == 0 && !e.sign && !e.saved_scale && dr_percent(&e) == 0 &&
                                                                    e.reverse && !dr_save_due(&e) && e.cfg.min_ratios == 10);
    }
}

static void wheels(void)
{
    struct dr d;
    dr_init(&d, 0);
    dr_wheels(&d, 1000, DR_REAR, 65530, 65534);
    dr_wheels(&d, 1040, DR_REAR, 5, 9);
    check("the counters wrap at 65535", fabs(d.ticks - 10) < 1e-9);
    dr_wheels(&d, 1060, DR_FRONT, 1, 1);
    dr_wheels(&d, 1070, DR_FRONT, 100, 100);
    check("the front axle not with the rear one there", fabs(d.ticks - 10) < 1e-9);
    d.pos_ok = 1;
    dr_wheels(&d, 1080, DR_REAR, 3000, 3000);
    check("a jump: the position is not trusted", !d.pos_ok && fabs(d.ticks - 10) < 1e-9);
    d.pos_ok = 1;
    dr_wheels(&d, 1120, DR_REAR, 65535, 3000);
    dr_wheels(&d, 1160, DR_REAR, 3010, 3010);
    check("an invalid counter: not trusted either", !d.pos_ok);
}

int main(void)
{
    lines();
    sentences();
    links();
    no_heading();
    speeds();
    staleness();
    test_shift();
    headings();
    wheels();
    keeping();
    reverse();
    dead_reckoning();
    accuracy();
    missing_inputs();
    printf("%d checks, %s\n", g_checks, g_failed ? "FAILED" : "all passed");
    return g_failed;
}
