/* aa_nav_hold.h: when Android Auto's next manoeuvre goes into nav.state (aa_video_capture.cpp).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 * The phone sends the manoeuvre and its distance in two messages. Written at once, a new manoeuvre stood for a moment
 * with the metres left to the one before: nbt_cluster took it as near and showed its big arrow, then went back to the
 * arrow straight on with the small symbol (F36, 6WA with a HUD, 2026-12-26). So the step shown stays until the new one's
 * distance is there, at most AA_NAV_HOLD_MS; then the new one goes out without a distance (nbt_cluster: far, no number).
 * A distance that came just before its manoeuvre (it goes up) counts as the new one's: nothing to wait for.
 * Pure: no files, no clock. Host test: test_aa_nav_hold_host.cpp.
 */
#ifndef NBT_AA_NAV_HOLD_H
#define NBT_AA_NAV_HOLD_H

enum {
    AA_NAV_HOLD_MS = 1500,
    AA_NAV_UP_M = 30        /* metres more than before: the next step's distance, not the GPS wandering */
};

struct aa_nav_hold {
    long long until;        /* waiting for the new step's distance till then; 0: not waiting */
    int turn;               /* ... and its manoeuvre is another one, not its street alone */
    int fresh;              /* the last distance went up, and no step came since */
};

/* a step came. turn: another manoeuvre than before; other: that, or another street; dist: the distance known (-1 none) */
static inline void aa_nav_hold_step(struct aa_nav_hold* h, int turn, int other, long long dist, long long now)
{
    if (other && !h->fresh && dist >= 0) {
        if (!h->until) {
            h->until = now + AA_NAV_HOLD_MS;
            h->turn = 0;
        }
        h->turn |= turn;
    }
    h->fresh = 0;
}

/* a distance came (was: the one before) */
static inline void aa_nav_hold_dist(struct aa_nav_hold* h, long long was, long long dist)
{
    h->fresh = !h->until && was >= 0 && dist > was + AA_NAV_UP_M;
    h->until = 0;
}

/* 0: wait, write nothing. 1: write. 2: write, the distance known is the old manoeuvre's: without it */
static inline int aa_nav_hold_write(struct aa_nav_hold* h, long long now)
{
    if (!h->until)
        return 1;
    if (now < h->until)
        return 0;
    h->until = 0;
    return h->turn ? 2 : 1;
}

/* the guidance ended */
static inline void aa_nav_hold_end(struct aa_nav_hold* h)
{
    h->until = 0;
    h->turn = h->fresh = 0;
}

#endif
