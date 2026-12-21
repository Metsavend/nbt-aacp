/* nbt_screen_nav.h: the turn card of a navigation app that gives the iPhone no route guidance for the car (Waze),
 * read off the CarPlay picture for nbt_cluster (2026-12-14; Advanced: "Show Waze arrows from the CarPlay picture").
 * Car 2026-12-14: 29 real iOS pictures read right, full screen and the Dashboard card.
 *
 * The picture's luma only. The card is looked for in two regions, the top left (the app full screen) and the top
 * right (CarPlay's Dashboard), each against its two most common grey levels as the card's colour; ink is what differs
 * from that by more than SN_INK. On the card:
 *   the distance  a row of digits (and a point) matched against nbt_screen_nav_digits.h, then the unit from its
 *                 letters' shapes (m, km, mi, ft, yd)
 *   the turn      the biggest shape left of the distance, where Waze has it (above it: Waze's map buttons, read as
 *                 a roundabout on the car 2026-12-14). Its bright part (80 % of its strongest contrast:
 *                 the grey roads not to take are left out). A hole as big as a ring: a roundabout, the exit where the
 *                 bright part reaches farthest from the ring's centre (not straight down: the way in). Several holes
 *                 (a flag) or a solid shape: arrival. Else an arrow: from the narrowest bright run at its bottom (the
 *                 way in) along the bright part to the farthest point, the tip; the tip's direction is the turn.
 * Results as nav.state: Android Auto's maneuver numbers (cp_iap2.c nav_type()), the roundabout's exit angle as
 * Android Auto's (90 right, 180 straight on, 270 left), unit 1 m, 3 km, 5 mi, 6 ft, 7 yd. */
#ifndef NBT_SCREEN_NAV_H
#define NBT_SCREEN_NAV_H
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "nbt_screen_nav_digits.h"

struct sn_result {
    int type, angle, has_angle, unit;
    long dist_m;
    char dist_text[12];
};

/* b the same reading as a; with down also: the same turn and unit, the distance counted down by at most 100 m (180
 * km/h for two seconds). nbt_decoder counts a reading once the next one is the same with down: Waze counts down in
 * 10 m steps under 1 km, a new number about every second at 36 km/h, as often as it reads with the hardware decoder;
 * the same number twice was not seen for 21 to 34 s at a time while driving (car 2026-12-14), and the cluster kept
 * the old distance, then hid it. A new turn or unit still needs two reads. */
static int sn_same(const struct sn_result* a, const struct sn_result* b, int down)
{
    const int d = abs(a->angle - b->angle);
    return a->type == b->type && a->unit == b->unit && (d <= 20 || d >= 340) &&
           (!strcmp(a->dist_text, b->dist_text) || (down && b->dist_m < a->dist_m && a->dist_m - b->dist_m <= 100));
}

/* nbt_decoder: the least ms from one picture its reader takes to the next. It reads the speed sign alone since the
 * turn card comes from the AltScreen (cp_alt.c, 2026-12-19). With key frames (nbt_carplay asks for one every
 * SN_SIGN_KEY_MS = 2 s while Waze guides): each one (1500 < 2000), and at once (0: reader.key, the next asked for now)
 * one to confirm a new sign (ask: --hw, the last one not asked for). With readback (on unless decoder.snreadback-off, and working: nothing
 * decoded for a read): 150 ms to confirm, else 500 ms (owner 2026-12-19: the sign came late; was 250 / 1000 ms). Each
 * read there takes the whole picture with its colour, about 58 ms on the car (2026-12-16), at priority 8. */
static int sn_gap_ms(int pending, int ask, int readback)
{
    if (pending && ask)
        return 0;
    if (!readback)
        return 1500;
    return pending ? 150 : 500;
}

/* A card that stands still while the car drives on is no guidance any more (car 2026-12-15: Waze hung on the iPhone, its
 * card said 480 m for 5 minutes and the cluster with it, while the map still moved). Metres driven by the car's speed
 * since the card last changed, against what one step of its number is worth: 10 m under 1 km, 0.1 km / mi, 1 km / mi
 * without a point; three steps and at least 150 m, as the phone's position and the reading are late too. */
