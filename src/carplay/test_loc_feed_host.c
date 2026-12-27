/* nbt_carplay host test: the car's files and what is kept of dead reckoning (cp_loc_feed.c), with a clock of its own.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 *   mkdir -p /tmp/lf && gcc -std=gnu99 -Wall -Wextra -pthread -Isrc/carplay -DLOC_RAM='"/tmp/lf"' \
 *       src/carplay/test_loc_feed_host.c src/carplay/cp_loc_feed.c src/carplay/cp_location.c src/carplay/cp_dr.c -lm \
 *       -o test_loc_feed && ./test_loc_feed        (exit 0 = every check passed)
 *
 * A simulated car writes nbt-aa-gps, -vehicle and -motion as the plugin and nbt_knob do, five times a second; every write
 * to the "storage" (the state directory) is counted: the calibration is kept when learned and when it changed, never for
 * a date. A run = one CarPlay session: the test starts itself again for each (cp_loc_feed.c has one per process).
 */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "cp.h"

struct cp_options g_opt;
static int g_failed, g_checks, g_writes;
static long long g_ms = 100000;
static char g_said[400000];

static void check(const char* what, int ok)
{
    ++g_checks;
    if (!ok) {
        printf("FAIL %s\n", what);
        g_failed = 1;
    }
}

void say(const char* fmt, ...)
{
    const size_t n = strlen(g_said);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_said + n, sizeof(g_said) - n - 1, fmt, ap);
    va_end(ap);
    strcat(g_said, "\n");
}
long long ms_now(void) { return g_ms; }
int file_read(const char* path, void* b, unsigned size)
{
    FILE* f = fopen(path, "rb");
    const int n = f ? (int)fread(b, 1, size, f) : -1;
    if (f)
        fclose(f);
    return n;
}
int file_write(const char* path, const void* d, unsigned n)
{
    FILE* f = fopen(path, "wb");
    if (!f)
        return -1;
    fwrite(d, 1, n, f);
    return fclose(f);
}
static void kept_path(char* p, const char* name) { sprintf(p, "%s/%s", g_opt.state_dir, name); }
int state_read(const char* name, void* b, unsigned size)
{
    char p[200];
    kept_path(p, name);
    return file_read(p, b, size);
}
int state_write(const char* name, const void* d, unsigned n)
{
    char p[200];
    kept_path(p, name);
    ++g_writes;
    return file_write(p, d, n);
}

static struct { double lat, lon, heading, ticks, scale; } g_car = {44.4, 26.1, 90, 1000, 0.0101283};

static void text_file(const char* name, const char* fmt, ...)
{
    char p[200], b[16384];
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    snprintf(p, sizeof(p), LOC_RAM "/%s", name);
    file_write(p, b, (unsigned)n);
}

/* s seconds at v m/s, turning w degrees a second clockwise; with or without the GPS */
static void drive(double s, double v, double w, int with_gps)
{
    const long long end = g_ms + (long long)(s * 1000);
    static char motion[8192];
    static int last_v = -1;
    while (g_ms < end) {
        int i;
        motion[0] = 0;
        for (i = 0; i < 4; ++i) {   /* 20 a second, five files a second */
            unsigned c;
            g_ms += 50;
            g_car.heading = fmod(g_car.heading + w * 0.05 + 360, 360);
            g_car.lat += v * 0.05 * cos(g_car.heading * M_PI / 180) / 111194.93;
            g_car.lon += v * 0.05 * sin(g_car.heading * M_PI / 180) / (111194.93 * cos(g_car.lat * M_PI / 180));
            g_car.ticks += v * 0.05 / g_car.scale;
            c = (unsigned)fmod(g_car.ticks, 65535);
            sprintf(motion + strlen(motion), "r %lld %u %u\ny %lld %d\n", g_ms, c, c, g_ms, (int)(-w * 1000));
        }
        text_file("nbt-aa-motion", "%s", motion);
        if (with_gps && g_ms % 1000 == 0) {
            const double n = floor(fmod(360 - g_car.heading, 360) / 1.40625 + 0.5);
            text_file("nbt-aa-gps", "%d %d %d %.0f 1 0 0\n", (int)(g_car.lat * 1e7), (int)(g_car.lon * 1e7), (int)(v * 1000),
                      n > 0 ? (360 - n) * 1e6 : 0);
            text_file("nbt-aa-vehicle", "p %lld\ns %lld %d\n", g_ms, g_ms - (int)(v * 1000 == last_v ? 900 : 0), (int)(v * 1000));
            last_v = (int)(v * 1000);
        } else if (!with_gps && g_ms % 1000 == 0)
            text_file("nbt-aa-vehicle", "s %lld %d\n", g_ms, (int)(v * 1000));
        location_poll();
    }
}

