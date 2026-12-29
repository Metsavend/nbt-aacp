/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu. GNU GPL version 3 with the additional permission in NOTICE.md (GPLv3 parts). */
/* cp_alt_pub.h: when the AltScreen's card readings (cp_alt_card.h) go into nav.state (cp_alt.c). Pure: host-tested
 * (test_alt_card_host.c).
 *
 *   - a reading counts once it has stood ALT_SETTLE_MS: while a card slides in or out the iPhone sends a picture every
 *     33 ms, each a different part of it (half a street, a distance without its icon: W1, 2026-12-19, 105 such readings
 *     of one or two pictures); a still card sends nothing more, so the time decides, not a next picture
 *   - at each turn Waze shows the next distance under the old icon first, for 0.4 to 1.3 s (the F10, 2026-12-23, 50 turns:
 *     the cluster went back to the far view of the roundabout just taken): the card shown with more metres counts after
 *     ALT_DOUBT_MS, and so does an icon the reader does not know, mostly one half slid in
 *   - the iPhone's own route guidance (Apple Maps, Google Maps: cp_iap2.c, iap2_nav_active) wins (owner 2026-12-19):
 *     nothing is written while it guides, and the card again as soon as it stops, but only one with an icon the reader
 *     knows: the iPhone draws a card for those apps too, not in Waze's icons, and their guidance stops for up to 2 s at
 *     each new route (logs of 2026-12-22 and 2026-12-27: 21 such cards taken, none with an icon known). Taken for
 *     Waze's it cost the arrow and let the speed sign in (discussion 445, Yandex)
 *   - no card (an empty AltScreen: the navigation ended) is written as status=0, but only over our own card: another
 *     source's nav.state is left alone
 *   - Waze computing its route ("Rerouting", then "Proceed to route": AC_WAITING, between the old route's card and the
 *     new one's, owner 2026-12-19) changes nothing: the card shown stays, kept fresh, for as long as Waze shows it
 *   - anything else without a card (AC_OTHER: those words in the phone's language, a card half slid in) keeps it for
 *     ALT_OTHER_MS (the F10's phone, 2026-12-22: the cluster was empty for 4 to 6 s at each new route)
 *   - nbt_cluster shows the guidance only while nav.state is younger than 15 s: a card that stands is written again every
 *     ALT_KEEP_MS (as cp_iap2.c does)
 *   - a roundabout with its exit's number looks the same whichever way round it is driven (cp_alt_card.h: 34 without an
 *     angle), one without a number does not: once one of those was shown clockwise (32), the numbered ones are clockwise
 *     too, until one is shown the other way round (ghreyy59, pull request 397; discussion 327: both numbered ones of a
 *     drive in left-hand traffic came after one without) */
#ifndef CP_ALT_PUB_H
#define CP_ALT_PUB_H
#include <string.h>
#include "cp_alt_card.h"

#define ALT_SETTLE_MS 300
#define ALT_DIST_MS 100     /* only the distance changed: at 130 km/h Waze's 10 m are 277 ms, no reading would stand 300 */
#define ALT_DOUBT_MS 1500   /* more metres than before on the card shown, or an icon not known */
#define ALT_CLEAR_MS 1000   /* nothing shown: a gap between two cards is shorter; the cluster takes 0.6 s to draw again */
#define ALT_OTHER_MS 8000   /* no card, but something Waze shows (AC_OTHER): the last card stays this long */
#define ALT_KEEP_MS 5000

struct alt_pub {
    struct ac_result pend, shown;   /* the newest reading; the one in nav.state */
    long long pend_at, written_at;
    int have_pend, have_shown;
    int ours;                       /* nav.state holds our card (status=1) */
    int other;                      /* the iPhone's own guidance was the last in nav.state: no Waze card known since */
    int clockwise;                  /* the last roundabout shown that tells was driven clockwise: left-hand traffic */
};