struct sn_hang {
    char dist_text[12];
    int type, unit, angle;
    double m;        /* driven since it changed */
    long long at;    /* the last look, 0 = none yet */
};
static double sn_hang_limit(const struct sn_result* r)
{
    const double mile = 1609.344;
    const int point = strchr(r->dist_text, '.') != 0;
    const double step = r->unit == 3 ? (point ? 100 : 1000) : r->unit == 5 ? (point ? mile / 10 : mile) : 10;
    return step * 3 > 150 ? step * 3 : 150;
}
/* one reading at now (ms), the car at kmh (< 0: not known, nothing is added): 1 = the card hangs */
static int sn_hangs(struct sn_hang* h, const struct sn_result* r, double kmh, long long now)
{
    const long long dt = now - h->at;
    if (!h->at || strcmp(h->dist_text, r->dist_text) || h->type != r->type || h->unit != r->unit ||
        (r->has_angle && abs(h->angle - r->angle) > 20 && abs(h->angle - r->angle) < 340)) {
        memcpy(h->dist_text, r->dist_text, sizeof(h->dist_text));
        h->type = r->type;
        h->unit = r->unit;
        h->angle = r->angle;
        h->m = 0;
    } else if (kmh > 0 && dt > 0)
        h->m += kmh / 3.6 * (dt < 5000 ? dt : 5000) / 1000.0;   /* a pause in the reading: at most 5 s of it */
    h->at = now;
    return h->m > sn_hang_limit(r);
}

enum { SN_GW = 8, SN_GH = 12, SN_INK = 64, SN_MAXP = 1 << 18, SN_MAXC = 2000, SN_FREE = 0xffff };
struct sn_comp {
    int x0, y0, x1, y1, edge;   /* edge: touches the region's border (the map around the card) */
};
static struct {
    const uint8_t* px;  /* the region's first pixel */
    int stride, w, h, bg, nc;
    uint16_t* lab;      /* per pixel of the region: 0 not ink, else its component + 1 */
    uint16_t* mark;     /* per pixel of the icon's box: holes, then the distance along the bright part */
    int* q;
    struct sn_comp c[SN_MAXC];
} sn;

#define SN_CON(X, Y) abs(sn.px[(Y) * sn.stride + (X)] - sn.bg)

/* the region's ink as components (8-connected); -1 when there are too many for a card */
static int sn_label(void)
{
    const int w = sn.w, h = sn.h;
    sn.nc = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            sn.lab[y * w + x] = SN_CON(x, y) > SN_INK ? SN_FREE : 0;
    for (int i = 0; i < w * h; ++i) {
        if (sn.lab[i] != SN_FREE)
            continue;
        if (sn.nc == SN_MAXC)
            return -1;
        struct sn_comp* c = &sn.c[sn.nc++];
        int n = 0;
        c->x0 = c->x1 = i % w;
        c->y0 = c->y1 = i / w;
        c->edge = 0;
        sn.lab[i] = (uint16_t)sn.nc;
        sn.q[n++] = i;
        while (n) {
            const int p = sn.q[--n], x = p % w, y = p / w;
            if (x < c->x0) c->x0 = x;
            if (x > c->x1) c->x1 = x;
            if (y < c->y0) c->y0 = y;
            if (y > c->y1) c->y1 = y;
            if (x == 0 || y == 0 || x == w - 1 || y == h - 1)
                c->edge = 1;
            for (int yy = y - 1; yy <= y + 1; ++yy)
                for (int xx = x - 1; xx <= x + 1; ++xx)
                    if (xx >= 0 && yy >= 0 && xx < w && yy < h && sn.lab[yy * w + xx] == SN_FREE) {
                        sn.lab[yy * w + xx] = (uint16_t)sn.nc;
                        sn.q[n++] = yy * w + xx;
                    }
        }
    }
    return sn.nc;
}

