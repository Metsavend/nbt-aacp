// Host test of dr_page.hpp, the lines of iDrive's page Advanced > Dead reckoning.
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//   g++ -Wall -Wextra -Isrc/idrive src/idrive/test_dr_page_host.cpp -o /tmp/tdp && /tmp/tdp
#include "dr_page.hpp"

static int g_fail = 0, g_n = 0;
static char L[drpage::kLines][drpage::kWidth];
static void line(const char* what, int i, const char* want) {
    ++g_n;
    if (strcmp(L[i], want)) { ++g_fail; printf("FAIL %s, line %d:\n  got      \"%s\"\n  expected \"%s\"\n", what, i, L[i], want); }
}
static void check(const char* what, bool ok) { ++g_n; if (!ok) { ++g_fail; printf("FAIL %s\n", what); } }

int main() {
    setenv("TZ", "EET-2", 1);
    tzset();
    check("nothing: no reset", !drpage::lines("", "", 0, false, L));
    line("nothing", 0, "Status: not learned yet");
    line("nothing", 1, "Connect CarPlay and drive to start learning");
    line("nothing", 2, "");
    const char* step = "state=learning\nwhy=\npaths=2\npaths_need=10\nturns=3\nturns_need=3\nscale=0.0000000\nlearned=0\n";
    check("learning: there is something to reset", drpage::lines(step, "", 0, true, L));
    line("learning", 0, "Status: learning, 60 %");
    line("learning", 1, "Step 1: steady stretches of 100 m: 2 of 10");
    line("learning", 2, "Step 2: bends: 3 of 3, done");
    line("learning", 3, "Drive straight above 18 km/h at a steady speed");
    line("learning", 4, "Keep CarPlay connected until it is ready");
    drpage::lines(step, "", 0, false, L);
    line("the session over before it was ready: lost", 0, "Status: not learned yet");
    drpage::lines("state=learning\npaths=0\npaths_need=10\nturns=0\nturns_need=3\n", "", 0, true, L);
    line("the start", 0, "Status: learning, 0 %");
    line("the start", 3, "Drive above 18 km/h: straight at a steady speed, and bends");
    drpage::lines("state=learning\npaths=10\npaths_need=10\nturns=1\nturns_need=3\n", "", 0, true, L);
    line("bends left", 0, "Status: learning, 66 %");
    line("bends left", 3, "Take some bends above 18 km/h");
    const char* kept = "0.0101283 1\nlearned=1797346320\nchanged=0\nupdates=0\n";   // 2026-12-15 14:52 UTC
    check("learned: reset", drpage::lines("", kept, 5, false, L));
    line("after a restart, no phone", 0, "Status: ready");
    line("after a restart, no phone", 1, "Learned: 15 Dec 2026, 16:52");
    line("after a restart, no phone", 2, "Last changed: never");
    line("after a restart, no phone", 3, "Last confirmed: not since the last restart");
    line("after a restart, no phone", 4, "Accuracy: not measured since the last restart");
    line("after a restart, no phone", 5, "");
    const char* run = "state=active\nwhy=\npaths=10\npaths_need=10\nturns=3\nturns_need=3\nscale=0.0101283\nlearned=1\nchanged=0\n"
                      "updates=0\nconfirmed=1797350000\noff=4.4\noff_after=500\nchecks=12\noffs=3.9,4.4\ngone_off=12\ngone_m=800\n";
    drpage::lines(run, "0.0101283 1\nlearned=1797346320\nchanged=1797346380\nupdates=2\n", 0, true, L);
    line("in a tunnel", 0, "Status: in use, no GPS at the moment");
    line("in a tunnel", 2, "Last changed: 15 Dec 2026, 16:53 (2 updates)");
    line("in a tunnel", 3, "Last confirmed: 15 Dec 2026, 17:53");
    line("in a tunnel", 4, "Accuracy: 4 m off after 500 m (12 checks)");
    line("in a tunnel", 5, "Last time without GPS: 12 m off after 800 m");
    drpage::lines(run, kept, 0, false, L);
    line("the session over: not in use", 0, "Status: ready");
    line("the session over: its numbers stay", 4, "Accuracy: 4 m off after 500 m (12 checks)");
    drpage::lines("", "0.0101283 1\n", 1797346320, false, L);
    line("the first version's file: its own date", 1, "Learned: 15 Dec 2026, 16:52");
    drpage::lines("state=waiting\nwhy=no wheel ticks\n", kept, 0, true, L);
    line("no wheels", 0, "Status: learned, but no wheel data from the car");
    drpage::lines("state=waiting\nwhy=no yaw rate\n", kept, 0, true, L);
    line("no yaw", 0, "Status: learned, but no yaw rate from the car");
    check("a damaged file: as none", !drpage::lines("", "99 7\n", 5, false, L));
    line("a damaged file", 0, "Status: not learned yet");
    setenv("TZ", "UTC0", 1);
    tzset();
    drpage::lines("", kept, 0, false, L);
    line("no time zone: said so", 1, "Learned: 15 Dec 2026, 14:52 UTC");
    for (int i = 0; i < drpage::kLines; ++i) check("not too long for a line", strlen(L[i]) < 62);
    printf("%d checks, %d failed\n", g_n, g_fail);
    return g_fail != 0;
}
