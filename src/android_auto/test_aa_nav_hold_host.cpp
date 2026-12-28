// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu. GNU GPL version 3 with the additional permission in NOTICE.md (GPLv3 parts).
// Host test of aa_nav_hold.h: a new manoeuvre never goes out with the distance of the one before.
//   g++ -std=gnu++98 -Wall -Wextra -Isrc/android_auto src/android_auto/test_aa_nav_hold_host.cpp -o t && ./t
#include "aa_nav_hold.h"
#include <stdio.h>
#include <string>

static int g_bad;
static void check(const char* what, bool ok) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++g_bad; }

// the session's side in small: what nav.state holds
struct Phone {
    aa_nav_hold h; int type; std::string road; long long dist; int outType; long long outDist; long long now; int writes;
    Phone() : type(0), dist(-1), outType(-9), outDist(-9), now(1000), writes(0) { h.until = 0; h.turn = h.fresh = 0; }
    void write() {
        const int w = aa_nav_hold_write(&h, now);
        if (!w) return;
        if (w == 2) dist = -1;
        outType = type; outDist = dist; ++writes;
    }
    void step(int t, const char* r) {
        aa_nav_hold_step(&h, t != type, t != type || road != r, dist, now);
        type = t; road = r; write();
    }
    void metres(long long d) { aa_nav_hold_dist(&h, dist, d); dist = d; write(); }
    void end() { aa_nav_hold_end(&h); dist = -1; write(); }
    bool out(int t, long long d) const { return outType == t && outDist == d; }
};

int main() {
    {
        Phone p; p.step(8, "A");
        check("the route's first step goes out at once", p.out(8, -1));
        p.metres(300); p.metres(20);
        check("its distance counts down", p.out(8, 20));
        p.now += 100; p.step(7, "B");
        check("the next step waits: the one before stays", p.out(8, 20));
        p.now += 400; p.write();
        check("... also when written again meanwhile", p.out(8, 20));
        p.metres(900);
        check("... and goes out with its own distance", p.out(7, 900));
        p.step(7, "B");
        check("the same step again does not wait", p.out(7, 900) && p.writes == 5);
    }
    {
        Phone p; p.step(8, "A"); p.metres(15); p.step(34, "B");
        p.now += AA_NAV_HOLD_MS - 1; p.write();
        check("no distance: waits", p.out(8, 15));
        p.now += 1; p.write();
        check("... not for ever: then without a distance", p.out(34, -1));
        p.metres(200);
        check("... until it comes", p.out(34, 200));
    }
    {
        Phone p; p.step(8, "A"); p.metres(15); p.metres(800); p.step(7, "B");
        check("the distance before its step: nothing to wait for", p.out(7, 800));
        p.metres(790); p.metres(10); p.step(8, "C");
        check("... once only", p.out(7, 10));
    }
    {
        Phone p; p.step(8, "A"); p.metres(100); p.step(8, "A / Main St");
        p.now += AA_NAV_HOLD_MS; p.write();
        check("the street alone changed: the distance is kept", p.out(8, 100));
    }
    {
        Phone p; p.step(8, "A"); p.metres(15); p.step(7, "B"); p.now += 1000; p.step(34, "C");
        p.now += 500; p.write();
        check("a second step does not wait longer", p.out(34, -1));
    }
    {
        Phone p; p.step(8, "A"); p.metres(15); p.step(7, "B"); p.end();
        check("the route ended: written at once", p.out(7, -1));
        p.step(8, "D");
        check("the next route starts without the old distance", p.out(8, -1));
    }
    printf(g_bad ? "%d FAILED\n" : "all passed\n", g_bad);
    return g_bad != 0;
}
