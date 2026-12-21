// Host test of bt_user.hpp: the driver's Bluetooth choice, not nbt_knob's own.
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//   g++ -Wall -Wextra -Isrc/android_auto/knob src/android_auto/knob/test_bt_user_host.cpp -o /tmp/tbu && /tmp/tbu
#include "bt_user.hpp"

static int g_fail = 0, g_n = 0;
static void check(const char* what, bool ok) { ++g_n; if (!ok) { ++g_fail; printf("FAIL %s\n", what); } }
static int parsed(const char* t) { unsigned s = 99; return btuser::parse(t, 0x03, &s) ? (int)s : -1; }

int main() {
    using btuser::isChoice;
    check("car 2026-12-16: 00 while CarPlay holds it at 00", !isChoice(0x00, true, 0x00, false));
    check("ticked during CarPlay: a choice", isChoice(0x03, true, 0x00, false));
    check("unticked without CarPlay: a choice", isChoice(0x00, false, 0x00, false));
    check("Maintain Bluetooth: its 01 is no choice, a 00 is", !isChoice(0x01, true, 0x01, false) && isChoice(0x00, true, 0x01, false));
    check("another phone, unticked or ticked (a friend's, 2026-12-21): no choice, the CarPlay phone stays",
          !isChoice(0x00, false, 0x00, true) && !isChoice(0x03, false, 0x00, true));
    check("a 00 kept by an older version: telephone and audio", parsed(" 00\n") == 3);
    check("others as they are", parsed(" 02\n") == 2 && parsed(" 03\n") == 3 && parsed(" 11\n") == 0x11);
    check("nothing readable", parsed("") == -1);
    char t[16];
    btuser::format(t, sizeof(t), 0);
    check("a real 00 stays 00", parsed(t) == 0);
    btuser::format(t, sizeof(t), 3);
    check("written as before", !strcmp(t, "03") && parsed(t) == 3);
    printf("%d checks, %d failed\n", g_n, g_fail);
    return g_fail != 0;
}
