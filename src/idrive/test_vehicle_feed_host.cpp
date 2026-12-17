// Host test of vehicle_feed.hpp, the plugin's speed / gear / GPS-time file for CarPlay.
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//   g++ -Wall -Wextra -Isrc/idrive src/idrive/test_vehicle_feed_host.cpp -o /tmp/tvf && /tmp/tvf
#include "vehicle_feed.hpp"
#include <string.h>

static int g_fail = 0, g_n = 0;
static void check(const char* what, bool ok) { ++g_n; if (!ok) { ++g_fail; printf("FAIL %s\n", what); } }

int main() {
    vfeed::Feed f;
    memset(&f, 0, sizeof(f));
    char b[800];
    check("nothing known: empty", vfeed::text(f, b, sizeof(b)) == 0 && !b[0]);
    vfeed::speed(f, 36.0, 1000);
    vfeed::gear(f, 5, 1200);
    vfeed::gps(f, 1300);
    vfeed::text(f, b, sizeof(b));
    check("one of each", !strcmp(b, "p 1300\ng 1200 D\ns 1000 10000\n"));
    check("not a speed", !vfeed::speed(f, -1, 1400) && !vfeed::speed(f, 401, 1400) && !vfeed::speed(f, 0.0 / 0.0, 1400));
    vfeed::speed(f, 37.0, 1000);
    vfeed::text(f, b, sizeof(b));
    check("two in one ms stay apart", strstr(b, "s 1001 10278\n") != 0);
    for (int i = 0; i < 40; ++i) vfeed::speed(f, 400, 4000000000LL + i * 10);
    const size_t n = vfeed::text(f, b, sizeof(b));
    int lines = 0;
    for (const char* p = b; (p = strstr(p, "s ")) != 0; ++p) ++lines;
    check("the last 16 only, whole, the oldest first", lines == 16 && n == strlen(b) && b[n - 1] == '\n' &&
                                                           strstr(b, "s 4000000240 111111\n") && strstr(b, "s 4000000390 111111\n"));
    check("gears", vfeed::gearLetter(1) == 'N' && vfeed::gearLetter(2) == 'R' && vfeed::gearLetter(3) == 'P' &&
                       vfeed::gearLetter(5) == 'D' && vfeed::gearLetter(9) == 'D' && vfeed::gearLetter(4) == '?' && vfeed::gearLetter(14) == 'D' && vfeed::gearLetter(15) == '?' &&
                       vfeed::gearLetter(-1) == '?');
    char tiny[12];
    check("no room: cut, never over", vfeed::text(f, tiny, sizeof(tiny)) < sizeof(tiny));
    printf("%d checks, %d failed\n", g_n, g_fail);
    return g_fail != 0;
}