/* the digit component k looks like (its box in SN_GW x SN_GH cells of 3 x 3 samples, as screen_nav_digits.py), or -1 */
static int sn_digit_of(int k)
{
    const struct sn_comp* c = &sn.c[k];
    const int w = c->x1 - c->x0 + 1, h = c->y1 - c->y0 + 1, bw = w * 10 < h * 6 ? h * 6 / 10 : w,
              bx = (c->x0 + c->x1 + 1 - bw) / 2;   /* a narrow digit (1) in a box 0.6 as wide as high */
    float g[SN_GW * SN_GH], m = 0, s = 0, score[10] = {0};
    int d = 0;
    for (int cy = 0; cy < SN_GH; ++cy)
        for (int cx = 0; cx < SN_GW; ++cx) {
            int n = 0;
            for (int sy = 0; sy < 3; ++sy)
                for (int sx = 0; sx < 3; ++sx) {
                    const int x = bx + ((cx * 3 + sx) * 2 + 1) * bw / (SN_GW * 6);
                    n += x >= 0 && x < sn.w && sn.lab[(c->y0 + ((cy * 3 + sy) * 2 + 1) * h / (SN_GH * 6)) * sn.w + x] == k + 1;
                }
            m += g[cy * SN_GW + cx] = n / 9.0f;
        }
    m /= SN_GW * SN_GH;
    for (int i = 0; i < SN_GW * SN_GH; ++i) {
        g[i] -= m;
        s += g[i] * g[i];
    }
    for (int i = 0; s > 0 && i < (int)(sizeof(sn_digit) / sizeof(*sn_digit)); ++i) {
        float dot = 0, tt = 0;
        for (int j = 0; j < SN_GW * SN_GH; ++j) {
            dot += g[j] * sn_digit[i][j];
            tt += (float)(sn_digit[i][j] * sn_digit[i][j]);
        }
        const float off = fabsf(logf(1000.0f * w / h / sn_digit_aspect[i])) - 0.2f,   /* fonts differ in width */
                    sc = dot / sqrtf(s * tt) - (off > 0 ? 0.3f * off : 0);
        if (sc > score[i % 10])
            score[i % 10] = sc;
    }
    for (int i = 1; i < 10; ++i)
        if (score[i] > score[d])
            d = i;
    for (int i = 0; i < 10; ++i)   /* a match, clearly the best one */
        if (score[d] < 0.6f || (i != d && score[d] - score[i] < 0.1f))
            return -1;
    return d;
}

/* the nearest component right of x, at most gap away, reaching into the rows top..base (specks of the video's
 * compression left out); or -1 */
static int sn_next(int x, int top, int base, int gap)
{
    int best = -1;
    for (int k = 0; k < sn.nc; ++k) {
        const struct sn_comp* c = &sn.c[k];
        if (!c->edge && c->x0 > x && c->x0 <= x + gap && c->y1 >= top && c->y0 <= base &&
            ((c->x1 - c->x0) * 8 >= base - top || (c->y1 - c->y0) * 8 >= base - top) &&
            (best < 0 || c->x0 < sn.c[best].x0))
            best = k;
    }
    return best;
}

/* component k's strongest contrast */
static int sn_peak(int k)
{
    const struct sn_comp* c = &sn.c[k];
    int peak = 0;
    for (int y = c->y0; y <= c->y1; ++y)
        for (int x = c->x0; x <= c->x1; ++x)
            if (sn.lab[y * sn.w + x] == k + 1 && SN_CON(x, y) > peak)
                peak = SN_CON(x, y);
    return peak;
}

/* the unit from one or two letters: their height against the digits' (h), width and descender */
static int sn_unit(const int* l, int n, int h, int base)
{
    int tall[2], mid[2], wide[2], desc[2];
    for (int i = 0; i < n && i < 2; ++i) {
        const struct sn_comp* c = &sn.c[l[i]];
        const int lh = c->y1 - c->y0 + 1;
        tall[i] = lh * 100 >= h * 88;
        mid[i] = lh * 100 >= h * 80;
        wide[i] = (c->x1 - c->x0 + 1) * 100 / lh;   /* width / height x 100 */
        desc[i] = (c->y1 - base) * 8 > h;
    }
    if (n == 1)   /* m; f and t run together (an h is narrower) */
        return !tall[0] && wide[0] > 110 && !desc[0] ? 1 : tall[0] && wide[0] > 85 ? 6 : 0;
    if (n != 2)
        return 0;
    /* yd, km, mi, ft: for ft require narrow f/t and tall-ish t (>= 80% h) so street words like "Rd", "Ln", "Dr" fail */
    return desc[0] && tall[1] ? 7 : tall[0] && wide[1] > 110 && !tall[1] ? 3 :
           !tall[0] && wide[0] > 110 && wide[1] <= 110 ? 5 :
           tall[0] && !desc[0] && !desc[1] && mid[1] && wide[0] <= 68 && wide[1] <= 74 ? 6 : 0;
}

