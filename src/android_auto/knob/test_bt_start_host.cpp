// Host test of bt_start.hpp: the driver's phone back on the car's Bluetooth at the start.
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//   g++ -Wall -Wextra -Isrc/android_auto/knob src/android_auto/knob/test_bt_start_host.cpp -o /tmp/tbs && /tmp/tbs
#include "bt_start.hpp"
#include <stdio.h>

static int g_fail = 0, g_n = 0;
static void check(const char* what, bool ok) { ++g_n; if (!ok) { ++g_fail; printf("FAIL %s\n", what); } }

// nbt_knob's start at 16.4 s, the unit heard at `heard`, nbt_carplay waiting from `waits` on (-1: never), both in ms:
// when the selection is set
static long long setAt(long long heard, long long waits) {
    for (long long t = 16400; t < 200000; t += 500)
        if (btstart::holdOver(t, 16400 + btstart::kHoldMs, waits >= 0 && t >= waits, t >= heard)) return t;
    return -1;
}

int main() {
    const long long car = setAt(39100, 46000);   // the car's start of 2026-12-15 (78.7 s then)
    check("local wireless: as soon as nbt_carplay waits", car >= 46000 && car <= 46500);
    check("the unit not heard yet: when it is", setAt(52000, 46000) >= 52000 && setAt(52000, 46000) <= 52500);
    check("the bridge board, the cable, no phone: the minute as before", setAt(39100, -1) == 76400);
    check("the unit never heard: the minute", setAt(1000000, 46000) == 76400);
    check("connected 1 s later, else the car first", btstart::connectAfter(true) == 1000 && btstart::connectAfter(false) == 5000);
    check("a start without a leftover: the car has 10 s", btstart::firstRound(false) == 10000);
    check("after a session as before", btstart::firstRound(true) == 15000);
    check("the start's give-back: a phone the car's telephone leaves it, as before", btstart::leaveAsItIs(true, false));
    check("... not while nbt_carplay waits: that phone may be a friend's (2026-12-21)", !btstart::leaveAsItIs(true, true));
    check("... no phone: given back", !btstart::leaveAsItIs(false, false) && !btstart::leaveAsItIs(false, true));
    check("reclaim: fires immediately when busy and idle", btstart::shouldReclaimIap(5000, 0, 0, true, true));
    check("reclaim: skipped when not busy", !btstart::shouldReclaimIap(5000, 0, 0, false, true));
    check("reclaim: skipped when BT command already running", !btstart::shouldReclaimIap(5000, 0, 0, true, false));
    check("reclaim: rate-limited within 20 s", !btstart::shouldReclaimIap(24999, 25000, 1, true, true));
    check("reclaim: allowed again at 20 s", btstart::shouldReclaimIap(25000, 25000, 1, true, true));
    check("reclaim: stops after 3 attempts", !btstart::shouldReclaimIap(100000, 25000, 3, true, true));
    check("stepIsReady: matches ready with newline", btstart::stepIsReady("ready\n") && btstart::stepIsReady("ready"));
    check("stepIsReady: rejects waiting stages", !btstart::stepIsReady("Wireless: Wi-Fi \"NBT-CarPlay\" ready\n"));
    check("stepIsReady: rejects empty or null", !btstart::stepIsReady("") && !btstart::stepIsReady(0));
    printf("%d checks, %d failed\n", g_n, g_fail);
    return g_fail != 0;
}