static void bends(void)
{
    int i;
    for (i = 0; i < 4; ++i) {
        drive(6, 10, i & 1 ? -10 : 10, 1);
        drive(5, 10, 0, 1);
    }
}

static const char* page(void)
{
    static char b[1000];
    const int n = file_read(LOC_RAM "/nbt-aa-dr", b, sizeof(b) - 1);
    b[n > 0 ? n : 0] = 0;
    return b;
}

static const char* kept(void)
{
    static char b[1000];
    const int n = state_read("wheel-scale", b, sizeof(b) - 1);
    b[n > 0 ? n : 0] = 0;
    return b;
}

static long long field(const char* text, const char* key)
{
    const char* p = strstr(text, key);
    return p ? atoll(p + strlen(key)) : -1;
}

#define RECENT(T) ((T) > 0 && llabs((long long)time(0) - (T)) < 60)

static void first_drive(void)
{
    double x;
    int sign;
    unlink(LOC_RAM "/nbt-aa-dr");
    unlink(LOC_RAM "/kept/wheel-scale");
    location_start();
    drive(5, 0, 0, 1);
    check("first drive: the steps from nothing", strstr(page(), "state=learning\n") && strstr(page(), "paths=0\npaths_need=10\nturns=0\nturns_need=3\n"));
    bends();
    check("the turns learned", strstr(page(), "turns=3\n") && strstr(page(), "state=learning\n"));
    drive(40, 10, 0, 1);
    check("some paths", field(page(), "\npaths=") >= 2 && field(page(), "\npaths=") < 10);
    check("nothing written before it is learned", g_writes == 0 && !kept()[0]);
    drive(120, 10, 0, 1);
    check("learned: written once", g_writes == 1 && strstr(page(), "state=ready\n"));
    check("the first line as the first version's file", sscanf(kept(), "%lf %d\nlearned=", &x, &sign) == 2 && sign == 1 &&
                                                            fabs(x / 0.0101283 - 1) < 0.01);
    check("its dates", RECENT(field(kept(), "\nlearned=")) && field(kept(), "\nchanged=") == 0 && field(kept(), "\nupdates=") == 0);
    drive(1500, 10, 0, 1);
    printf("  off %.1f m after 500 m, %lld checks\n", atof(strstr(page(), "\noff=") ? strstr(page(), "\noff=") + 5 : "-1"), field(page(), "\nchecks="));
    check("the accuracy check", field(page(), "\nchecks=") >= 20 && field(page(), "\noff_after=") == 500 && field(page(), "\noff=") >= 0);
    check("15 km more: confirmed, in RAM only", g_writes == 1 && RECENT(field(page(), "\nconfirmed=")) && !strstr(kept(), "confirmed"));
    location_end();
}

static void later_drive(void)   /* the same car: nothing to write at all */
{
    char b[1000];
    const long long c = field(page(), "\nconfirmed=");
    const long long checks = field(page(), "\nchecks=");
    strcpy(b, kept());
    location_start();
    drive(5, 0, 0, 1);
    check("the next session: ready at once, the last confirmation still there", strstr(page(), "state=ready\n") && c > 0 &&
                                                                                     field(page(), "\nconfirmed=") == c);
    check("the checks of the session before too", checks > 16 && field(page(), "\nchecks=") >= 16 && field(page(), "\nchecks=") <= checks);
    drive(600, 10, 0, 1);
    check("no write in a whole drive", g_writes == 0 && !strcmp(b, kept()));
    drive(20, 10, 0, 0);
    check("in a tunnel", strstr(page(), "state=active\n") != 0);
    drive(5, 10, 0, 1);
    check("and out: how far off, in the log too", strstr(page(), "state=ready\n") && field(page(), "\ngone_m=") > 150 && field(page(), "\ngone_off=") >= 0 &&
                                                       strstr(g_said, "the GPS is back: dead reckoning was "));
    location_end();
}