static int alt_same(const struct ac_result* a, const struct ac_result* b)
{
    return a->status == b->status && a->type == b->type && a->angle == b->angle && a->has_angle == b->has_angle &&
           a->unit == b->unit && a->exit_no == b->exit_no && a->type2 == b->type2 && a->dist_m == b->dist_m &&
           !strcmp(a->dist_text, b->dist_text) && !strcmp(a->road, b->road) && !strcmp(a->lanes, b->lanes);
}

/* a changed picture's reading (status 0: no card) */
static void alt_pub_reading(struct alt_pub* p, const struct ac_result* reading, long long now)
{
    struct ac_result turned = *reading;
    const struct ac_result* r = &turned;
    if (p->clockwise && turned.type == 34 && !turned.has_angle)
        turned.type = 32;
    if (p->clockwise && turned.type2 == 34)
        turned.type2 = 32;
    struct ac_result far = *r;   /* the reading with the distance of the one before */
    far.dist_m = p->pend.dist_m;
    far.unit = p->pend.unit;
    strcpy(far.dist_text, p->pend.dist_text);
    if (p->have_pend && alt_same(&p->pend, r))
        return;
    if (!p->have_pend || !alt_same(&p->pend, &far))
        p->pend_at = now + (r->type == AC_UNKNOWN ? ALT_DOUBT_MS - ALT_SETTLE_MS : 0);
    else if (r->dist_m > p->pend.dist_m && r->type == p->shown.type && !strcmp(r->road, p->shown.road))
        p->pend_at = now + ALT_DOUBT_MS - ALT_SETTLE_MS;
    else if (p->pend_at < now - (ALT_SETTLE_MS - ALT_DIST_MS))
        p->pend_at = now - (ALT_SETTLE_MS - ALT_DIST_MS);
    p->pend = *r;
    p->have_pend = 1;
}

/* now: 1 if p->shown is to be written into nav.state (then p->written_at is set and p->ours follows its status) */
static int alt_pub_tick(struct alt_pub* p, long long now, int other_active)
{
    if (other_active) {
        p->other = 1;
        p->ours = 0;   /* its nav.state replaced ours */
        return 0;
    }
    if (p->other) {
        if (!p->have_pend || p->pend.status != 1 || p->pend.type == AC_UNKNOWN || now - p->pend_at < ALT_SETTLE_MS)
            return 0;
        p->other = 0;
        p->have_shown = 0;   /* written also when it is the card from before */
    }
    int write = 0;
    if (p->have_pend && p->pend.status == AC_OTHER && now - p->pend_at >= ALT_OTHER_MS)
        p->pend.status = 0;
    const int waiting = p->have_pend && p->pend.status > 1;   /* the card shown stays */
    if (!waiting && p->have_pend && now - p->pend_at >= (p->pend.status ? ALT_SETTLE_MS : ALT_CLEAR_MS) &&
        (!p->have_shown || !alt_same(&p->pend, &p->shown))) {
        p->shown = p->pend;
        p->have_shown = 1;
        if (p->shown.status == 1 && p->shown.has_angle && (p->shown.type == 32 || p->shown.type == 34))
            p->clockwise = p->shown.type == 32;
        write = p->shown.status || p->ours;   /* no card: only over ours */
    } else if (p->have_shown && p->shown.status == 1 && p->ours && now - p->written_at >= ALT_KEEP_MS)
        write = 1;   /* kept fresh */
    if (write) {
        p->written_at = now;
        p->ours = p->shown.status != 0;
    }
    return write;
}

/* the stream ended or the reader was turned off: 1 if our card is to be cleared (status=0). The side of the road stays
 * known: a phone that connects again is still in the same country */
static int alt_pub_end(struct alt_pub* p)
{
    const int clear = p->ours, clockwise = p->clockwise;
    memset(p, 0, sizeof(*p));
    p->clockwise = clockwise;
    return clear;
}

#endif
