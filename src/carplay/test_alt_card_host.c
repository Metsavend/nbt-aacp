/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu. GNU GPL version 3 with the additional permission in NOTICE.md (GPLv3 parts). */
/* Host test of cp_alt_card.h, the AltScreen's turn card reader.
 *
 * Without arguments: cards drawn from the reader's own templates (cp_alt_tpl.h) where the iPhone draws them at 1280 x 200
 * (icon at x 36, distance at x 106, street at x 27, the bar from row 134 with lanes in the middle and the next turn at
 * the right), and pictures that are no card.
 * cp_alt_pub.h: when readings go into nav.state (settling, the iPhone's own guidance first, kept fresh, cleared).
 * With a recording (1280 x 200 luma frames, ffmpeg -pix_fmt gray) and its reviewed readings (frame, then the fields
 * as local/alt/tools/run.c prints them): every listed frame read again and compared. Recordings stay in local/.
 *
 *   gcc -std=gnu99 -O2 -Wall -Wextra -Isrc/carplay src/carplay/test_alt_card_host.c -o test_alt_card && ./test_alt_card
 *   ./test_alt_card local/alt/W1.y local/alt/expected.tsv
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cp_alt_card.h"
#include "cp_alt_pub.h"

static int g_n, g_bad;
static void check(const char* what, int ok)
{
    ++g_n;
    if (!ok) {
        ++g_bad;
        printf("FAIL %s\n", what);
    }
}

static uint8_t g_y[AC_W * AC_H];

static void blank(int bar)
{
    memset(g_y, 37, sizeof(g_y));
    if (bar)
        memset(g_y + 134 * AC_W, 69, (AC_H - 134) * AC_W);
}

static const struct act* find(int kind, const char* label)
{
    for (int i = 0; i < AC_NTPL; ++i)
        if (ac_tpl[i].kind == kind && !strcmp(ac_tpl[i].label, label) && !ac_tpl[i].src)
            return &ac_tpl[i];
    for (int i = 0; i < AC_NTPL; ++i)
        if (ac_tpl[i].kind == kind && !strcmp(ac_tpl[i].label, label))
            return &ac_tpl[i];
    return 0;
}

/* template t with its top left at x, y, its strongest ink at level */
static void draw(const struct act* t, int x, int y, int level)
{
    for (int yy = 0; yy < t->h; ++yy)
        for (int xx = 0; xx < t->w; ++xx) {
            const int a = t->a[yy * t->w + xx];
            uint8_t* p = &g_y[(y + yy) * AC_W + x + xx];
            const int v = *p + (level - *p) * a / 255;
            if (a)
                *p = (uint8_t)v;
        }
}

/* text of one kind on a baseline from x: letters 2 px apart, a space 10 px; descenders 5 under the line, a comma 7 */
static int text(int kind, const char* s, int x, int base, int level)
{
    char one[2] = {0, 0};
    for (; *s; ++s) {
        if (*s == ' ') {
            x += 10;
            continue;
        }
        if (*s == '.' && kind == ACT_STREET) {   /* a point: a dot of 4 x 5 on the line, as the iPhone's */
            for (int yy = base - 4; yy <= base; ++yy)
                for (int xx = x; xx < x + 4; ++xx)
                    g_y[yy * AC_W + xx] = (uint8_t)level;
            x += 6;
            continue;
        }
        one[0] = *s;
        const struct act* t = find(kind, *s == 'l' && kind == ACT_STREET ? "STEM" : one);   /* l: the tall stem */
        if (t && *s == 'l')
            for (int i = 0; i < AC_NTPL; ++i)
                if (ac_tpl[i].kind == ACT_STREET && !strcmp(ac_tpl[i].label, "STEM") && ac_tpl[i].h >= 21)
                    t = &ac_tpl[i];
        if (!t) {
            printf("no template %s\n", one);
            continue;
        }
        const int bottom = *s == ',' ? base + 7 : strchr("gjpqy", *s) ? base + 5 : base;
        draw(t, x, bottom - t->h + 1, level);
        x += t->w + 2;
    }
    return x;
}