/* the distance starting with component k: its text, metres and unit; 0 if it is none */
static int sn_distance(int k, struct sn_result* r)
{
    const struct sn_comp* s = &sn.c[k];
    const int h = s->y1 - s->y0 + 1, top = s->y0, base = s->y1;
    int n = 0, at = k, point = 0, l[3], nl = 0, d = sn_digit_of(k), gap = h * 6 / 5;
#define SN_POINT(c) ((c)->y0 > top + h / 2 && ((c)->x1 - (c)->x0) * 20 < h * 9 && ((c)->y1 - base) * 5 < h * 2)   /* . , */
#define SN_LIKE(c) (abs((c)->y1 - (c)->y0 + 1 - h) * 8 <= h && abs((c)->y1 - base) * 10 <= h)   /* a digit's size */
    for (int j = 0; j < sn.nc && d >= 0; ++j)   /* the first digit: no point or digit not read just before it */
        if (sn.c[j].x1 < s->x0 && sn.c[j].x1 * 2 >= s->x0 * 2 - h && (SN_POINT(&sn.c[j]) || SN_LIKE(&sn.c[j])))
            d = -1;
    if (d < 0)
        return 0;
    r->dist_text[n++] = (char)('0' + d);
    for (int j; n < 7; at = j) {
        /* a point or comma tucked under the glyph before it (car 2026-12-18: the comma of "7,8 km" starts under the 7's
         * top bar, left of its right end, so the next glyph right of it was the 8, too far for one number) */
        j = -1;
        for (int i = 0; i < sn.nc && j < 0 && !point; ++i) {
            const struct sn_comp* c = &sn.c[i];
            if (i != at && !c->edge && SN_POINT(c) && c->x1 > sn.c[at].x1 && c->x0 * 2 > sn.c[at].x0 + sn.c[at].x1 &&
                c->x0 <= sn.c[at].x1 + h / 2 && c->y1 >= top && c->y0 <= base + h / 2)
                j = i;
        }
        if (j < 0 && (j = sn_next(sn.c[at].x1, top, base, h / 2)) < 0)
            break;
        const struct sn_comp* c = &sn.c[j];   /* digits close together; around the point more room */
        const int close =(c->x0 - sn.c[at].x1) * 4 <= h * (point && point == n - 1 ? 2 : 1);
        if (!point && SN_POINT(c))
            r->dist_text[point = n++] = '.';
        else if (close && SN_LIKE(c) && (d = sn_digit_of(j)) >= 0)
            r->dist_text[n++] = (char)('0' + d);
        else
            break;
    }
    if (r->dist_text[n - 1] == '.')
        return 0;
    r->dist_text[n] = 0;
    for (int j, x = sn.c[at].x1; nl < 3 && (j = sn_next(x, top, base, gap)) >= 0;) {
        if ((sn.c[j].y1 - sn.c[j].y0 + 1) * 2 < h) {
            if (nl && SN_POINT(&sn.c[j]))
                return 0;   /* trailing period / comma after letters (e.g. "77 St." address), not a distance unit */
            sn.c[j].edge = 1;   /* an i's dot, a point: not a letter, left out from now on */
            continue;
        }
        if (!nl && ((SN_LIKE(&sn.c[j]) && sn_digit_of(j) >= 0) || (sn.c[j].x0 - x) * 4 <= h))
            return 0;   /* a digit after a gap: not one distance; a glyph as close as the digits: one not read */
        l[nl++] = at = j;
        x = sn.c[j].x1;
        gap = (h + 2) / 3;   /* the unit's other letters: of the same word (handles wider kerning like "Str") */
    }
    static const float metres[8] = {0, 1, 0, 1000, 0, 1609.344f, 0.3048f, 0.9144f};
    if (!(r->unit = sn_unit(l, nl, h, base)))
        return 0;
    r->dist_m = lroundf((float)atof(r->dist_text) * metres[r->unit]);
    return 1;
}

/* 4-connected fill from seed over the pixels of the box (bx, by, w x h) below the contrast lim and still 0 in mark,
 * with v; their count, *bb their box (x0, y0, x1, y1 in the box) */