static void without_gps(void)   /* the test switch: as a tunnel, the lines still coming */
{
    char b[2000];
    int n;
    location_start();
    drive(40, 10, 0, 1);
    check("before the test", strstr(page(), "state=ready\n") != 0);
    text_file("nbt-aa-location-nogps", "\n");
    drive(25, 10, 0, 1);
    check("the GPS ignored: dead reckoning", strstr(page(), "state=active\n") && strstr(g_said, "TEST: the car's GPS is ignored"));
    n = file_read(LOC_RAM "/nbt-aa-location-status", b, sizeof(b) - 1);
    b[n > 0 ? n : 0] = 0;
    check("in the status", strstr(b, "gps: dead reckoning") && strstr(b, "TEST: the car's GPS is ignored for "));
    unlink(LOC_RAM "/nbt-aa-location-nogps");
    drive(5, 10, 0, 1);
    check("removed: the GPS again, and how far off it was", strstr(page(), "state=ready\n") && strstr(g_said, "TEST over: the car's GPS is used again") &&
                                                                field(page(), "\ngone_m=") > 200 && field(page(), "\ngone_off=") < 10);
    text_file("nbt-aa-location-nogps", "\n");
    drive(310, 10, 0, 1);
    check("forgotten: over by itself after 5 minutes", access(LOC_RAM "/nbt-aa-location-nogps", F_OK) != 0 && strstr(page(), "state=ready\n"));
    check("nothing written for it", g_writes == 0);
    location_end();
}

static void after_restart(void)   /* RAM empty, and the first version's file: no dates in it */
{
    unlink(LOC_RAM "/nbt-aa-dr");
    state_write("wheel-scale", "0.0101283 1\n", 12);
    g_writes = 0;
    location_start();
    drive(5, 0, 0, 1);
    check("the first version's file: its own date, no confirmation", RECENT(field(page(), "\nlearned=")) && field(page(), "\nconfirmed=") == 0 &&
                                                                          strstr(page(), "state=ready\n"));
    check("not written again for that", g_writes == 0 && !strcmp(kept(), "0.0101283 1\n"));
    g_car.scale *= 1.03;   /* other tyres */
    drive(350, 10, 0, 1);
    check("other tyres: written once, counted, the first date kept", g_writes == 1 && field(kept(), "\nupdates=") == 1 &&
                                                                          RECENT(field(kept(), "\nchanged=")) && RECENT(field(kept(), "\nlearned=")));
    location_end();
}

static void slow_first(void)   /* the car's two drives of 2026-12-15: learned too long, then a drive with few paths */
{
    state_write("wheel-scale", "0.0101283 1\nlearned=1797353563\nchanged=0\nupdates=0\n", 50);
    text_file("nbt-aa-dr", "state=ready\nscale=0.0101283\nconfirmed=0\noff=18.3\nchecks=3\noffs=20.3,18.3,19.5\n");
    g_writes = 0;
    g_car.scale = 0.0098530;
    location_start();
    drive(5, 0, 0, 1);
    check("the checks from before are there", field(page(), "\nchecks=") == 3);
    drive(150, 10, 0, 1);
    check("12 to 15 paths: the better scale is kept", g_writes == 1 && fabs(atof(kept()) / 0.0098530 - 1) < 0.005 &&
                                                         field(kept(), "\nupdates=") == 1 && field(kept(), "\nlearned=") == 1797353563);
    drive(250, 10, 0, 1);
    check("the accuracy is the better scale's", g_writes == 1 && field(page(), "\nchecks=") >= 2 && atof(strstr(page(), "\noff=") + 5) < 5);
    location_end();
    /* once refined (updates=1), a short ~12-path 2.8% noisy drive does not bounce the saved scale back */
    g_writes = 0;
    g_car.scale = 0.0101283;
    location_start();
    drive(150, 10, 0, 1);
    check("after updates=1: 12-15 paths 2.8% off does not quick-save", g_writes == 0 && field(kept(), "\nupdates=") == 1);
    location_end();
}

