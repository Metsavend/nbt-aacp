// Host test of motion_feed.hpp, the wheel counters and the yaw rate heard on the MOST bus.
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//   g++ -Wall -Wextra -Isrc/android_auto/knob src/android_auto/knob/test_motion_feed_host.cpp -o /tmp/tmf && /tmp/tmf
#include "motion_feed.hpp"
#include <string.h>

static int g_fail = 0, g_n = 0;
static void check(const char* what, bool ok) { ++g_n; if (!ok) { ++g_fail; printf("FAIL %s\n", what); } }

int main() {
    static motion::Feed f;
    static char b[16384];
    const uint8_t front[10] = {0x12, 0x34, 0x12, 0x40, 0x00, 0x10, 0, 0, 0, 0}, rear[6] = {0, 1, 0, 2, 0, 3};
    const uint8_t bad[6] = {0xFF, 0xFF, 0, 2, 0, 3}, yaw[2] = {0x80, 0x64}, yawNeg[2] = {0x7F, 0x9C}, inv[2] = {0xFF, 0xFF};
    const uint8_t fwd = 1, rev = 2, none = 7;
    check("first front", motion::take(f, 0xCA1, 0x200C, 0x3002, front, 10, 1000));
    check("its copy for another receiver: nothing new", !motion::take(f, 0xCA1, 0x200C, 0x2021, front, 10, 1001));
    motion::take(f, 0xCA2, 0x200C, 0x3002, rear, 6, 1002);
    motion::take(f, 0x624, 0x200C, 0x3002, yaw, 2, 1003);
    motion::take(f, 0x626, 0x200C, 0x3002, &fwd, 1, 1004);
    motion::take(f, 0x22C, 0x200C, 0x3002, &fwd, 1, 1004);
    motion::text(f, b, sizeof(b), 1010);
    check("records", !strcmp(b, "f 1000 4660 4672\nr 1002 1 2\ny 1003 500\nd 1004 1\n"));
    motion::take(f, 0x624, 0x200C, 0x3002, yawNeg, 2, 1100);
    motion::take(f, 0x624, 0x200C, 0x3002, inv, 2, 1200);
    motion::take(f, 0xCA2, 0x200C, 0x3002, bad, 6, 1200);
    motion::take(f, 0xCA2, 0x200C, 0x3002, rear, 5, 1300);
    motion::take(f, 0x626, 0x200C, 0x3002, &none, 1, 1300);
    motion::take(f, 0x626, 0x200C, 0x3002, &rev, 1, 1400);
    motion::text(f, b, sizeof(b), 1400);
    check("invalid ones and odd lengths left out", !strstr(b, "65535") && !strstr(b, " 1200") && !strstr(b, " 1300"));
    check("yaw to the other side, reverse", strstr(b, "y 1100 -500\n") && strstr(b, "d 1400 2\n"));
    motion::text(f, b, sizeof(b), 2700);
    check("older than 1.5 s: gone", !strstr(b, " 1100 ") && strstr(b, "d 1400 2\n"));
    motion::text(f, b, sizeof(b), 900000);
    check("the last direction stays", !strcmp(b, "d 1400 2\n"));
    check("another function", !motion::take(f, 0x621, 0x200C, 0x3002, yaw, 2, 1500) && f.other == 1);
    motion::report(f, b, sizeof(b), 1000);
    check("report", strstr(b, "front wheels CA1 1.0/s (200C -> 2021)") && strstr(b, "some not valid") && strstr(b, "1 other"));
    static motion::Feed e;
    motion::report(e, b, sizeof(b), 1000);
    check("report without any", strstr(b, "yaw rate 624 not seen") && strstr(b, "front wheels CA1 not seen"));
    for (int i = 0; i < 1000; ++i) motion::take(e, 0x624, 1, 2, yaw, 2, 5000000000LL + i * 5);
    motion::text(e, b, sizeof(b), 5000000000LL + 4995);
    int lines = 0;
    for (const char* p = b; (p = strchr(p, '\n')) != 0; ++p) ++lines;
    check("200 a second: at most one every 40 ms", lines >= 36 && lines <= 39);
    printf("%d checks, %d failed\n", g_n, g_fail);
    return g_fail != 0;
}