static int sn_fill(int bx, int by, int w, int h, int seed, int lim, uint16_t v, int* bb)
{
    int n = 0, count = 0;
    sn.mark[seed] = v;
    sn.q[n++] = seed;
    bb[0] = bb[2] = seed % w;
    bb[1] = bb[3] = seed / w;
    while (n) {
        const int p = sn.q[--n], x = p % w, y = p / w;
        ++count;
        if (x < bb[0]) bb[0] = x;
        if (x > bb[2]) bb[2] = x;
        if (y < bb[1]) bb[1] = y;
        if (y > bb[3]) bb[3] = y;
        static const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
        for (int i = 0; i < 4; ++i) {
            const int xx = x + dx[i], yy = y + dy[i];
            if (xx >= 0 && yy >= 0 && xx < w && yy < h && !sn.mark[yy * w + xx] && SN_CON(bx + xx, by + yy) < lim) {
                sn.mark[yy * w + xx] = v;
                sn.q[n++] = yy * w + xx;
            }
        }
    }
    return count;
}

/* the holes of the icon's box: not ink at lim and not reached from the box's border; how many are more than a speck,
 * the biggest (its box) and the second biggest. at: only the holes whose box touches this one (in the box's own
 * coordinates); 0: all */
static void sn_holes(int x0, int y0, int w, int h, int lim, const int* at, int* holes, int* most, int* second, int hole[4])
{
    const int size = w > h ? w : h;
    int bb[4];
    *holes = *most = *second = 0;
    memset(sn.mark, 0, sizeof(*sn.mark) * (size_t)(w * h));
    for (int i = 0; i < w * h; ++i)
        if ((i < w || i >= w * (h - 1) || i % w == 0 || i % w == w - 1) && !sn.mark[i] &&
            SN_CON(x0 + i % w, y0 + i / w) < lim)
            sn_fill(x0, y0, w, h, i, lim, 1, bb);
    for (int i = 0; i < w * h; ++i) {
        if (sn.mark[i] || SN_CON(x0 + i % w, y0 + i / w) >= lim)
            continue;
        const int n = sn_fill(x0, y0, w, h, i, lim, 2, bb);
        if (at && (bb[0] > at[2] || bb[2] < at[0] || bb[1] > at[3] || bb[3] < at[1]))
            continue;
        *holes += n * 50 >= size;   /* not a speck */
        if (n > *most) {
            *second = *most;
            *most = n;
            memcpy(hole, bb, sizeof(bb));
        } else if (n > *second)
            *second = n;
    }
}

/* the biggest hole is a roundabout's ring: alone, and roundish, at least 3 / 10 of the icon each way */
static int sn_ring(int most, int second, const int hole[4], int size)
{
    const int hw = hole[2] - hole[0] + 1, hh = hole[3] - hole[1] + 1;
    return most && second * 4 < most && hw * 10 >= size * 3 && hh * 10 >= size * 3 && hw * 10 <= hh * 14 && hh * 10 <= hw * 14;
}

/* the icon in the box x0..x1, y0..y1 of the region -> r's type (and angle); 0 if it is none of the known shapes. xmax:
 * the last column a roundabout's ring may reach (left of the distance, whose digits have holes too) */