static void reset_drive(void)
{
    location_start();
    drive(5, 0, 0, 1);
    check("before the reset", strstr(page(), "state=ready\n") != 0);
    text_file("nbt-aa-dr-reset", "");
    drive(2, 0, 0, 1);
    check("reset: forgotten, the file gone, the request taken", !kept()[0] && strstr(page(), "state=learning\n") &&
                                                                     strstr(page(), "paths=0\n") && strstr(page(), "turns=0\n") &&
                                                                     strstr(page(), "learned=0\n") && strstr(page(), "confirmed=0\n") &&
                                                                     access(LOC_RAM "/nbt-aa-dr-reset", F_OK) != 0);
    bends();
    drive(160, 10, 0, 1);
    check("and learned again", g_writes == 1 && strstr(page(), "state=ready\n") && field(kept(), "\nupdates=") == 0);
    location_end();
}

static void reset_before(void)   /* asked without a session: the plugin removed the file, the request waits */
{
    state_write("wheel-scale", "0.0101283 1\n", 12);
    g_writes = 0;
    text_file("nbt-aa-dr-reset", "");
    location_start();
    drive(2, 0, 0, 1);
    check("a reset without a session: at the next one's start", !kept()[0] && strstr(page(), "state=learning\n"));
    state_write("wheel-scale", "99 7\n", 5);
    location_end();
}

static void no_wheels(void)
{
    state_write("wheel-scale", "0.0101283 1\n", 12);
    g_writes = 0;
    location_start();
    g_ms += 3000;
    location_poll();
    check("learned, but no wheels heard: waiting, and why", strstr(page(), "state=waiting\nwhy=no wheel ticks\n") != 0);
    state_write("wheel-scale", "99 7\n", 5);
    location_end();
}

static void rubbish(void)
{
    g_writes = 0;
    location_start();
    drive(2, 0, 0, 1);
    check("a damaged file: learning from the start", strstr(page(), "state=learning\n") && strstr(page(), "learned=0\n") && g_writes == 0);
    location_end();
}

/* a drive played back (scripts/fake_drive.py): its points instead of the car's, GGA and RMC only; stopped when the car
 * moves; the road's limit and the end logged, never a position */
static void replayed(void)
{
    static char out[LOC_MAX][LOC_SENTENCE];
    struct loc_link k;
    unsigned n, i;
    int gga = 0, pascd = 0;
    location_start();
    drive(5, 0, 0, 1);
    text_file("nbt-aa-location-replay", "# a test\n0 47.1 13.0 10 0 50\n10 47.1009 13.0 10 0 70\n20 47.1018 13.0 10 90 0\n");
    drive(5, 0, 0, 1);
    check("started", strstr(g_said, "REPLAY: a drive of 3 points, 20 s") && strstr(g_said, "the road's limit is 50 km/h"));
    memset(&k, 0, sizeof(k));
    location_request(&k, LOC_GGA | LOC_RMC | LOC_PASCD);
    n = location_due("test", &k, out);
    for (i = 0; i < n; ++i) {
        gga += !strncmp(out[i], "$GPGGA", 6) && strstr(out[i], ",4706.0") != 0;
        pascd += !strncmp(out[i], "$PASCD", 6);
    }
    check("its position goes out, valid, not the car's", gga == 1 && strstr(out[1], "$GPRMC") && strstr(out[1], ",A,4706.0"));
    check("no speed of the car's (it stands)", pascd == 0);
    drive(10, 0, 0, 1);
    check("the next road's limit", strstr(g_said, "the road's limit is 70 km/h") != 0);
    drive(10, 0, 0, 1);
    check("the end: standing there", strstr(g_said, "REPLAY: the end of the drive") != 0);
    drive(2, 5, 0, 1);
    check("the car moves: over", strstr(g_said, "REPLAY over (the car moves)") != 0);
    n = location_due("test", &k, out);
    check("the car's own position again", n == 0 || !strstr(out[0], ",4706.0"));
    unlink(LOC_RAM "/nbt-aa-location-replay");
    location_end();
}

