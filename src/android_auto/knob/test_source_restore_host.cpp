// Host test of source_restore.hpp: "Restore audio source" asks again while 100E answers 42 (not available).
//   - mmsa-tech's timeline (discussion 64): ask at 1272.710, 42 at 1272.735, the phone's Bluetooth back at 1274.9:
//     a second ask after 2 s, which is answered done, then nothing more;
//   - 42 every time: asks stop 20 s after the first; another error code, a done, the driver's own source or a new
//     session: no more asks.
//   g++ -Wall -Wextra -Isrc/android_auto/knob src/android_auto/knob/test_source_restore_host.cpp -o /tmp/tsr && /tmp/tsr
#include "source_restore.hpp"
#include <stdio.h>

static int g_fail = 0, g_n = 0;
static void check(const char* what, bool ok) { ++g_n; if (!ok) { ++g_fail; printf("FAIL %s\n", what); } }

// asks made from `t0` to `t1` (polled every 500 ms, as restoreSourceIfNeeded), each answered `ms` later with done
// once `readyAt` has passed, else with `code`; ours goes false at `leaveAt`
static int run(long long t0, long long t1, long long readyAt, int code, long long leaveAt = 1LL << 60, long long* last = 0) {
    srest::Restore r = { -1, 0, 0 };
    srest::start(r, 0xC7, t0);
    int asks = 1;
    long long at = t0;
    srest::answer(r, at + 25 >= readyAt, code, at + 25);
    for (long long t = t0 + 500; t <= t1; t += 500)
        if (srest::again(r, t, t < leaveAt)) {
            ++asks; at = t;
            srest::answer(r, at + 25 >= readyAt, code, at + 25);
        }
    if (last) *last = at;
    return asks;
}

int main() {
    long long last = 0;
    check("D64: asked again once, after the phone's Bluetooth came back", run(1272710, 1300000, 1274900, 0x42) == 2);
    check("ready at once: one ask", run(1272710, 1300000, 0, 0x42) == 1);
    const int asks = run(1272710, 1400000, 1LL << 60, 0x42, 1LL << 60, &last);
    check("42 every time: asks stop within 20 s", asks > 2 && last <= 1272710 + 20000);
    check("another error code: no second ask", run(1272710, 1300000, 1LL << 60, 0x06) == 1);
    check("no answer code: no second ask", run(1272710, 1300000, 1LL << 60, -1) == 1);
    check("the driver chose a source (or a session came) before the retry: no second ask",
          run(1272710, 1300000, 1LL << 60, 0x42, 1273000) == 1);
    srest::Restore idle = { -1, 0, 0 };
    srest::answer(idle, false, 0x42, 0);
    check("an answer with nothing pending starts nothing", !srest::again(idle, 5000, true) && idle.to == -1);
    printf("%d of %d checks failed\n", g_fail, g_n);
    return g_fail ? 1 : 0;
}
