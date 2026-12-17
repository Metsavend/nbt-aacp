// source_restore.hpp - "Restore audio source": ask again while the source master answers "not available".
//
// mmsa-tech's F25 X3 (valinet/nbt-aacp discussion 64, 2026-12-14, .48): CarPlay ended at 1266.2, the restore to the
// iPhone's Bluetooth audio (C7) went out 5 s later (1272.710) and 100E answered ErrorAck 42, not available (1272.735);
// the phone's Bluetooth was back at 1274.9. Asked once, the source stayed on CarPlay's. Now a 42 asks again 2 s later,
// while the session stays over and our source still plays, until 20 s after the first ask.
#pragma once

namespace srest {

const long long kAgainMs = 2000, kForMs = 20000;
struct Restore { int to; long long until, next; };   // to -1: nothing pending

inline void start(Restore& r, int source, long long now) { r.to = source; r.until = now + kForMs; r.next = 0; }

// 100E's answer to a build while a restore is pending: done, or ErrorAck with its code (-1 none)
inline void answer(Restore& r, bool done, int code, long long now) {
    if (r.to < 0) return;
    if (!done && code == 0x42 && now + kAgainMs <= r.until) r.next = now + kAgainMs;
    else r.to = -1;
}

// whether to ask again now; ours: the session is still over and our source still plays
inline bool again(Restore& r, long long now, bool ours) {
    if (r.to < 0 || !r.next || now < r.next) return false;
    r.next = 0;
    if (!ours) { r.to = -1; return false; }
    return true;
}

}
