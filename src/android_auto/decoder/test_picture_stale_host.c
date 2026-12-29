/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu. GNU GPL version 3 with the additional permission in NOTICE.md (GPLv3 parts). */
/* Host test for nbt_picture_stale.h: time with our page off the screen does not count as "no picture", and the
 * phone goes away and back when a key frame was dropped.
 *   gcc -Wall -Wextra -o test_picture_stale_host test_picture_stale_host.c && ./test_picture_stale_host
 *
 * The two timelines are from a car's nbt_decoder log (JayJay3071/nbt-android-auto#152, 2026-12-13, times in ms since
 * boot). The window policy runs about every 20 ms; "away" is the time the page was not on the screen.
 */
#include <stdio.h>
#include "nbt_picture_stale.h"

static int g_bad, g_n;
static void check(int ok, const char* what)
{
    ++g_n;
    if (!ok) {
        ++g_bad;
        printf("FAIL %s\n", what);
    }
}

/* walks the policy's clock from `from` to `to`: away_at follows the clock while the page is away, as the policy does.
 * Returns how many ms the picture counted as stale while the page was on the screen. */
static long stale_time(long long last_picture, long long away_from, long long away_to, long long from, long long to)
{
    long long now, away_at = 0;
    long stale = 0;
    for (now = from; now <= to; now += 20) {
        const int page = !(now >= away_from && now < away_to);
        if (!page)
            away_at = now;
        else if (picture_stale(now, last_picture, away_at, 5000))
            stale += 20;
    }
    return stale;
}

/* Android Auto and the side cameras (focus_next). The page is away from `from` to `to`; the decoder gave its stream back
 * at `from`, drops what comes until the page is back and leaves DECODER_KEY at each drop. The phone sends pictures while
 * it takes itself to be on screen and a key frame only when it goes on, 150 ms later; at `asks` it goes on by itself (NAV
 * with the camera open, 0: never). Checked every 250 ms. old: the rule until 2026-12-28. Returns the ms from the page's
 * return to the first key frame the decoder gets, -1 none in 100 s; *rounds: how often the phone was sent away */
static long key_after(long from, long to, long asks, int old, int* rounds)
{
    int shown = 1, on = 1, key = 1;
    long t, key_at = 0;
    *rounds = 0;
    for (t = from; t < to + 100000; t += 10) {
        const int page = t >= to;
        if (asks && t == asks && !on) {
            on = 1;
            key_at = t + 150;
        }
        if (on && !page)
            key = 1;
        if (on && page && key_at && t >= key_at && key_at >= to)
            return t - to;
        if ((t - from) % 250 == 0) {
            int tell;
            if (old) {
                const int v = key && shown ? 0 : page;
                tell = v != shown ? v : -1;
            } else {
                tell = focus_next(page, shown, on, key);
            }
            key = 0;
            if (tell == 1 && !on)
                key_at = t + 150;
            if (tell == 0)
                ++*rounds;
            if (tell >= 0)
                shown = on = tell;
        }
    }
    return -1;
}

int main(void)
{
    /* harryberlin's log (discussion 230, 2026-12-28): side camera at 436.5 s, NAV at 450.7 s, the page at 454.9 s */
    {
        int r;
        check(key_after(436500, 454880, 450740, 1, &r) == -1, "the old rule: no key frame after NAV with the camera open");
        const long ms = key_after(436500, 454880, 450740, 0, &r);
        check(ms >= 0 && ms <= 1000, "NAV with the camera open: a key frame within 1 s of the page");
        check(key_after(436500, 454880, 454800, 0, &r) >= 0, "NAV just before the page: a key frame");
        check(key_after(436500, 454880, 454870, 0, &r) >= 0, "NAV with the page: a key frame");
        /* the usual return: no extra round */
        const long was = key_after(436500, 454880, 0, 1, &r), is = key_after(436500, 454880, 0, 0, &r);
        check(is == was && is >= 0 && r == 1, "back without NAV: as before, sent away once");
        check(key_after(436500, 436640, 0, 0, &r) >= 0, "away for 0.14 s: a key frame");
    }
    check(focus_next(1, 1, 1, 0) == -1 && focus_next(0, 0, 0, 1) == -1, "nothing changed: nothing said");
    check(focus_next(0, 0, 1, 0) == -1, "the phone on by itself, nothing dropped: left alone");
    /* back after 3.5 s: the last picture is 4.6 s old, the iPhone's key frame comes 0.95 s later. Before, the picture
     * was shown, taken away 0.44 s later as stale and shown again with the key frame: a flash of the page underneath */
    check(stale_time(332123, 333136, 336685, 332123, 337637) == 0, "back after 3.5 s: not stale until the key frame");
    /* back after 14 s: before, the window stayed hidden for the 0.28 s until the key frame */
    check(stale_time(194869, 194640, 208883, 194869, 209178) == 0, "back after 14 s: not stale until the key frame");
    /* Android Auto's phone list: one picture at 100000, then only the phone's pings, once a second until 160000 */
    {
        long long seen = 100000, gone = 0;
        unsigned written = 100000, ping = 100000;
        int waiting = 0;
        for (unsigned t = 100000; t < 170000; t += 100) {
            if (t <= 160000 && t % 1000 == 0)
                ping = t;
            if (alive_due(t, written, ping)) {
                if (waiting)
                    seen = t;   /* the decoder knows a NAL unit is whole only when the next one starts */
                waiting = 1;
                written = t;
            }
            if (!gone && picture_stale(t, seen, 0, 5000))
                gone = t;
        }
        check(gone > 160000, "a still screen while the phone pings: shown");
        check(gone && gone <= 168000, "the phone gone: hidden within 8 s");
    }
    check(alive_due(900, 0xffffff00u, 400), "the ms counter wrapped: still due");
    /* the rule's purpose stays: on the screen and the phone silent */
    check(!picture_stale(104999, 100000, 0, 5000), "on screen, 4999 ms without a picture: shown");
    check(picture_stale(105000, 100000, 0, 5000), "on screen, 5000 ms without a picture: hidden");
    /* back, and then the phone stays silent: hidden 5 s after the return, not never */
    check(!picture_stale(213000, 194869, 208883, 5000), "back and silent for 4.1 s: shown");
    check(picture_stale(213883, 194869, 208883, 5000), "back and silent for 5 s: hidden");
    /* a picture after the return counts from the picture */
    check(!picture_stale(214000, 209178, 208883, 5000) && picture_stale(214178, 209178, 208883, 5000),
          "a picture after the return: 5 s from that picture");
    /* decoder.stale 0 = the rule is off */
    check(!picture_stale(999999, 1, 0, 0), "stale time 0: never stale");
    printf("%d of %d checks failed\n", g_bad, g_n);
    return g_bad != 0;
}
