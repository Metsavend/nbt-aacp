// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//
// bt_user.hpp - which of iDrive's Bluetooth selections are the driver's own choice (nbt_knob's kBtUser, kept on flash).
// Car 2026-12-16 (Maintain Bluetooth off): during CarPlay nbt_knob holds the phone's selection at 00; 210 s later iDrive
// sent a 00 for it (why is not known), that was kept as the driver's choice, and when the iPhone came back after the
// session every round said "the driver's selection 00: nothing to connect", for good, over restarts too. So the
// selection that nbt_knob itself holds is no choice. The 00s kept before that cannot be told from a real one: a real
// one is written with "own" from now on, a 00 without it counts as none.
// Pure, host-tested (test_bt_user_host.cpp).
#pragma once
#include <stdio.h>
#include <string.h>

namespace btuser {

// sel: what iDrive sent; held: nbt_knob has (or left) this phone at heldSel; otherPhone: not the phone kept so far.
// Another phone's selection, ticked or not, is no choice for the CarPlay phone (owner 2026-12-21: a friend's phone
// connected in iDrive would have become it); a new CarPlay phone becomes it at its first session (btUserSelFor)
inline bool isChoice(unsigned sel, bool held, unsigned heldSel, bool otherPhone) {
    if (held && sel == heldSel) return false;
    return !otherPhone;
}
inline void format(char* out, size_t n, unsigned sel) { snprintf(out, n, "%02x%s", sel, sel ? "" : " own"); }
// the text after the address; selOn: for a 00 that may have been ours
inline bool parse(const char* t, unsigned selOn, unsigned* sel) {
    unsigned v = 0;
    if (sscanf(t, " %x", &v) != 1) return false;
    *sel = v & 0x17;
    if (!*sel && !strstr(t, "own")) *sel = selOn & 0x17;
    return true;
}

}   // namespace btuser