static void test_drawn(void)
{
    struct ac_result r;
    char what[400];

    blank(0);
    check("an empty AltScreen: no card", !ac_read(g_y, AC_W, &r) && !r.status);

    blank(0);   /* the card without a bar: icon, distance, street under both */
    draw(find(ACT_ICON, "T8"), 36, 54, 255);
    text(ACT_DIST, "380", 106, 92, 255);
    text(ACT_DIST, "m", 185, 92, 255);
    text(ACT_STREET, "Bd. Theodor Pallady", 27, 149, 202);
    check("a right turn: read", ac_read(g_y, AC_W, &r) == 1 && r.status == 1);
    snprintf(what, sizeof(what), "a right turn: type %d dist %s unit %d road '%s'", r.type, r.dist_text, r.unit, r.road);
    check(what, r.type == 8 && !strcmp(r.dist_text, "380") && r.unit == 1 && r.dist_m == 380 &&
                    !strcmp(r.road, "Bd. Theodor Pallady") && r.type2 == -1 && !r.lanes[0]);

    blank(1);   /* with the bar: lanes (the first to take, white) and the next turn */
    draw(find(ACT_ICON, "U11"), 36, 21, 255);
    text(ACT_DIST, "3,4", 106, 59, 255);
    text(ACT_DIST, "km", 175, 59, 255);
    text(ACT_STREET, "Calea Floreasca", 27, 116, 202);
    draw(find(ACT_LANE, "L8"), 547, 153, 255);
    draw(find(ACT_LANE, "L1"), 634, 150, 170);
    draw(find(ACT_LANE, "L1"), 714, 150, 170);
    draw(find(ACT_NEXT, "T7"), 1221, 147, 255);
    check("a U-turn with lanes: read", ac_read(g_y, AC_W, &r) == 1);
    snprintf(what, sizeof(what), "a U-turn with lanes: type %d dist %s %ld m unit %d road '%s' lanes %s next %d", r.type,
             r.dist_text, r.dist_m, r.unit, r.road, r.lanes, r.type2);
    check(what, r.type == 11 && !strcmp(r.dist_text, "3,4") && r.dist_m == 3400 && r.unit == 3 &&
                    !strcmp(r.road, "Calea Floreasca") && !strcmp(r.lanes, "8h,1o,1o") && r.type2 == 7);

    blank(0);   /* a roundabout without a number, its street missing */
    draw(find(ACT_ICON, "R180"), 41, 38, 255);
    text(ACT_DIST, "130", 86, 61, 255);
    text(ACT_DIST, "m", 158, 61, 255);
    check("a roundabout straight on", ac_read(g_y, AC_W, &r) == 1 && r.type == 34 && r.angle == 180 && !r.road[0]);

    blank(0);   /* an icon none of ours (a cross): the card still read, its type AC_UNKNOWN (owner 2026-12-19: Waze's
                 * destination flag sent nothing to the cluster) */
    for (int yy = 40; yy < 96; ++yy)
        for (int xx = 36; xx < 92; ++xx)
            if ((xx >= 57 && xx < 71) || (yy >= 61 && yy < 75))
                g_y[yy * AC_W + xx] = 255;
    text(ACT_DIST, "3,6", 106, 92, 255);
    text(ACT_DIST, "km", 175, 92, 255);
    text(ACT_STREET, "DC36", 27, 149, 202);
    check("an icon not known: read", ac_read(g_y, AC_W, &r) == 1 && r.status == 1);
    snprintf(what, sizeof(what), "an icon not known: type %d dist %s %ld m road '%s'", r.type, r.dist_text, r.dist_m, r.road);
    check(what, r.type == AC_UNKNOWN && !r.has_angle && !r.exit_no && r.dist_m == 3600 && !strcmp(r.road, "DC36"));

    blank(0);   /* Waze computing its route (W1, 2026-12-19): no card, the route coming (the last card stays) */
    text(ACT_STREET, "Proceed to route", 521, 111, 255);
    check("Proceed to route: no card, waiting for the route", !ac_read(g_y, AC_W, &r) && r.status == AC_WAITING);
    blank(0);
    {   /* the distance's font, as Waze's (its R, n and g only as the street's; no i of either: read without it) */
        int x = text(ACT_STREET, "R", 149, 83, 255);
        x = text(ACT_DIST, "erout", x, 83, 255);
        text(ACT_STREET, "ng", x + 6, 83, 255);
    }
    check("Rerouting: no card, waiting for the route", !ac_read(g_y, AC_W, &r) && r.status == AC_WAITING);
    blank(0);   /* other white text without a distance: no card, nothing kept */
    text(ACT_STREET, "Head north", 521, 111, 255);
    check("other text without a distance: no card", !ac_read(g_y, AC_W, &r) && !r.status);

    blank(0);   /* digits without a unit: no card */
    draw(find(ACT_ICON, "T7"), 36, 54, 255);
    text(ACT_DIST, "380", 106, 92, 255);
    check("a distance without its unit: no card", !ac_read(g_y, AC_W, &r));

    blank(0);   /* noise everywhere (a map, a picture): no card, and no crash */
    srand(7);
    for (int i = 0; i < AC_W * AC_H; ++i)
        g_y[i] = (uint8_t)(rand() & 255);
    check("noise: no card", !ac_read(g_y, AC_W, &r));
}

/* a recording and its reviewed readings: frame, status, type, angle, exit, dist_text, unit, type2, lanes, road */
static void test_recording(const char* frames, const char* expected)
{
    FILE* f = fopen(frames, "rb");
    FILE* e = fopen(expected, "r");
    char line[512];
    int n = 0, bad = 0;
    if (!f || !e) {
        printf("FAIL cannot open %s or %s\n", frames, expected);
        ++g_bad;
        return;
    }
    while (fgets(line, sizeof(line), e)) {
        char got[512], what[1100];
        struct ac_result r;
        const long frame = atol(line);
        line[strcspn(line, "\r\n")] = 0;
        if (fseek(f, frame * (long)sizeof(g_y), SEEK_SET) || fread(g_y, 1, sizeof(g_y), f) != sizeof(g_y))
            break;
        ac_read(g_y, AC_W, &r);
        snprintf(got, sizeof(got), "%ld\t%d\t%d\t%d\t%d\t%s\t%d\t%d\t%s\t%s", frame, r.status, r.type, r.angle, r.exit_no,
                 r.dist_text, r.unit, r.type2, r.lanes, r.road);
        ++n;
        if (strcmp(got, line)) {
            ++bad;
            snprintf(what, sizeof(what), "frame %ld: read  %s\n      expected %s", frame, got, line);
            check(what, 0);
        }
    }
    printf("%s: %d frames, %d differ\n", frames, n, bad);
    check("the recording's frames all read", n > 0);
    fclose(f);
    fclose(e);
}