static int sn_icon(int x0, int y0, int x1, int y1, int xmax, struct sn_result* r)
{
    const int w = x1 - x0 + 1, h = y1 - y0 + 1, size = w > h ? w : h;
    int peak = 0, bright = 0, hole[4] = {0}, most = 0, second = 0, holes = 0;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            if (SN_CON(x, y) > peak)
                peak = SN_CON(x, y);
    const int strong = peak * 4 / 5, weak = peak * 3 / 10;
#define SN_BRIGHT(i) (SN_CON(x0 + (i) % w, y0 + (i) / w) >= strong)
    for (int i = 0; i < w * h; ++i)
        bright += SN_BRIGHT(i);
    sn_holes(x0, y0, w, h, weak, 0, &holes, &most, &second, hole);   /* for a flag: the icon's own box, at 30 % */
    /* A roundabout's ring (car 2026-12-18, Waze): half of it dim grey (the part not driven, about 15 % of the white),
     * which may lie just outside the icon's box, built from the white part (the same picture read right one frame,
     * as a straight arrow the next); or, with the exit's number in it, a thick ring fading from white to dim grey,
     * up to twice as big as the icon's box, built from its brightest part. So the ring is looked for in a box twice the
     * icon's size bigger each way (to the right only up to the distance), at 30 % and then at 10 % of the strongest
     * contrast, against the colour most common in the icon's own box (the card's: the region's may be the map's grey,
     * against which the card's black inside the ring was ink, and so is the bigger box's on a light map). Only the
     * ring: at 10 % the soft edges of a plain arrow close a dozen specks, which counted as holes made it a flag. And
     * only a hole at the icon, whose white part is the ring's: in that bigger box Waze's bookmark button above the
     * card was a ring too (F10 2026-12-14: "right, 20 m" under the map buttons read as a roundabout) */
    const int rx0 = x0 - 2 * size > 0 ? x0 - 2 * size : 0, rx1 = x1 + 2 * size < xmax ? x1 + 2 * size : xmax,
              ry0 = y0 - 2 * size > 0 ? y0 - 2 * size : 0, ry1 = y1 + 2 * size < sn.h - 1 ? y1 + 2 * size : sn.h - 1;
    int ring = 0, rhole[4] = {0};
    if (rx1 >= x1) {
        const int bg = sn.bg;
        int hist[16] = {0}, b = 0, rpeak = 0;
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x)
                ++hist[sn.px[y * sn.stride + x] >> 4];
        for (int i = 1; i < 16; ++i)
            if (hist[i] > hist[b])
                b = i;
        sn.bg = b * 16 + 8 < 16 ? 0 : b * 16 + 8;   /* black is black: a card at 0..15 is not 8 */
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x)
                if (SN_CON(x, y) > rpeak)
                    rpeak = SN_CON(x, y);
        for (int pass = 0; pass < 2 && !ring; ++pass) {
            const int lim = pass ? (rpeak / 10 > 8 ? rpeak / 10 : 8) : rpeak * 3 / 10;
            const int at[4] = {x0 - rx0, y0 - ry0, x1 - rx0, y1 - ry0};
            int rh, rm, rs;
            sn_holes(rx0, ry0, rx1 - rx0 + 1, ry1 - ry0 + 1, lim, at, &rh, &rm, &rs, rhole);
            ring = sn_ring(rm, rs, rhole, size);
        }
        sn.bg = bg;
    }
    if (ring) {
        const int hx0 = rx0 + rhole[0], hy0 = ry0 + rhole[1], hx1 = rx0 + rhole[2], hy1 = ry0 + rhole[3],
                  hw = hx1 - hx0 + 1, hh = hy1 - hy0 + 1;
        /* the exit's number in the ring: the n-th exit, taken as a four-way roundabout's (Waze gives no direction then):
         * 1 right, 2 straight on, 3 left, 4 or more back */
        for (int k = 0; k < sn.nc; ++k) {
            const struct sn_comp* c = &sn.c[k];
            const int mx = (c->x0 + c->x1) / 2, my = (c->y0 + c->y1) / 2, ch = c->y1 - c->y0 + 1;
            if (c->edge || mx < hx0 || mx > hx1 || my < hy0 || my > hy1 || ch * 10 < hh * 3 || ch > hh)
                continue;
            const int d = sn_digit_of(k);
            if (d >= 1) {
                static const short angle[5] = {0, 90, 180, 270, 0};
                r->type = 34;
                r->has_angle = 1;
                r->angle = angle[d < 4 ? d : 4];
                return 1;
            }
        }
        /* a roundabout: the exit is the bright pixel farthest from the ring's centre, the way in (down) left out */
        const float cx = (hx0 + hx1) / 2.0f, cy = (hy0 + hy1) / 2.0f, rad = 0.6f * (hw > hh ? hw : hh);
        float far = rad * rad, dx = 0, dy = 0;
        for (int i = 0; i < w * h; ++i) {
            const float ex = x0 + i % w - cx, ey = y0 + i / w - cy;
            if (SN_BRIGHT(i) && ex * ex + ey * ey > far && !(ey > 0 && fabsf(ex) < ey * 0.47f)) {   /* 25 degrees */
                far = ex * ex + ey * ey;
                dx = ex;
                dy = ey;
            }
        }
        if (dx == 0 && dy == 0)
            return 0;
        const int a = 180 - (int)lroundf(atan2f(dx, -dy) * 57.2958f);
        r->type = 34;
        r->has_angle = 1;
        r->angle = (a + 360) % 360;
        return 1;
    }
    if (holes >= 3 || bright * 20 >= w * h * 9) {   /* a flag, a pin */
        r->type = 39;
        return 1;
    }
    /* an arrow: the way in is the narrowest run of bright columns in its bottom 4 rows */
    int yb = -1, run0 = -1, best0 = 0, best1 = w;
    for (int i = w * h - 1; i >= 0 && yb < 0; --i)
        if (SN_BRIGHT(i))
            yb = i / w;
    if (yb < 3)
        return 0;
    for (int x = 0, gap = 0; x <= w; ++x) {
        int on = 0;
        for (int y = yb - 3; x < w && y <= yb && !on; ++y)
            on = SN_BRIGHT(y * w + x);
        if (on) {
            if (run0 < 0)
                run0 = x;
            gap = 0;
        } else if (run0 >= 0 && (++gap > 2 || x == w)) {
            if (x - gap - run0 < best1 - best0) {
                best0 = run0;
                best1 = x - gap;
            }
            run0 = -1;
        }
    }
    /* the distance from the way in along the bright part (8-connected, breadth first: unlike 4-connected, the front
     * crosses a stroke square again after a bend, so the tip alone is farthest) */
    int head = 0, tail = 0, far = 0;
    for (int i = 0; i < w * h; ++i)
        sn.mark[i] = SN_FREE;
    for (int y = yb - 3; y <= yb; ++y)
        for (int x = best0; x <= best1; ++x)
            if (SN_BRIGHT(y * w + x)) {
                sn.mark[y * w + x] = 0;
                sn.q[tail++] = y * w + x;
            }
    while (head < tail) {
        const int p = sn.q[head++], x = p % w, y = p / w, d = sn.mark[p] + 1;
        if (d - 1 > far)
            far = d - 1;
        for (int yy = y - 1; yy <= y + 1; ++yy)
            for (int xx = x - 1; xx <= x + 1; ++xx)
                if (xx >= 0 && yy >= 0 && xx < w && yy < h && ((d & 1) || xx == x || yy == y) &&
                    sn.mark[yy * w + xx] == SN_FREE && SN_BRIGHT(yy * w + xx)) {
                    sn.mark[yy * w + xx] = (uint16_t)d;
                    sn.q[tail++] = yy * w + xx;
                }
    }
    if (far * 2 < h)
        return 0;
    /* the tip's direction: the farthest pixels against the centre of the last part (the head and the shaft before it,
     * as wide on both sides: the bands of the distance cut the head's two barbs unevenly) */
    const int l = far * 3 / 8 > 3 ? far * 3 / 8 : 3;
    float tx = 0, ty = 0, ux = 0, uy = 0;
    int tn = 0, un = 0;
    for (int i = 0; i < w * h; ++i) {
        const int d = sn.mark[i];
        if (d == SN_FREE || d < far - l)
            continue;
        if (d >= far - 1) {
            tx += i % w;
            ty += i / w;
            ++tn;
        }
        ux += i % w;
        uy += i / w;
        ++un;
    }
    if (!tn || !un)
        return 0;
    tx /= tn;
    ty /= tn;
    const int a = (int)lroundf(atan2f(tx - ux / un, uy / un - ty) * 57.2958f), m = a < 0 ? -a : a, left = a < 0;
    r->type = m <= 15 ? 0 : m <= 67 ? 6 - left : m <= 112 ? 8 - left : m <= 157 ? 10 - left :   /* midway between */
              tx < (best0 + best1) / 2.0f ? 11 : 12;   /* the icons' 0, 30 to 45 (keep, slight), 90, 135, 180 */
    return 1;
