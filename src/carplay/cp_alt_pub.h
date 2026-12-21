/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu. GNU GPL version 3 with the additional permission in NOTICE.md (GPLv3 parts). */
/* cp_alt_pub.h: when the AltScreen's card readings (cp_alt_card.h) go into nav.state (cp_alt.c). Pure: host-tested
 * (test_alt_card_host.c).
 *
 *   - a reading counts once it has stood ALT_SETTLE_MS: while a card slides in or out the iPhone sends a picture every
 *     33 ms, each a different part of it (half a street, a distance without its icon: W1, 2026-12-19, 105 such readings
 *     of one or two pictures); a still card sends nothing more, so the time decides, not a next picture
 *   - the iPhone's own route guidance (Apple Maps, Google Maps: cp_iap2.c, iap2_nav_active) wins (owner 2026-12-19):
 *     nothing is written while it guides, and the card again as soon as it stops
 *   - no card (an empty AltScreen: the navigation ended) is written as status=0, but only over our own card: another
 *     source's nav.state is left alone
 *   - Waze computing its route ("Rerouting", then "Proceed to route": AC_WAITING, between the old route's card and the
 *     new one's, owner 2026-12-19) changes nothing: the card shown stays, kept fresh, for as long as Waze shows it
 *   - nbt_cluster shows the guidance only while nav.state is younger than 15 s: a card that stands is written again every
 *     ALT_KEEP_MS (as cp_iap2.c does) */
#ifndef CP_ALT_PUB_H
#define CP_ALT_PUB_H
#include <string.h>
#include "cp_alt_card.h"

#define ALT_SETTLE_MS 300
#define ALT_KEEP_MS 5000

struct alt_pub {
    struct ac_result pend, shown;   /* the newest reading; the one in nav.state */
    long long pend_at, written_at;
    int have_pend, have_shown;
    int ours;                       /* nav.state holds our card (status=1) */
    int other;                      /* the iPhone's own guidance was in nav.state at the last tick */
};

static int alt_same(const struct ac_result* a, const struct ac_result* b)
{
    return a->status == b->status && a->type == b->type && a->angle == b->angle && a->has_angle == b->has_angle &&
           a->unit == b->unit && a->exit_no == b->exit_no && a->type2 == b->type2 && a->dist_m == b->dist_m &&
           !strcmp(a->dist_text, b->dist_text) && !strcmp(a->road, b->road) && !strcmp(a->lanes, b->lanes);
}

/* a changed picture's reading (status 0: no card) */
static void alt_pub_reading(struct alt_pub* p, const struct ac_result* r, long long now)
{
    if (p->have_pend && alt_same(&p->pend, r))
        return;
    p->pend = *r;
    p->pend_at = now;
    p->have_pend = 1;
}

/* now: 1 if p->shown is to be written into nav.state (then p->written_at is set and p->ours follows its status) */
static int alt_pub_tick(struct alt_pub* p, long long now, int other_active)
{
    const int was_other = p->other;
    p->other = other_active;
    if (other_active) {
        p->ours = 0;   /* its nav.state replaced ours */
        return 0;
    }
    int write = 0;
    const int waiting = p->have_pend && p->pend.status == AC_WAITING;   /* the card shown stays */
    if (!waiting && p->have_pend && now - p->pend_at >= ALT_SETTLE_MS && (!p->have_shown || !alt_same(&p->pend, &p->shown))) {
        p->shown = p->pend;
        p->have_shown = 1;
        write = p->shown.status || p->ours;   /* no card: only over ours */
    } else if (p->have_shown && p->shown.status == 1 && (was_other || (p->ours && now - p->written_at >= ALT_KEEP_MS)))
        write = 1;   /* back after the iPhone's guidance, or kept fresh */
    if (write) {
        p->written_at = now;
        p->ours = p->shown.status != 0;
    }
    return write;
}

/* the stream ended or the reader was turned off: 1 if our card is to be cleared (status=0) */
static int alt_pub_end(struct alt_pub* p)
{
    const int clear = p->ours;
    memset(p, 0, sizeof(*p));
    return clear;
}

#endif