static struct ac_result card(int type, const char* dist, const char* road)
{
    struct ac_result r;
    memset(&r, 0, sizeof(r));
    r.status = 1;
    r.type = type;
    r.unit = 1;
    r.type2 = -1;
    strcpy(r.dist_text, dist);
    r.dist_m = atol(dist);
    strcpy(r.road, road);
    return r;
}

static void test_publish(void)
{
    struct alt_pub p;
    struct ac_result none, a = card(8, "380", "Str. Fetesti"), b = card(8, "370", "Str. Fetesti"),
                           half = card(8, "370", "Str. Fe");
    memset(&p, 0, sizeof(p));
    memset(&none, 0, sizeof(none));
    none.type2 = -1;
    check("publish: nothing before a reading", !alt_pub_tick(&p, 0, 0));
    alt_pub_reading(&p, &a, 1000);
    check("publish: not before 300 ms", !alt_pub_tick(&p, 1200, 0));
    check("publish: after 300 ms", alt_pub_tick(&p, 1300, 0) && alt_same(&p.shown, &a) && p.ours);
    check("publish: not again", !alt_pub_tick(&p, 1400, 0));
    alt_pub_reading(&p, &half, 1500);   /* a card sliding: a picture each 33 ms, none stands */
    alt_pub_reading(&p, &b, 1533);
    check("publish: a reading that did not stand is not written", !alt_pub_tick(&p, 1700, 0) && alt_same(&p.shown, &a));
    check("publish: the one that stood", alt_pub_tick(&p, 1833, 0) && alt_same(&p.shown, &b));
    check("publish: kept fresh every 5 s", !alt_pub_tick(&p, 6000, 0) && alt_pub_tick(&p, 6833, 0));
    check("publish: the iPhone's own guidance first", !alt_pub_tick(&p, 7000, 1) && !p.ours);
    alt_pub_reading(&p, &a, 7100);
    check("publish: nothing while it guides", !alt_pub_tick(&p, 8000, 1) && !alt_pub_tick(&p, 20000, 1));
    check("publish: ours again when it stops", alt_pub_tick(&p, 20100, 0) && alt_same(&p.shown, &a) && p.ours);
    alt_pub_reading(&p, &none, 21000);
    check("publish: no card clears ours", alt_pub_tick(&p, 21300, 0) && !p.shown.status && !p.ours);
    check("publish: and is not written again", !alt_pub_tick(&p, 30000, 0));
    check("publish: the end clears nothing of others", !alt_pub_end(&p));

    memset(&p, 0, sizeof(p));   /* Waze computing its route: the card shown stays, kept fresh, as long as it lasts */
    struct ac_result wait = none;
    wait.status = AC_WAITING;
    alt_pub_reading(&p, &a, 0);
    check("rerouting: a card", alt_pub_tick(&p, 300, 0));
    alt_pub_reading(&p, &wait, 1000);
    check("rerouting: the card stays", !alt_pub_tick(&p, 1300, 0) && alt_same(&p.shown, &a) && p.ours);
    check("rerouting: kept fresh", alt_pub_tick(&p, 5300, 0) && alt_same(&p.shown, &a) && alt_pub_tick(&p, 10300, 0));
    alt_pub_reading(&p, &b, 30000);
    check("rerouting: the new route's card", alt_pub_tick(&p, 30300, 0) && alt_same(&p.shown, &b));
    alt_pub_reading(&p, &wait, 31000);
    alt_pub_reading(&p, &none, 32000);
    check("rerouting, then the end: cleared", alt_pub_tick(&p, 32300, 0) && !p.shown.status && !p.ours);
    memset(&p, 0, sizeof(p));
    alt_pub_reading(&p, &wait, 0);
    check("rerouting with no card shown: nothing written", !alt_pub_tick(&p, 500, 0) && !alt_pub_tick(&p, 9000, 0));

    memset(&p, 0, sizeof(p));   /* no card first: another source's nav.state is not touched */
    alt_pub_reading(&p, &none, 0);
    check("publish: no card at first writes nothing", !alt_pub_tick(&p, 500, 0));
    alt_pub_reading(&p, &a, 600);
    check("publish: then a card", alt_pub_tick(&p, 900, 0));
    check("publish: the end clears ours", alt_pub_end(&p));
}

int main(int argc, char** argv)
{
    test_drawn();
    test_publish();
    if (argc >= 3)
        test_recording(argv[1], argv[2]);
    printf("%d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