#undef SN_BRIGHT
}

/* a region of the picture: the distance with the most characters (then the tallest), and the icon left of it */
static int sn_region(const uint8_t* y, int stride, int w, int h, struct sn_result* r)
{
    int hist[16] = {0}, b[2] = {0, 1};
    for (int yy = 0; yy < h; yy += 4)
        for (int xx = 0; xx < w; xx += 4)
            ++hist[y[yy * stride + xx] >> 4];
    for (int i = 0; i < 16; ++i)
        if (hist[i] > hist[b[0]])
            b[0] = i;
    b[1] = b[0] ? 0 : 1;
    for (int i = 0; i < 16; ++i)
        if (i != b[0] && hist[i] > hist[b[1]])
            b[1] = i;
    sn.px = y;
    sn.stride = stride;
    sn.w = w;
    sn.h = h;
    for (int t = 0; t < 2; ++t) {
        struct sn_result best, x;
        int line = -1, lh = 0;
        sn.bg = b[t] * 16 + 8;
        if (sn_label() < 0)
            continue;
        for (int k = 0; k < sn.nc; ++k) {
            const struct sn_comp* c = &sn.c[k];
            const int ch = c->y1 - c->y0 + 1;
            memset(&x, 0, sizeof(x));
            if (c->edge || ch < 16 || ch * 3 > h || c->x1 - c->x0 >= ch || (line >= 0 && ch * 5 < lh * 4) ||
                !sn_distance(k, &x) ||   /* the biggest; of as big ones, the longest */
                (line >= 0 && ch * 4 < lh * 5 && strlen(x.dist_text) <= strlen(best.dist_text)))
                continue;
            best = x;
            line = k;
            lh = ch;
        }
        if (line < 0)
            continue;
        /* the icon: the biggest component left of the distance, with what touches its box */
        const int lx = sn.c[line].x0, top = sn.c[line].y0, base = sn.c[line].y1, ink = sn_peak(line);
        int icon = -1;
        long area = 0;
        for (int k = 0; k < sn.nc; ++k) {
            const struct sn_comp* c = &sn.c[k];
            const int cw = c->x1 - c->x0 + 1, ch = c->y1 - c->y0 + 1;
            const int left = c->x1 < lx && c->x1 >= lx - 3 * lh && c->y1 >= top - lh && c->y0 <= base + lh;
            if (c->edge || ch * 10 < lh * 11 || ch > 4 * lh || cw > 4 * lh || !left || (long)cw * ch <= area ||
                sn_peak(k) * 4 < ink * 3)   /* as strong as the distance's ink: not the map's roads */
                continue;
            int text = 0;   /* another glyph of its height just beside it: text (an arrival time), not the icon */
            for (int j = 0; j < sn.nc && !text; ++j) {
                const struct sn_comp* o = &sn.c[j];
                const int gap = o->x0 > c->x1 ? o->x0 - c->x1 : c->x0 - o->x1;
                text = gap > 0 && gap * 2 <= ch && abs(o->y1 - o->y0 + 1 - ch) * 4 <= ch && abs(o->y1 - c->y1) * 4 <= ch &&
                       sn_peak(j) * 4 >= ink * 3;
            }
            if (!text) {
                area = (long)cw * ch;
                icon = k;
            }
        }
        if (icon < 0)
            continue;
        struct sn_comp box = sn.c[icon];   /* with the parts whose centre is in its box (a ring broken into arcs) */
        const struct sn_comp* ic = &sn.c[icon];
        for (int k = 0; k < sn.nc; ++k) {
            const struct sn_comp* c = &sn.c[k];
            const int mx = (c->x0 + c->x1) / 2, my = (c->y0 + c->y1) / 2;
            if (!c->edge && mx >= ic->x0 && mx <= ic->x1 && my >= ic->y0 && my <= ic->y1) {
                if (c->x0 < box.x0) box.x0 = c->x0;
                if (c->x1 > box.x1) box.x1 = c->x1;
                if (c->y0 < box.y0) box.y0 = c->y0;
                if (c->y1 > box.y1) box.y1 = c->y1;
            }
        }
        if (sn_icon(box.x0, box.y0, box.x1, box.y1, lx - 2, &best)) {
            *r = best;
            return 1;
        }
    }
    return 0;
}