/* the web page's controls: the factor, live, and the status it reads (where, how fast, why it stopped) */
static double status_of(const char* key)
{
    static char b[400];
    const int n = file_read(LOC_RAM "/nbt-aa-location-replay-status", b, sizeof(b) - 1);
    const char* p;
    b[n > 0 ? n : 0] = 0;
    p = strstr(b, key);
    return p ? atof(p + strlen(key)) : -1;
}
static void replay_factor(void)
{
    char b[400];
    int n;
    location_start();
    drive(5, 0, 0, 1);
    text_file("nbt-aa-location-replay", "0 47.1 13.0 10 0 50\n100 47.109 13.0 10 0 50\n");
    drive(5, 0, 0, 1);
    /* the status is written once a second: up to a second behind (three at three times as fast) */
    check("playing, at 5 s", status_of("state=") == -1 ? 0 : status_of("\nt=") > 3.5 && status_of("\nt=") < 6.5 &&
                                                            status_of("\nkmh=") > 35 && status_of("\nkmh=") < 37);
    text_file("nbt-aa-location-replay-factor", "3\n");
    drive(4, 0, 0, 1);
    check("three times as fast: 12 s of the drive in 4, its speed too",
          status_of("\nt=") > 13.5 && status_of("\nt=") < 18.5 && status_of("\nkmh=") > 107 && status_of("\nkmh=") < 109 &&
          status_of("\nfactor=") == 3 && strstr(g_said, "REPLAY: 3 times as fast") != 0);
    unlink(LOC_RAM "/nbt-aa-location-replay-factor");
    drive(2, 0, 0, 1);
    check("the factor removed: as fast as the drive again", status_of("\nfactor=") == 1);
    unlink(LOC_RAM "/nbt-aa-location-replay");
    drive(1, 0, 0, 1);
    n = file_read(LOC_RAM "/nbt-aa-location-replay-status", b, sizeof(b) - 1);
    b[n > 0 ? n : 0] = 0;
    check("stopped, and why", strstr(b, "state=stopped\n") && strstr(b, "why=its file was removed\n"));
    check("no position in the log", !strstr(g_said, "47.1"));
    unlink(LOC_RAM "/nbt-aa-location-replay-status");
    location_end();
}

int main(int argc, char** argv)
{
    static void (*const runs[])(void) = {first_drive, later_drive, without_gps, after_restart, slow_first, reset_drive, reset_before, no_wheels, rubbish, replayed, replay_factor};
    const unsigned n = sizeof(runs) / sizeof(runs[0]);
    g_opt.state_dir = LOC_RAM "/kept";
    setenv("NBT_CAR_GPS", "1", 1);
    if (argc > 1) {
        const int i = atoi(argv[1]);
        g_ms += i * 10000000LL;
        unlink(LOC_RAM "/nbt-aa-gps");
        unlink(LOC_RAM "/nbt-aa-vehicle");
        unlink(LOC_RAM "/nbt-aa-motion");
        unlink(LOC_RAM "/nbt-aa-location-nogps");
        unlink(LOC_RAM "/nbt-aa-location-replay");
        unlink(LOC_RAM "/nbt-aa-location-replay-factor");
        runs[i]();
        check("no position in the log or on the page", !strstr(g_said, "44.4") && !strstr(page(), "44.4") && !strstr(page(), "=444"));
        printf("  run %d: %d checks\n", i, g_checks);
        return g_failed;
    }
    mkdir(LOC_RAM, 0755);
    mkdir(LOC_RAM "/kept", 0755);
    unlink(LOC_RAM "/nbt-aa-dr-reset");
    for (unsigned i = 0; i < n; ++i) {
        char cmd[400];
        fflush(stdout);
        snprintf(cmd, sizeof(cmd), "'%s' %u", argv[0], i);
        if (system(cmd))
            g_failed = 1;
    }
    printf("%s\n", g_failed ? "FAILED" : "all passed");
    return g_failed;
}
