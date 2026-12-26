// Host test: the car's heading (aa_heading.h), as the Android Auto session and as nbt_carplay (cp_location.c) use it.
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//
//   gcc -std=gnu99 -c -Isrc/carplay src/carplay/cp_location.c src/carplay/cp_dr.c
//   g++ -Wall -Wextra -Isrc/android_auto -Isrc/carplay src/android_auto/test_aa_heading_host.cpp cp_location.o cp_dr.o
//       -lm -o test_aa_heading && ./test_aa_heading        (exit 0 = every check passed)
//
// The drives are made up (positions, numbers): they test the reading, not the car's data. The rules are one file, so what
// they have to give stands here as fixed results. Every line also goes in by both programs' own calls (aa_heading_line;
// loc_parse_fix and loc_gps), and both have to come out with the same way of counting and the same course at every line.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "aa_heading.h"
extern "C" {
#include "cp_location.h"
}

static int g_failed, g_checks, g_apart;

static void check(const char* what, bool ok)
{
    ++g_checks;
    if (!ok) {
        printf("FAIL %s\n", what);
        g_failed = 1;
    }
}

static bool near(double a, double b, double by)
{
    return fabs(fmod(a - b + 540, 360) - 180) <= by;
}

// one car, its lines read by both programs' calls
struct Car {
    aa_heading h;
    loc L;
    double lat, lon;
    long long t;
    int bearing, has, reverse;
    void start()
    {
        aa_heading_init(&h);
        loc_init(&L, 0);
        lat = 44.4;
        lon = 26.1;
        t = 1000;
        bearing = has = reverse = 0;
    }
    // a line as the plugin writes it: the car's number n (< 0 none) taken as degrees counter-clockwise
    void line(double n, int mm_s)
    {
        char b[100];
        snprintf(b, sizeof(b), "%d %d %d %.0f %d 0 0", (int)floor(lat * 1e7 + 0.5), (int)floor(lon * 1e7 + 0.5), mm_s,
                 n > 0 ? (360 - n) * 1e6 : 0, n >= 0 ? 1 : 0);
        text(b);
    }
    void text(const char* b)   // the line itself, at t
    {
        int v[7];
        sscanf(b, "%d %d %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6]);
        has = aa_heading_line(&h, t, v, reverse, &bearing);
        loc_fix f;
        loc_parse_fix(b, &f);
        dr_direction(&L.dr, reverse);
        loc_gps(&L, t, &f);
        // nbt_carplay sends the line's course, else the last one known (loc_due)
        const double cp = L.fix.course >= 0 ? L.fix.course : L.course;
        if (L.heading != h.heading || h.checks != L.h_checks || (cp >= 0) != (has != 0) ||
            (has && !near(cp, bearing / 1e6, 1e-6)))
            ++g_apart;
    }
};
static Car C;

static double number(double to, int how)   // the car's number for the course "to" (clockwise), as each way counts
{
    return how == AH_256 ? fmod(floor(fmod(360 - to, 360) / 1.40625 + 0.5), 256) : how == AH_DEG ? fmod(360 - to, 360) :
           how == AH_256_CW ? fmod(floor(to / 1.40625 + 0.5), 256) : how == AH_DEG_CW ? to : 77;
}

// s seconds in the direction "to" at v m/s (backwards with C.reverse), a line a second
static void straight(double to, int how, int s, double v = 10)
{
    const double way = C.reverse ? to + 180 : to;
    while (s-- > 0) {
        C.t += 1000;
        C.lat += v * cos(way * M_PI / 180) / 111194.93;
        C.lon += v * sin(way * M_PI / 180) / (111194.93 * cos(C.lat * M_PI / 180));
        C.line(number(to, how), (int)(v * 1000));
    }
}

static const char* const NAMES[] = {"0..255 counter-clockwise", "degrees counter-clockwise", "0..255 clockwise",
                                    "degrees clockwise", "a number that means nothing"};

static void modes()
{
    static const double ways[] = {0, 90, 180, 270, 45, 135, 225, 315};
    char what[120];
    for (int how = 0; how <= AH_WAY; ++how) {
        C.start();
        straight(90, how, 12);
        straight(45, how, 12);
        if (how == AH_WAY) {   // it fits something by chance until enough directions were driven
            straight(200, how, 20);
            straight(320, how, 20);
        }
        snprintf(what, sizeof(what), "%s: found", NAMES[how]);
        check(what, C.h.heading == how);
        for (unsigned i = 0; i < sizeof(ways) / sizeof(ways[0]); ++i) {
            straight(ways[i], how, 8);
            snprintf(what, sizeof(what), "%s: north / east / south / west and between, at %.0f within a step", NAMES[how],
                     ways[i]);
            check(what, C.has && near(C.bearing / 1e6, ways[i], 1.40625) && C.h.heading == how);
        }
    }
}

static void turn()   // a long bend, 6 degrees a second: no piece is straight, the reading stays and follows the car
{
    for (int how = 0; how < AH_WAY; ++how) {
        char what[120];
        bool right = true;
        C.start();
        straight(90, how, 12);
        straight(0, how, 12);
        const unsigned checks = C.h.checks;
        for (double to = 0; to < 360; to += 6) {
            straight(to, how, 1);
            right = right && C.has && near(C.bearing / 1e6, to, 1.40625);
        }
        snprintf(what, sizeof(what), "%s: through a full turn, within a step at every line", NAMES[how]);
        check(what, right && C.h.heading == how);
        snprintf(what, sizeof(what), "%s: a bend counts no piece but the one it starts in", NAMES[how]);
        check(what, C.h.checks <= checks + 1);
    }
}

static void evidence()
{
    char t[200];
    int said = -1;
    C.start();
    straight(90, AH_256, 1);   // 0..255 counter-clockwise from the first line on, as nbt_carplay
    check("before anything is driven: 0..255 counter-clockwise, east is 90", C.has && C.bearing == 90000000);
    check("not said before it is settled", !aa_heading_said(&C.h, &said, t, sizeof(t)));
    C.start();
    straight(90, AH_DEG_CW, 3);   // 2 lines: the first piece starts
    check("degrees clockwise: not after the first piece", C.h.heading == AH_256 && C.h.checks == 0);
    straight(90, AH_DEG_CW, 3);
    check("... nor after the second", C.h.heading == AH_256 && C.h.checks == 1);
    straight(90, AH_DEG_CW, 3);
    check("... nor while the third is driven", C.h.heading == AH_256 && C.h.checks == 2);
    straight(90, AH_DEG_CW, 3);
    check("... after the third: degrees clockwise, east 90", C.h.heading == AH_DEG_CW && C.h.checks == 3 &&
                                                            C.has && near(C.bearing / 1e6, 90, 0.01));
    check("said once settled", aa_heading_said(&C.h, &said, t, sizeof(t)) &&
                               !strcmp(t, "the car's heading: degrees clockwise, 0 degrees off the way driven on average "
                                          "in 3 checks"));
    straight(90, AH_DEG_CW, 10);
    check("not again while it stays", !aa_heading_said(&C.h, &said, t, sizeof(t)));
    C.start();
    straight(90, AH_DEG, 1);   // 270: above 255 at once
    check("a number above 255: degrees at once", C.h.heading == AH_DEG && C.h.degrees && C.has &&
                                                 near(C.bearing / 1e6, 90, 0.01));
    said = -1;
    check("said at once", aa_heading_said(&C.h, &said, t, sizeof(t)) &&
                          !strcmp(t, "the car's heading: degrees counter-clockwise (a number above 255 came), not checked "
                                     "yet"));
    C.start();
    C.line(255, 0);
    check("255 is still 0..255", C.h.heading == AH_256 && !C.h.degrees);
    C.line(256, 0);
    check("256 is degrees", C.h.heading == AH_DEG && C.h.degrees);
    C.start();
    straight(90, AH_WAY, 12);
    straight(45, AH_WAY, 12);
    straight(200, AH_WAY, 20);
    straight(320, AH_WAY, 20);
    said = -1;
    check("nothing fits: the way driven, said so", C.h.heading == AH_WAY && aa_heading_said(&C.h, &said, t, sizeof(t)) &&
                                                   strstr(t, "not used, the way driven instead"));
}

// what is taken after 12 s driven in the direction "way" while the car's number is n
static int taken(double way, double n)
{
    C.start();
    for (int i = 0; i < 12; ++i) {
        C.t += 1000;
        C.lat += 10 * cos(way * M_PI / 180) / 111194.93;
        C.lon += 10 * sin(way * M_PI / 180) / (111194.93 * cos(C.lat * M_PI / 180));
        C.line(n, 10000);
    }
    return C.h.heading;
}

static void limits()
{
    check("another way 8.7 degrees better: not taken", taken(146, 146) == AH_256 && C.h.checks >= 3);
    check("... 11.1 degrees better: taken", taken(145, 145) == AH_DEG_CW);
    check("the best one 29.5 degrees off: kept", taken(90, 171) == AH_256 && C.h.checks >= 3);
    check("... 30.9 degrees off: none fits", taken(90, 170) == AH_WAY);
}

static void not_taught()
{
    C.start();
    straight(90, AH_256, 12);
    straight(0, AH_256, 12);
    const unsigned checks = C.h.checks;
    C.reverse = 1;   // backwards in R: the positions go the other way, the number stays
    straight(90, AH_256, 30);
    straight(0, AH_256, 30);
    check("reverse: nothing checked, nothing changed", C.h.checks == checks && C.h.heading == AH_256 && C.has &&
                                                       near(C.bearing / 1e6, 0, 1.40625));
    C.reverse = 0;
    for (int i = 0; i < 60; ++i)   // standing: the number wanders, the position too (a few metres)
        straight(i * 37 % 360, AH_256_CW, 1, i % 2 ? 1.5 : 0);
    check("standing or creeping: nothing checked, nothing changed", C.h.checks == checks && C.h.heading == AH_256);
    C.start();
    for (int i = 0; i < 40; ++i)   // a car park: slow, every way, numbers as 0..255 clockwise
        straight(i * 50 % 360, AH_256_CW, 2, 1.9);
    check("below 2 m/s: no checks at all", C.h.checks == 0 && C.h.heading == AH_256);
    check("the gear R", aa_heading_reverse("p 100\ng 200 R\ns 300 1000\n") == 1);
    check("the gear D, ? (manual gearbox), none", !aa_heading_reverse("p 100\ng 200 D\n") &&
                                                  !aa_heading_reverse("g 200 ?\n") && !aa_heading_reverse("p 100\n") &&
                                                  !aa_heading_reverse(""));
}

static void unknown()
{
    C.start();
    C.line(-1, 10000);
    check("no heading yet: no bearing", !C.has);
    C.line(-1, -1);
    check("no heading, no speed: no bearing", !C.has);
    straight(90, AH_256, 1);
    C.line(-1, 10000);
    check("a line without heading after one: the last one, as nbt_carplay", C.has && C.bearing == 90000000);
    C.start();
    straight(90, AH_DEG_CW, 12);
    check("the way of counting changed: the new one", C.h.heading == AH_DEG_CW && near(C.bearing / 1e6, 90, 0.01));
    int v[7] = {0, 0, 0, 1, 1, 0, 0}, b = -1;   // 0.000001 counter-clockwise: 359.999999 degrees, rounded to 0, not 360
    aa_heading h;
    aa_heading_init(&h);
    check("rounded below a whole turn", aa_heading_line(&h, 1000, v, 0, &b) && b >= 0 && b < 360000000);
    v[4] = 0;
    aa_heading_init(&h);
    check("has heading 0: none", !aa_heading_line(&h, 1000, v, 0, &b) && b == 0);
    v[3] = 360000001;
    v[4] = 1;
    aa_heading_init(&h);
    check("above 360 degrees: none", !aa_heading_line(&h, 1000, v, 0, &b));
}

// lines word for word, with what the rules have to give at each: the way of counting, the pieces so far, the bearing
struct Line {
    int ms;
    const char* text;
    int reverse, how;
    unsigned checks;
    int bearing;   // degrees clockwise x 1e6, -1 none
};

static void lines(const char* what, const Line* l, unsigned n)
{
    char t[160];
    C.start();
    for (unsigned i = 0; i < n; ++i) {
        C.t = 1000 + l[i].ms;
        C.reverse = l[i].reverse;
        C.text(l[i].text);
        snprintf(t, sizeof(t), "%s, line %u", what, i + 1);
        check(t, C.h.heading == l[i].how && C.h.checks == l[i].checks && C.has == (l[i].bearing >= 0) &&
                 (!C.has || near(C.bearing / 1e6, l[i].bearing / 1e6, 1e-5)));
    }
}

static void fixed()
{
    // 0..255 counter-clockwise: no heading, east, a line without one, north-east, backwards in R, standing
    static const Line kTurn[] = {
        {1000, "444000000 261001888 15000 0 0 0 0", 0, AH_256, 0, -1},
        {2000, "444000000 261003776 15000 168000000 1 0 0", 0, AH_256, 0, 90000000},
        {3000, "444000000 261005664 15000 168000000 1 0 0", 0, AH_256, 0, 90000000},
        {4000, "444000000 261007552 15000 168000000 1 0 0", 0, AH_256, 1, 90000000},
        {5000, "444000000 261009440 15000 168000000 1 0 0", 0, AH_256, 1, 90000000},
        {6000, "444000000 261011328 15000 168000000 1 0 0", 0, AH_256, 2, 90000000},
        {7000, "444000000 261013217 15000 0 0 0 0", 0, AH_256, 2, 90000000},
        {8000, "444000954 261014552 15000 136000000 1 0 0", 0, AH_256, 2, 45000000},
        {9000, "444001908 261015887 15000 136000000 1 0 0", 0, AH_256, 2, 45000000},
        {10000, "444002862 261017222 15000 136000000 1 0 0", 0, AH_256, 3, 45000000},
        {11000, "444003815 261018557 15000 136000000 1 0 0", 0, AH_256, 3, 45000000},
        {12000, "444004769 261019892 15000 136000000 1 0 0", 0, AH_256, 4, 45000000},
        {13000, "444003815 261018557 15000 136000000 1 0 0", 1, AH_256, 4, 45000000},
        {14000, "444002862 261017222 15000 136000000 1 0 0", 1, AH_256, 4, 45000000},
        {15000, "444002862 261017222 0 260000000 1 0 0", 0, AH_256, 4, 219375000},
    };
    // degrees clockwise, west-south-west: the 256 comes in the line that ends the third piece, two changes at once
    static const Line kWest[] = {
        {1000, "443999606 260998194 15000 107000000 1 0 0", 0, AH_256, 0, 4218750},
        {2000, "443999211 260996389 15000 107000000 1 0 0", 0, AH_256, 0, 4218750},
        {3000, "443998817 260994583 15000 107000000 1 0 0", 0, AH_256, 1, 4218750},
        {4000, "443998422 260992778 15000 107000000 1 0 0", 0, AH_256, 1, 4218750},
        {5000, "443998028 260990972 15000 107000000 1 0 0", 0, AH_256, 2, 4218750},
        {6000, "443997634 260989167 15000 107000000 1 0 0", 0, AH_256, 2, 4218750},
        {7000, "443997239 260987361 15000 104000000 1 0 0", 0, AH_DEG_CW, 3, 256000000},
        {8000, "443998507 260986715 15000 20000000 1 0 0", 0, AH_DEG_CW, 3, 340000000},
    };
    // the same numbers driven south: no way of counting fits
    static const Line kSouth[] = {
        {1000, "443998651 261000000 15000 107000000 1 0 0", 0, AH_256, 0, 4218750},
        {2000, "443997302 261000000 15000 107000000 1 0 0", 0, AH_256, 0, 4218750},
        {3000, "443995953 261000000 15000 107000000 1 0 0", 0, AH_256, 1, 4218750},
        {4000, "443994604 261000000 15000 107000000 1 0 0", 0, AH_256, 1, 4218750},
        {5000, "443993255 261000000 15000 107000000 1 0 0", 0, AH_256, 2, 4218750},
        {6000, "443991906 261000000 15000 107000000 1 0 0", 0, AH_256, 2, 4218750},
        {7000, "443990557 261000000 15000 104000000 1 0 0", 0, AH_WAY, 3, 180000000},
        {8000, "443989208 261000000 15000 0 0 0 0", 0, AH_WAY, 3, 180000000},
    };
    lines("0..255 counter-clockwise, word for word", kTurn, sizeof(kTurn) / sizeof(kTurn[0]));
    lines("degrees clockwise found at the first 256", kWest, sizeof(kWest) / sizeof(kWest[0]));
    lines("nothing fits at the first 256", kSouth, sizeof(kSouth) / sizeof(kSouth[0]));
}

// GPS noise while standing: the positions jump, the speed says 0 (unknown: they count, as for nbt_carplay)
static void jumps()
{
    C.start();
    for (int i = 0; i < 40; ++i) {
        C.t += 1000;
        C.lat = 44.4 + (i % 2 ? 30 : -30) / 111194.93;
        C.line(number(90, AH_256), 0);
    }
    check("standing, the GPS jumps 60 m: nothing checked", C.h.checks == 0);
    for (int i = 0; i < 40; ++i) {
        C.t += 1000;
        C.lat = 44.4 + (i % 2 ? 30 : -30) / 111194.93;
        C.line(number(90, AH_256), -1);
    }
    check("the same without a speed: checked, as nbt_carplay", C.h.checks > 0);
}

// made-up drives with every kind of line: both programs have to agree at each (counted in g_apart)
static unsigned g_seed = 12345;
static double rnd()   // 0..1
{
    g_seed = g_seed * 1103515245u + 12345u;
    return (g_seed >> 8 & 0xffff) / 65535.0;
}

static void random_drives()
{
    const int before = g_apart;
    unsigned lines = 0;
    for (int run = 0; run < 60; ++run) {
        const int how = run % 5;
        double to = rnd() * 360, v = 10;
        C.start();
        for (int i = 0; i < 600; ++i, ++lines) {
            const double r = rnd();
            if (r < 0.02)
                C.reverse = !C.reverse;
            if (r > 0.9)
                to = fmod(to + (rnd() - 0.5) * 40 + 360, 360);   // a turn
            if (r > 0.97)
                v = rnd() < 0.2 ? 0 : rnd() * 3 < 1 ? 1 + rnd() * 2 : rnd() * 25;
            const double way = C.reverse ? to + 180 : to, gap = rnd() < 0.05 ? 3 + rnd() * 12 : 0.5 + rnd();
            C.t += (long long)(gap * 1000);
            C.lat += v * gap * cos(way * M_PI / 180) / 111194.93 + (rnd() - 0.5) * 4 / 111194.93;
            C.lon += v * gap * sin(way * M_PI / 180) / (111194.93 * cos(C.lat * M_PI / 180));
            C.line(rnd() < 0.05 ? -1 : fmod(number(fmod(to + (rnd() - 0.5) * 6 + 360, 360), how) + 360, how == AH_256 ||
                                                       how == AH_256_CW ? 256 : 360),
                   rnd() < 0.1 ? -1 : (int)(v * 1000));
        }
    }
    char what[100];
    snprintf(what, sizeof(what), "made-up drives, %u lines: both programs the same at every one", lines);
    check(what, g_apart == before);
}

int main()
{
    modes();
    turn();
    evidence();
    limits();
    not_taught();
    unknown();
    jumps();
    fixed();
    random_drives();
    check("both programs: the same way of counting and course at every line", g_apart == 0);
    printf("%s: %d checks%s\n", g_failed ? "FAILED" : "passed", g_checks, g_failed ? "" : ", every one");
    return g_failed;
}