/* the card in a picture (luma, w x h, stride): 1 and *r if one was read */
static int sn_read(const uint8_t* y, int w, int h, int stride, struct sn_result* r)
{
    static const short reg[2][4] = {{70, 0, 600, 420}, {550, 0, 1000, 500}};   /* x0 y0 x1 y1, 1/1000 of the picture */
    if (!sn.lab) {
        sn.lab = (uint16_t*)malloc(sizeof(*sn.lab) * SN_MAXP);
        sn.mark = (uint16_t*)malloc(sizeof(*sn.mark) * SN_MAXP);
        sn.q = (int*)malloc(sizeof(*sn.q) * SN_MAXP);
        if (!sn.lab || !sn.mark || !sn.q) {
            free(sn.lab);
            free(sn.mark);
            free(sn.q);
            sn.lab = 0;
            return 0;
        }
    }
    for (int i = 0; i < 2; ++i) {
        const int x0 = w * reg[i][0] / 1000, y0 = h * reg[i][1] / 1000, x1 = w * reg[i][2] / 1000,
                  y1 = h * reg[i][3] / 1000;
        memset(r, 0, sizeof(*r));
        if ((x1 - x0) * (y1 - y0) <= SN_MAXP && sn_region(y + y0 * stride + x0, stride, x1 - x0, y1 - y0, r))
            return 1;
    }
    return 0;
}

#endif
