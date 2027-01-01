/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu. GNU GPL version 3 with the additional permission in NOTICE.md (GPLv3 parts). */
/* Host test of cp_alt_card.h, the AltScreen's turn card reader.
 *
 * Without arguments: cards drawn from the reader's own templates (cp_alt_tpl.h) where the iPhone draws them at 1280 x 240
 * (icon at x 36, distance at x 106, street at x 27, the bar on the last 66 rows with lanes in the middle and the next
 * turn at the right), and pictures that are no card.
 * cp_alt_pub.h: when readings go into nav.state (settling, the iPhone's own guidance first, kept fresh, cleared).
 * With a recording (1280 x 200 luma frames as before 2026-12-31, ffmpeg -pix_fmt gray) and its reviewed readings (frame, then the fields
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

#define BAR (AC_H - 66)   /* the bar's first row */
static uint8_t g_y[AC_W * AC_H];

static void blank(int bar)
{
    memset(g_y, 37, sizeof(g_y));
    if (bar)
        memset(g_y + BAR * AC_W, 69, (AC_H - BAR) * AC_W);
}

static int g_bold;   /* the letters drawn a weight bolder, as a phone set to Bold Text does */

static const struct act* weight(int n)
{
    ac.bold = g_bold;
    const struct act* t = ac_bold(n, 1);
    ac.bold = 0;
    return t;
}

static const struct act* find(int kind, const char* label)
{
    for (int i = 0; i < AC_NTPL; ++i)
        if (ac_tpl[i].kind == kind && !strcmp(ac_tpl[i].label, label) && !ac_tpl[i].src)
            return weight(i);
    for (int i = 0; i < AC_NTPL; ++i)
        if (ac_tpl[i].kind == kind && !strcmp(ac_tpl[i].label, label))
            return weight(i);
    return 0;
}

/* template t's mirror image */
static const struct act* mirrored(const struct act* t)
{
    static uint8_t a[64 * 64];
    static struct act m;
    m = *t;
    m.a = a;
    for (int i = 0; i < t->w * t->h; ++i)
        a[i] = t->a[i / t->w * t->w + t->w - 1 - i % t->w];
    return &m;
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

/* a mark (U+0300 on, its second UTF-8 byte) on the letter at x, w wide and h high: Inter's at the street's size, 0..9 */
static void mark(unsigned char code, int x, int w, int h, int base, int level)
{
    static const struct { unsigned char code; const char* row[6]; } m[] = {
        {0x8c, {"11110000111", "29993007996", "02999269960", "00299999600", "00039996000", 0}},   /* a caron */
        {0x87, {"00100", "39960", "89993", "89993", "28960", 0}},                                 /* a dot */
        {0x84, {"000000000", "133333331", "399999994", "399999994", "122222221", 0}},             /* a macron */
        {0xa8, {"0399950", "0899400", "2999200", "2999874", "0799998", "0047763"}},               /* an ogonek */
    };
    for (unsigned i = 0; i < sizeof(m) / sizeof(m[0]); ++i)
        for (int r = 0; m[i].code == code && r < 6 && m[i].row[r]; ++r) {
            const int n = (int)strlen(m[i].row[r]), left = code != 0xa8 ? x + (w - n) / 2 : w > 7 ? x + w - 7 : x - 1;
            uint8_t* p = &g_y[(base + (code == 0xa8 ? 1 : h < 19 ? -21 : -26) + r) * AC_W + left];
            for (int c = 0; c < n; ++c)
                if (m[i].row[r][c] > '0')
                    p[c] = (uint8_t)(p[c] + (level - p[c]) * (m[i].row[r][c] - '0') / 9);
        }
}

/* text of one kind on a baseline from x: letters 2 px apart, a space 10 px; descenders 5 under the line, a comma 7; a
 * street's i a stem and a dot, its marks after their letter (U+0300 on) */
static int text(int kind, const char* s, int x, int base, int level)
{
    char one[2] = {0, 0};
    int last_x = 0, last_w = 0, last_h = 0;
    for (; *s; ++s) {
        if ((unsigned char)*s == 0xcc) {
            mark((unsigned char)*++s, last_x, last_w, last_h, base, level);
            continue;
        }
        if (*s == 'i' && kind == ACT_STREET) {
            draw(find(kind, "STEM"), x, base - 14, level);
            mark(0x87, last_x = x, last_w = g_bold ? 6 : 4, last_h = 15, base, level);
            x += last_w + 2;
            continue;
        }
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
                    t = weight(i);
        if (!t) {
            printf("no template %s\n", one);
            continue;
        }
        const int bottom = *s == ',' ? base + 7 : strchr("gjpqy", *s) ? base + 5 : base;
        draw(t, x, bottom - t->h + 1, level);
        last_x = x;
        last_w = t->w;
        last_h = t->h;
        x += t->w + 2;
    }
    return x;
}

static void block(int x, int y, int w, int h)
{
    for (int yy = 0; yy < h; ++yy)
        memset(g_y + (y + yy) * AC_W + x, 255, (size_t)w);
}

/* a street letter's template enlarged to height h on the row bottom: the distance's letters no recording has (f, y) or has
 * only smaller (t, d) */
static int enlarged(const char* label, int x, int bottom, int h)
{
    const struct act* t = find(ACT_STREET, label);
    const int w = (t->w * h + t->h / 2) / t->h;
    for (int yy = 0; yy < h; ++yy)
        for (int xx = 0; xx < w; ++xx) {
            const int fy = yy * (t->h - 1) * 16 / (h - 1), fx = xx * (t->w - 1) * 16 / (w - 1);   /* sixteenths */
            int a = 0;
            for (int k = 0; k < 4; ++k)
                a += ac_at(t, fx / 16 + (k & 1), fy / 16 + (k >> 1)) * (k & 1 ? fx % 16 : 16 - fx % 16) * (k >> 1 ? fy % 16 : 16 - fy % 16);
            uint8_t* p = &g_y[(bottom - h + 1 + yy) * AC_W + x + xx];
            *p = (uint8_t)(*p + (255 - *p) * (a / 256) / 255);
        }
    return x + w + 2;
}

/* a distance as the iPhone writes it in English: a point in the number, and miles, feet or yards */
static void test_units(void)
{
    static const struct { const char *num, *unit; int no; long metres; } c[] = {
        {"1.2", "km", 3, 1200}, {"0.3", "mi", 5, 483}, {"0,3", "mi", 5, 483}, {"1.2", "mi", 5, 1931}, {"14", "mi", 5, 22531},
        {"500", "ft", 6, 152}, {"50", "ft", 6, 15}, {"100", "yd", 7, 91}, {"380", "m", 1, 380}, {"2.5", "miles", 5, 4023},
        {"12", "min", 0, 0} };
    for (unsigned i = 0; i < sizeof(c) / sizeof(c[0]); ++i) {
        struct ac_result r;
        char what[200], one[2] = {0, 0};
        int x = 106;
        blank(0);
        draw(find(ACT_ICON, "T8"), 36, 54, 255);
        for (const char* s = c[i].num; *s; ++s)
            if (*s == '.') {
                block(x, 88, 5, 5);
                x += 7;
            } else {
                one[0] = *s;
                x = text(ACT_DIST, one, x, 92, 255);
            }
        x += 7;
        if (!strncmp(c[i].unit, "mi", 2)) {
            x = text(ACT_DIST, "m", x, 92, 255);
            block(x + 1, 73, 4, 20);
            block(x, 65, 6, 5);
            x += 8;
            if (c[i].unit[2] == 'n')
                enlarged("n", x, 92, 20);
            else if (c[i].unit[2]) {
                block(x, 65, 4, 28);
                x = enlarged("e", x + 6, 92, 20);
                enlarged("s", x, 92, 20);
            }
        } else if (c[i].unit[0] == 'f' || c[i].unit[0] == 'y') {
            const int y = c[i].unit[0] == 'y';
            x = enlarged(y ? "y" : "f", x, y ? 98 : 92, y ? 26 : 28);
            enlarged(y ? "d" : "t", x, 92, y ? 28 : 25);
        } else
            text(ACT_DIST, c[i].unit, x, 92, 255);
        text(ACT_STREET, "Bd. Theodor Pallady", 27, 149, 202);
        const int read = ac_read(g_y, AC_W, &r);
        snprintf(what, sizeof(what), "\"%s %s\": read %d, '%s' %s, %ld m, '%s'", c[i].num, c[i].unit, read, r.dist_text,
                 ac_unit_name(r.unit), r.dist_m, r.road);
        check(what, read == (c[i].no != 0) && r.unit == c[i].no && r.dist_m == c[i].metres &&
                        (!read || (!strcmp(r.dist_text, c[i].num) && r.type == 8 && !strcmp(r.road, "Bd. Theodor Pallady"))));
    }
}

/* a phone set to Bold Text (discussions 443 and 454): the distance a weight bolder, the street too or not */
static const unsigned char bold_6[] =
    "\x00\x00\x00\x00\x00\x00\x05\x5e\xad\xcf\xf0\xfd\xee\xd4\xa0\x4f\x07\x00\x00\x01\x00\x00"
    "\x00\x00\x00\x00\x04\x74\xe7\xff\xff\xff\xff\xff\xff\xff\xff\xff\xe4\x5d\x01\x01\x01\x00"
    "\x00\x00\x00\x08\xa9\xff\xff\xff\xff\xfe\xff\xff\xfe\xff\xff\xff\xff\xfd\xb4\x09\x01\x00"
    "\x00\x02\x07\xc1\xfe\xfe\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xc0\x08\x00"
    "\x02\x00\x7b\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xfe\xff\xfe\x83\x00"
    "\x00\x23\xf7\xfe\xfe\xff\xfe\xff\xfe\xfb\xbe\xa3\xc9\xff\xfe\xff\xff\xfe\xfe\xff\xf8\x1f"
    "\x01\xa3\xff\xfe\xff\xff\xff\xff\xf6\x36\x01\x01\x01\x4c\xf8\xff\xfe\xff\xfe\xff\xfe\x6f"
    "\x05\xee\xfe\xff\xfe\xff\xff\xff\x7b\x01\x00\x00\x00\x02\x5a\x90\x90\x91\x8f\x91\x91\x61"
    "\x45\xff\xff\xff\xff\xff\xfe\xdd\x08\x00\x00\x00\x01\x00\x00\x00\x00\x00\x00\x00\x00\x02"
    "\x8c\xfe\xfe\xff\xff\xff\xff\x9a\x01\x02\x1a\x5c\x84\xac\xa9\x8d\x5b\x0a\x00\x00\x00\x00"
    "\xab\xff\xff\xff\xff\xff\xff\x6e\x05\x6c\xf2\xff\xff\xff\xff\xfe\xff\xee\x7b\x03\x00\x02"
    "\xc0\xff\xff\xfe\xff\xff\xfd\x43\x92\xfd\xff\xff\xff\xff\xff\xff\xff\xff\xfe\xb6\x06\x00"
    "\xd6\xff\xff\xff\xff\xff\xff\x80\xfe\xff\xff\xff\xff\xff\xff\xff\xff\xfe\xff\xff\x90\x01"
    "\xe0\xff\xff\xff\xfe\xff\xff\xff\xff\xff\xff\xff\xfe\xff\xff\xff\xff\xff\xfe\xff\xfe\x2e"
    "\xc0\xff\xfe\xff\xff\xff\xff\xff\xff\xe2\x8d\x63\x93\xe4\xff\xff\xff\xff\xff\xff\xff\x92"
    "\x9c\xff\xff\xff\xff\xff\xff\xff\xca\x14\x00\x01\x00\x1d\xd7\xff\xff\xff\xff\xff\xfc\xda"
    "\x79\xff\xff\xff\xff\xff\xff\xfe\x45\x01\x00\x00\x00\x00\x56\xff\xff\xff\xff\xff\xfe\xf5"
    "\x57\xfe\xfe\xff\xff\xff\xff\xfc\x09\x01\x01\x00\x01\x00\x19\xff\xff\xff\xff\xfe\xfe\xff"
    "\x33\xfe\xfe\xff\xff\xff\xff\xfe\x32\x00\x01\x00\x00\x02\x3e\xff\xff\xff\xff\xff\xfe\xec"
    "\x04\xd1\xff\xff\xff\xfe\xfe\xff\x96\x01\x00\x01\x00\x02\xa1\xff\xff\xff\xfe\xff\xff\xca"
    "\x01\x4c\xfe\xff\xff\xff\xff\xff\xfe\x95\x2a\x02\x2f\x9f\xfe\xff\xff\xfe\xfe\xff\xff\x7c"
    "\x00\x00\xc3\xfe\xff\xff\xff\xff\xfe\xff\xff\xf9\xfe\xfe\xff\xff\xff\xfe\xfd\xff\xf5\x15"
    "\x01\x02\x3a\xfd\xfe\xff\xff\xff\xfe\xff\xff\xff\xff\xfe\xff\xff\xff\xff\xff\xfe\x77\x00"
    "\x00\x00\x01\x7c\xff\xff\xff\xff\xfe\xff\xff\xff\xff\xff\xff\xfe\xff\xff\xff\x9d\x00\x01"
    "\x01\x00\x01\x01\x69\xf6\xfd\xff\xff\xff\xff\xff\xff\xfe\xff\xff\xff\xf9\x81\x04\x00\x00"
    "\x00\x00\x00\x00\x00\x20\xaa\xf8\xff\xff\xff\xff\xff\xff\xff\xf8\xae\x34\x00\x01\x00\x00"
    "\x00\x00\x00\x00\x01\x00\x01\x0f\x55\x87\x9f\xae\x9a\x80\x5b\x11\x00\x00\x01\x00\x00\x00";
static const unsigned char bold_0[] =
    "\x00\x00\x00\x01\x01\x00\x0a\x65\xb4\xd5\xf4\xfd\xe7\xc7\x9d\x37\x00\x00\x01\x00\x00\x00\x00"
    "\x00\x00\x00\x00\x03\x7e\xea\xff\xff\xff\xff\xff\xff\xff\xfe\xff\xc4\x39\x00\x00\x00\x00\x00"
    "\x00\x01\x00\x0b\xb3\xff\xfe\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xfa\x58\x00\x00\x00\x00"
    "\x00\x01\x09\xc7\xfe\xfe\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xfe\xff\xfe\x66\x00\x00\x00"
    "\x01\x02\x82\xff\xff\xff\xff\xff\xff\xff\xff\xff\xfe\xff\xff\xff\xff\xfe\xff\xf4\x1f\x00\x00"
    "\x01\x28\xf9\xff\xff\xff\xff\xff\xfe\xfd\xc1\xa2\xe0\xff\xff\xff\xff\xff\xff\xfe\xb2\x00\x00"
    "\x00\xa8\xff\xff\xff\xff\xff\xff\xff\x5a\x01\x00\x0c\xb9\xff\xff\xff\xff\xfe\xff\xfe\x38\x00"
    "\x06\xf0\xfe\xff\xff\xfe\xff\xff\xa7\x01\x00\x00\x00\x1b\xf7\xff\xff\xff\xfe\xff\xfd\x86\x00"
    "\x47\xff\xff\xff\xff\xff\xfe\xff\x43\x00\x00\x01\x00\x01\xae\xff\xff\xff\xff\xff\xff\xd3\x01"
    "\x8d\xff\xff\xff\xff\xff\xfe\xfe\x0a\x00\x00\x00\x00\x00\x73\xfe\xff\xff\xff\xff\xff\xfe\x1c"
    "\xaa\xff\xff\xff\xff\xff\xff\xed\x00\x00\x00\x00\x00\x01\x59\xff\xff\xff\xff\xff\xfe\xff\x38"
    "\xc0\xff\xff\xfe\xff\xff\xff\xd2\x00\x00\x00\x00\x01\x00\x41\xfe\xfe\xff\xff\xff\xff\xff\x4f"
    "\xd7\xff\xff\xff\xff\xff\xff\xba\x00\x00\x00\x00\x00\x00\x28\xff\xff\xff\xff\xff\xff\xfe\x63"
    "\xe1\xff\xff\xff\xfe\xff\xff\xab\x00\x00\x00\x00\x00\x00\x1a\xfe\xff\xff\xfe\xff\xff\xff\x72"
    "\xcd\xff\xfe\xff\xff\xfe\xff\xc3\x00\x00\x00\x00\x00\x00\x31\xff\xff\xff\xfe\xff\xff\xfe\x5c"
    "\xb6\xfe\xff\xff\xff\xff\xfe\xde\x00\x00\x00\x00\x01\x00\x49\xff\xff\xff\xff\xff\xff\xff\x47"
    "\xa1\xfe\xff\xff\xff\xff\xff\xf5\x00\x00\x00\x00\x00\x00\x62\xfd\xff\xff\xff\xff\xff\xff\x2f"
    "\x78\xfe\xff\xff\xff\xfe\xff\xff\x17\x00\x01\x02\x00\x02\x82\xfe\xff\xff\xff\xfe\xff\xf7\x0d"
    "\x29\xff\xff\xfe\xff\xfe\xff\xfe\x67\x00\x00\x01\x00\x02\xcf\xff\xfe\xff\xfe\xff\xff\xb6\x01"
    "\x01\xd9\xff\xfe\xff\xff\xff\xff\xd6\x08\x00\x01\x00\x4a\xfe\xff\xff\xff\xff\xfe\xfe\x69\x01"
    "\x01\x7d\xfd\xfe\xff\xff\xff\xff\xff\xb1\x1e\x04\x4a\xe7\xff\xff\xff\xfe\xfe\xff\xf2\x18\x00"
    "\x00\x0b\xde\xff\xff\xff\xfe\xff\xff\xff\xff\xfa\xff\xff\xff\xff\xff\xff\xff\xfd\x79\x00\x00"
    "\x00\x00\x4a\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xfe\xff\xff\xff\xff\xff\xd4\x05\x01\x00"
    "\x00\x00\x01\x76\xfe\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xdf\x26\x01\x00\x00"
    "\x01\x00\x01\x02\x5b\xf9\xff\xff\xff\xff\xfe\xff\xff\xff\xfe\xff\xff\xce\x19\x00\x00\x00\x00"
    "\x01\x00\x00\x00\x00\x28\x97\xf4\xfe\xff\xff\xff\xff\xff\xfe\xd6\x68\x09\x00\x01\x01\x00\x00"
    "\x00\x00\x00\x00\x00\x00\x02\x13\x58\x77\x97\xa4\x8a\x6a\x3f\x02\x00\x01\x00\x00\x00\x00\x00";
static const unsigned char bold_m[] =
    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x1d\x2e\x0c\x00\x00\x00\x00\x00\x00\x00\x00\x03\x1f\x2c\x10\x02\x00\x00\x00\x00"
    "\x91\xbd\xbc\xbe\xbd\xbe\xbe\x54\x00\x10\x87\xed\xfe\xff\xff\xd9\x5d\x01\x00\x00\x00\x24\xb0\xef\xff\xff\xfd\xc4\x4d\x00\x02\x00"
    "\xc0\xff\xff\xff\xff\xff\xfd\x71\x1c\xd3\xff\xfe\xff\xff\xff\xff\xff\xa8\x01\x00\x61\xf5\xfe\xff\xff\xfe\xfe\xfe\xfb\x56\x00\x00"
    "\xc1\xff\xff\xff\xff\xff\xfe\x74\xb4\xff\xff\xff\xff\xff\xff\xff\xff\xff\x4b\x22\xf6\xff\xff\xfe\xff\xff\xff\xff\xff\xfa\x4e\x00"
    "\xc1\xff\xff\xff\xff\xfe\xff\xc9\xff\xfe\xff\xff\xfe\xff\xff\xff\xff\xff\xd4\xc0\xff\xff\xfe\xfe\xff\xff\xff\xff\xfe\xff\xed\x06"
    "\xc2\xff\xff\xff\xff\xfe\xff\xff\xff\xff\xff\xff\xfe\xfe\xff\xfe\xff\xff\xff\xff\xff\xff\xfe\xff\xff\xff\xff\xff\xff\xff\xfe\x53"
    "\xc1\xff\xff\xff\xff\xff\xff\xff\xef\xad\xb7\xf5\xff\xff\xff\xff\xff\xff\xff\xff\xf1\xb0\xb5\xf1\xff\xff\xff\xff\xff\xff\xfe\x7c"
    "\xc1\xff\xff\xff\xff\xfe\xff\xed\x27\x00\x00\x43\xfa\xff\xff\xff\xfe\xff\xff\xf2\x2f\x00\x00\x36\xf6\xff\xff\xff\xfe\xff\xff\x93"
    "\xc1\xff\xff\xff\xfe\xff\xff\xa0\x00\x00\x00\x01\xd5\xff\xfe\xff\xff\xff\xff\xb1\x00\x01\x00\x02\xc6\xff\xff\xfe\xff\xff\xff\x98"
    "\xc1\xff\xff\xff\xff\xff\xff\x78\x00\x00\x00\x00\xae\xff\xfe\xff\xff\xff\xff\x85\x01\x00\x00\x01\x9b\xff\xff\xff\xff\xff\xff\x98"
    "\xc1\xff\xff\xff\xff\xff\xfe\x71\x00\x00\x00\x00\xad\xff\xff\xff\xff\xff\xff\x85\x01\x00\x00\x01\x9b\xff\xff\xff\xff\xff\xff\x98"
    "\xc1\xff\xff\xff\xff\xff\xfe\x73\x00\x00\x00\x00\xad\xff\xff\xff\xff\xff\xfe\x84\x01\x00\x00\x01\x9b\xff\xff\xff\xff\xff\xff\x98"
    "\xc1\xff\xff\xff\xff\xff\xfe\x72\x00\x00\x00\x00\xad\xff\xff\xff\xff\xff\xfe\x85\x01\x00\x00\x01\x9b\xff\xff\xff\xff\xff\xff\x98"
    "\xc1\xff\xff\xff\xff\xff\xfe\x74\x00\x00\x00\x00\xac\xff\xfe\xff\xff\xff\xff\x84\x00\x00\x00\x01\x9b\xff\xff\xff\xff\xff\xff\x98"
    "\xc1\xff\xff\xff\xff\xff\xfe\x73\x00\x00\x00\x00\xad\xff\xfe\xfe\xff\xff\xff\x84\x00\x00\x00\x01\x9b\xff\xff\xff\xff\xff\xff\x98"
    "\xc1\xff\xff\xff\xff\xff\xfe\x73\x00\x00\x00\x00\xac\xff\xfe\xff\xff\xff\xff\x84\x00\x00\x00\x01\x9b\xff\xff\xff\xff\xff\xff\x98"
    "\xc1\xff\xff\xff\xff\xff\xfe\x73\x00\x00\x00\x00\xac\xff\xff\xff\xff\xff\xfe\x83\x00\x00\x00\x01\x9b\xff\xff\xff\xff\xff\xff\x98"
    "\xc1\xff\xff\xff\xff\xff\xfe\x73\x00\x00\x00\x00\xad\xff\xff\xff\xff\xff\xfe\x84\x01\x00\x00\x01\x9a\xff\xff\xff\xff\xff\xff\x98"
    "\xc1\xff\xff\xff\xff\xff\xfe\x73\x00\x00\x00\x00\xac\xfe\xff\xff\xff\xff\xfe\x85\x00\x00\x00\x01\x9a\xff\xff\xfe\xff\xff\xff\x98"
    "\xc1\xff\xff\xff\xff\xff\xfe\x73\x00\x00\x00\x00\xac\xfe\xff\xff\xff\xff\xfe\x84\x00\x00\x00\x02\x9b\xff\xff\xfe\xff\xff\xff\x98"
    "\xc1\xff\xff\xff\xff\xff\xfe\x73\x00\x00\x00\x00\xac\xfd\xfe\xff\xff\xff\xfe\x84\x00\x00\x00\x03\x9c\xff\xff\xfe\xff\xff\xff\x98";

static void test_bold(void)
{
    static const struct act real[] = { {ACT_DIST, 22, 27, 0, "6", bold_6}, {ACT_DIST, 23, 27, 0, "0", bold_0}, {ACT_DIST, 32, 21, 0, "m", bold_m} };
    static const char* const num[] = {"60", "10", "250", "380", "490", "730", "1,2", "3,5", "4,6", "7,8", "9,1", "14"};
    static const char* const road[] = {"Station Str.", "Church Avenue", "Old Market Square", "Exit Q 27"};
    struct ac_result r;
    char what[300];
    for (int b = 0; b < 2; ++b) {   /* the letters of that phone's own card, "60 m" */
        blank(0);
        draw(find(ACT_ICON, "T8"), 36, 54, 255);
        draw(&real[0], 106, 66, 255);
        draw(&real[1], 131, 66, 255);
        draw(&real[2], 164, 72, 255);
        g_bold = b;
        text(ACT_STREET, "Station Str.", 27, 149, 193);
        g_bold = 0;
        const int read = ac_read(g_y, AC_W, &r);
        snprintf(what, sizeof(what), "Bold Text, street bold %d: read %d type %d '%s' %ld m '%s' left out %d", b, read, r.type, r.dist_text,
                 r.dist_m, r.road, r.left_out);
        check(what, read && r.type == 8 && r.dist_m == 60 && r.unit == 1 && !strcmp(r.road, "Station Str.") && !r.left_out);
    }
    for (unsigned i = 0; i < sizeof(num) / sizeof(num[0]); ++i)
        for (int b = 0; b < 2; ++b)
            for (int km = 0; km < 2; ++km) {
                const char* st = road[i % 4];
                blank(0);
                draw(find(ACT_ICON, "T7"), 36, 54, 255);
                g_bold = 1;
                int x = text(ACT_DIST, num[i], 106, 92, 255) + 8;
                text(ACT_DIST, km ? "km" : "m", x, 92, 255);
                g_bold = b;
                text(ACT_STREET, st, 27, 149, 193);
                g_bold = 0;
                const int read = ac_read(g_y, AC_W, &r);
                snprintf(what, sizeof(what), "bolder \"%s %s\", street bold %d: read %d type %d '%s' %s '%s'", num[i], km ? "km" : "m", b, read,
                         r.type, r.dist_text, ac_unit_name(r.unit), r.road);
                check(what, read && r.type == 7 && !strcmp(r.dist_text, num[i]) && r.unit == (km ? 3 : 1) && !strcmp(r.road, st));
            }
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
    draw(find(ACT_LANE, "L8"), 547, BAR + 19, 255);
    draw(find(ACT_LANE, "L1"), 634, BAR + 16, 170);
    draw(find(ACT_LANE, "L1"), 714, BAR + 16, 170);
    draw(find(ACT_NEXT, "T7"), 1221, BAR + 13, 255);
    check("a U-turn with lanes: read", ac_read(g_y, AC_W, &r) == 1);
    snprintf(what, sizeof(what), "a U-turn with lanes: type %d dist %s %ld m unit %d road '%s' lanes %s next %d", r.type,
             r.dist_text, r.dist_m, r.unit, r.road, r.lanes, r.type2);
    check(what, r.type == 11 && !strcmp(r.dist_text, "3,4") && r.dist_m == 3400 && r.unit == 3 &&
                    !strcmp(r.road, "Calea Floreasca") && !strcmp(r.lanes, "8h,1o,1o") && r.type2 == 7);

    blank(0);   /* "and then" in white with no bar behind it, a letter of it between the first two digits by x (the F10,
                 * 2026-12-24: 200 m read as 00) */
    draw(find(ACT_ICON, "T8"), 36, 21, 255);
    text(ACT_DIST, "490", 97, 61, 255);
    text(ACT_DIST, "m", 175, 61, 255);
    draw(find(ACT_STREET, "n"), 104, 160, 255);
    ac_read(g_y, AC_W, &r);
    snprintf(what, sizeof(what), "490 m over \"and then\": %ld m", r.dist_m);
    check(what, r.dist_m == 490);

    static const char* const names[][2] = {   /* the F10's streets, 2026-12-22 ("Abie Tautq Respublikos pl.", "J. Tiskeviciaus g.") */
        {"Abieju\xcc\xa8 Tautu\xcc\xa8 Respublikos pl.", "Abiejų Tautų Respublikos pl."},
        {"J. Tis\xcc\x8ckevic\xcc\x8ciaus g.", "J. Tiškevičiaus g."},
        {"Z\xcc\x8cirmu\xcc\x84nu\xcc\xa8 g.", "Žirmūnų g."},
        {"Ukmerge\xcc\x87s g.", "Ukmergės g."},
        {"Ke\xcc\xa8stuc\xcc\x8cio g.", "Kęstučio g."},
        {"Z\xcc\x8c" "a\xcc\xa8su\xcc\xa8 Mi\xcc\xa8slu\xcc\xa8 g.", "Žąsų Mįslų g."},
        {"S\xcc\x8c" "es\xcc\x8ckine\xcc\x87s A\xcc\xa8z\xcc\x8cuolu\xcc\xa8 g.", "Šeškinės Ąžuolų g."}};
    for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        blank(0);
        draw(find(ACT_ICON, "T8"), 36, 54, 255);
        text(ACT_DIST, "380", 106, 92, 255);
        text(ACT_DIST, "m", 185, 92, 255);
        text(ACT_STREET, names[i][0], 27, 149, 202);
        ac_read(g_y, AC_W, &r);
        snprintf(what, sizeof(what), "a Lithuanian street: '%s' read as '%s'", names[i][1], r.road);
        check(what, !strcmp(r.road, names[i][1]));
    }

    blank(0);   /* letters that touch, one piece of ink: "Venio g." on the F10, 2026-12-28 */
    draw(find(ACT_ICON, "T8"), 36, 54, 255);
    text(ACT_DIST, "170", 106, 92, 255);
    text(ACT_DIST, "m", 185, 92, 255);
    text(ACT_STREET, "tenio g.", text(ACT_STREET, "Vy", 27, 149, 202) - 3, 149, 202);
    ac_read(g_y, AC_W, &r);
    snprintf(what, sizeof(what), "y and t touching: '%s'", r.road);
    check(what, !strcmp(r.road, "Vytenio g."));

    /* icons recorded only one way round (the F10, 2026-12-22: a slight turn left without a symbol); a roundabout's mirror
     * image is left-hand traffic's (discussion 327) */
    static const struct { const char* label; int kind, type; } turned[] = {
        {"T6", ACT_ICON, 5}, {"U11", ACT_ICON, 12}, {"T8", ACT_ICON, 7}, {"T0", ACT_ICON, 0}, {"R90", ACT_ICON, 32}, {"T6", ACT_NEXT, 5}};
    for (unsigned i = 0; i < sizeof(turned) / sizeof(turned[0]); ++i) {
        const int next = turned[i].kind == ACT_NEXT;
        blank(next);
        draw(next ? find(ACT_ICON, "T8") : mirrored(find(ACT_ICON, turned[i].label)), 36, next ? 21 : 54, 255);
        text(ACT_DIST, "200", 106, next ? 59 : 92, 255);
        text(ACT_DIST, "m", 185, next ? 59 : 92, 255);
        if (next)
            draw(mirrored(find(ACT_NEXT, turned[i].label)), 1221, BAR + 13, 255);
        const int one = ac_read(g_y, AC_W, &r);
        snprintf(what, sizeof(what), "%s mirrored%s: type %d next %d", turned[i].label, next ? " on the bar" : "", r.type, r.type2);
        check(what, one == 1 && r.has_angle == (r.type == 32) && (next ? r.type2 : r.type) == turned[i].type);
    }

    /* roundabouts both ways round on the cards seen (discussion 327): recorded dark grey, black (there the part not driven
     * is ink, 60 of 255, and touches the arrow) and light grey (dark ink) */
    static const struct { int bg, ink, rest; } cards[] = {{37, 255, 69}, {0, 255, 60}, {241, 0, 250}};
    static const int ways[] = {90, 180, 270};
    for (unsigned k = 0; k < sizeof(cards) / sizeof(cards[0]); ++k)
        for (int i = 0; i < 6; ++i) {
            char label[8];
            snprintf(label, sizeof(label), "R%d", ways[i / 2]);
            const struct act* t = i % 2 ? mirrored(find(ACT_ICON, label)) : find(ACT_ICON, label);
            blank(0);
            /* the ring as on those cards: 30 across, reaching over the arrow's box; its middle, in half pixels */
            static const int mid[3][2] = {{63, 19}, {29, 44}, {29, 29}};   /* clockwise, from the arrow's top left */
            const int x = 36, y = 40, cx = 2 * x + (i % 2 ? mid[i / 2][0] : 2 * (t->w - 1) - mid[i / 2][0]), cy = 2 * y + mid[i / 2][1];
            draw(t, x, y, 255);
            text(ACT_DIST, "130", 106, 76, 255);
            text(ACT_DIST, "m", 178, 76, 255);
            for (int yy = 0; yy < AC_H; ++yy)
                for (int xx = 0; xx < AC_W; ++xx) {
                    uint8_t* p = &g_y[yy * AC_W + xx];
                    const int a = (*p - 37) * 255 / 218, dx = 2 * xx - cx, dy = 2 * yy - cy, d = dx * dx + dy * dy;
                    const int under = d <= 30 * 30 && d >= 19 * 19 ? cards[k].rest : cards[k].bg;
                    *p = (uint8_t)(under + (cards[k].ink - under) * (a < 0 ? 0 : a) / 255);
                }
            const int one = ac_read(g_y, AC_W, &r);
            snprintf(what, sizeof(what), "roundabout %s %s on %d: type %d angle %d", label, i % 2 ? "clockwise" : "as recorded",
                     cards[k].bg, r.type, r.angle);
            check(what, one == 1 && r.type == (i % 2 ? 32 : 34) && r.has_angle && r.angle == ways[i / 2]);
        }

    blank(0);   /* a roundabout without a number, its street missing */
    draw(find(ACT_ICON, "R180"), 41, 38, 255);
    text(ACT_DIST, "130", 86, 61, 255);
    text(ACT_DIST, "m", 158, 61, 255);
    check("a roundabout straight on", ac_read(g_y, AC_W, &r) == 1 && r.type == 34 && r.angle == 180 && !r.road[0]);

    /* the exit's number in a closed ring (the F10, 2026-12-22: street and distance shown, no roundabout): 0 a "3", 1 a
     * block that is no digit, 2 the "3" without the ring */
    for (int k = 0; k < 3; ++k) {
        blank(0);
        for (int yy = -31; yy <= 31; ++yy)
            for (int xx = -31; xx <= 31; ++xx)
                if (k < 2 && xx * xx + yy * yy <= 31 * 31 && xx * xx + yy * yy >= 25 * 25)
                    g_y[(76 + yy) * AC_W + 60 + xx] = 170;
        if (k == 1)
            for (int yy = 68; yy < 84; ++yy)
                memset(g_y + yy * AC_W + 54, 255, 12);
        else
            draw(find(ACT_RING, "3"), 54, 66, 255);
        text(ACT_DIST, "200", 112, 92, 255);
        text(ACT_DIST, "m", 185, 92, 255);
        const int one = ac_read(g_y, AC_W, &r);
        snprintf(what, sizeof(what), "a closed ring, case %d: read %d type %d exit %d", k, one, r.type, r.exit_no);
        check(what, one == 1 && !r.has_angle && (r.type == 34) == (k < 2) && r.exit_no == (k ? 0 : 3));
    }
    {   /* a g with a faint row over and under it, 22 high (the F10: "Tiškevičiaus ." now and then) */
        const struct act* g = find(ACT_STREET, "g");
        blank(0);
        draw(find(ACT_ICON, "T8"), 36, 43, 255);
        text(ACT_DIST, "200", 106, 92, 255);
        text(ACT_DIST, "m", 185, 92, 255);
        draw(find(ACT_STREET, "D"), 27, 149 - find(ACT_STREET, "D")->h + 1, 202);
        draw(g, 60, 135, 202);
        memset(g_y + 134 * AC_W + 64, 37 + 45, 5);
        memset(g_y + (135 + g->h) * AC_W + 64, 37 + 45, 5);
        ac_read(g_y, AC_W, &r);
        snprintf(what, sizeof(what), "a g 22 high: '%s'", r.road);
        check(what, !strcmp(r.road, "D g") || !strcmp(r.road, "Dg"));
    }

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

    for (int k = 0; k < 2; ++k) {   /* Waze's destination flag beside the distance (the F10, 2026-12-23: no symbol for the
                                     * last 790 m), 1: on a black card, where its dark squares are ink too */
        blank(0);
        if (k)
            memset(g_y, 0, sizeof(g_y));
        for (int yy = -24; k && yy <= 24; ++yy)
            for (int xx = -24; xx <= 24; ++xx)
                if (xx * xx + yy * yy <= 24 * 24)
                    g_y[(77 + yy) * AC_W + 59 + xx] = 48;
        draw(find(ACT_ICON, "T39"), 34, 52, 255);
        text(ACT_DIST, "220", 112, 92, 255);
        text(ACT_DIST, "m", 189, 92, 255);
        text(ACT_STREET, "Bd. Theodor Pallady", 27, 149, 202);
        const int one = ac_read(g_y, AC_W, &r);
        snprintf(what, sizeof(what), "the destination's flag, case %d: read %d type %d %ld m '%s'", k, one, r.type, r.dist_m, r.road);
        check(what, one == 1 && r.type == 39 && !r.has_angle && r.dist_m == 220 && !strcmp(r.road, "Bd. Theodor Pallady"));
    }

    for (int k = 0; k < 2; ++k) {   /* Waze's bigger straight on with a small 2 over its shaft, on a black card (the F10,
                                     * 2026-12-31: cluster and HUD without an arrow), 1: without the 2 */
        int i = 0;
        while (i < AC_NTPL - 1 && (ac_tpl[i].kind != ACT_ICON || ac_tpl[i].h != 59 || strcmp(ac_tpl[i].label, "T0")))
            ++i;
        memset(g_y, 0, sizeof(g_y));
        draw(&ac_tpl[i], 44, 36, 255);
        for (int yy = 58; k && yy < 76; ++yy)
            memcpy(&g_y[yy * AC_W + 44], &g_y[80 * AC_W + 44], 24);
        text(ACT_DIST, "40", 104, 83, 255);
        text(ACT_DIST, "m", 156, 83, 255);
        const int one = ac_read(g_y, AC_W, &r);
        snprintf(what, sizeof(what), "straight on with a 2 over it, case %d: read %d type %d %ld m", k, one, r.type, r.dist_m);
        check(what, one == 1 && r.type == 0 && !r.has_angle && r.dist_m == 40);
    }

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
    blank(0);   /* other white text without a distance (those words in another language): no card, the last kept for a while */
    text(ACT_STREET, "Head north", 521, 111, 255);
    check("other text without a distance: no card", !ac_read(g_y, AC_W, &r) && r.status == AC_OTHER);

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
        enum { PAD = AC_H - 200 };   /* the bar is last: the rows more go on top */
        if (fseek(f, frame * 200 * AC_W, SEEK_SET) || fread(g_y + PAD * AC_W, AC_W, 200, f) != 200)
            break;
        for (int i = 0; i < PAD; ++i)
            memcpy(g_y + i * AC_W, g_y + PAD * AC_W, AC_W);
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
    check("publish: a short gap between two cards clears nothing", !alt_pub_tick(&p, 21900, 0) && p.ours);
    check("publish: no card clears ours", alt_pub_tick(&p, 22000, 0) && !p.shown.status && !p.ours);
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
    check("rerouting, then the end: cleared", alt_pub_tick(&p, 33000, 0) && !p.shown.status && !p.ours);
    memset(&p, 0, sizeof(p));
    alt_pub_reading(&p, &wait, 0);
    check("rerouting with no card shown: nothing written", !alt_pub_tick(&p, 500, 0) && !alt_pub_tick(&p, 9000, 0));

    memset(&p, 0, sizeof(p));   /* something else without a card: the last one stays 8 s, not longer */
    struct ac_result other = none;
    other.status = AC_OTHER;
    alt_pub_reading(&p, &a, 0);
    alt_pub_tick(&p, 300, 0);
    alt_pub_reading(&p, &other, 1000);
    check("other words: the card stays", !alt_pub_tick(&p, 5200, 0) && alt_pub_tick(&p, 5300, 0) && alt_same(&p.shown, &a));
    check("other words: not for ever", !alt_pub_tick(&p, 8900, 0) && alt_pub_tick(&p, 9000, 0) && !p.shown.status);

    memset(&p, 0, sizeof(p));   /* 10 m less every 277 ms (130 km/h): each is shown, a new street still has to stand */
    alt_pub_reading(&p, &a, 0);
    check("motorway: a card", alt_pub_tick(&p, 300, 0));
    alt_pub_reading(&p, &b, 400);
    check("motorway: 10 m on, after 100 ms", !alt_pub_tick(&p, 450, 0) && alt_pub_tick(&p, 500, 0) && alt_same(&p.shown, &b));
    alt_pub_reading(&p, &half, 600);
    alt_pub_reading(&p, &a, 677);
    check("motorway: another street and back, 300 ms", !alt_pub_tick(&p, 900, 0) && alt_pub_tick(&p, 977, 0));

    memset(&p, 0, sizeof(p));   /* a turn taken: Waze shows the next one's distance under the old icon first */
    struct ac_result ring = card(34, "0", "Str. Fetesti"), jump = card(34, "660", "Str. Fetesti"),
                     jump2 = card(34, "650", "Str. Fetesti"), next = card(7, "650", "Str. Brazi"), icon = card(AC_UNKNOWN, "90", "");
    alt_pub_reading(&p, &ring, 0);
    check("a turn taken: its card", alt_pub_tick(&p, 300, 0));
    alt_pub_reading(&p, &jump, 1000);
    alt_pub_reading(&p, &jump2, 1277);
    check("a turn taken: not the next distance under its icon", !alt_pub_tick(&p, 2299, 0) && alt_same(&p.shown, &ring));
    alt_pub_reading(&p, &next, 2300);
    check("a turn taken: the next card", !alt_pub_tick(&p, 2599, 0) && alt_pub_tick(&p, 2600, 0) && alt_same(&p.shown, &next));
    struct ac_result part = card(8, "50", "Str. Fetesti"), whole = card(8, "650", "Str. Fetesti");
    alt_pub_reading(&p, &part, 3000);
    alt_pub_reading(&p, &whole, 3033);
    check("a new card, first with a part of its distance: no longer than any", alt_pub_tick(&p, 3300, 0) && alt_same(&p.shown, &whole));
    alt_pub_reading(&p, &jump, 4000);
    alt_pub_tick(&p, 4300, 0);
    alt_pub_reading(&p, &ring, 4500);
    alt_pub_tick(&p, 4600, 0);
    alt_pub_reading(&p, &jump, 5000);
    alt_pub_reading(&p, &jump2, 6000);
    check("the same turn again, farther on: after 1.5 s", !alt_pub_tick(&p, 6499, 0) && alt_pub_tick(&p, 6500, 0) && alt_same(&p.shown, &jump2));
    alt_pub_reading(&p, &icon, 8000);
    check("an icon not known, a card half slid in: not shown", !alt_pub_tick(&p, 9000, 0) && alt_same(&p.shown, &jump2));
    check("an icon not known that stays: shown", alt_pub_tick(&p, 9500, 0) && alt_same(&p.shown, &icon));

    memset(&p, 0, sizeof(p));   /* no card first: another source's nav.state is not touched */
    alt_pub_reading(&p, &none, 0);
    check("publish: no card at first writes nothing", !alt_pub_tick(&p, 500, 0));
    alt_pub_reading(&p, &a, 600);
    check("publish: then a card", alt_pub_tick(&p, 900, 0));
    check("publish: the end clears ours", alt_pub_end(&p));

    /* the iPhone's own guidance stops for a moment at a new route: its app's card is not Waze's (discussion 445) */
    memset(&p, 0, sizeof(p));
    struct ac_result foreign = card(AC_UNKNOWN, "300", ""), words = none;
    words.status = AC_OTHER;
    alt_pub_reading(&p, &foreign, 0);
    check("new route: nothing while it guides", !alt_pub_tick(&p, 5000, 1));
    check("new route: a card with an icon not known is not taken", !alt_pub_tick(&p, 5100, 0) && !alt_pub_tick(&p, 6900, 0) &&
          !alt_pub_tick(&p, 60000, 0) && !p.ours);
    check("new route: it guides again", !alt_pub_tick(&p, 60100, 1));
    alt_pub_reading(&p, &a, 61000);
    check("then Waze: its card once it stood", !alt_pub_tick(&p, 61200, 0) && alt_pub_tick(&p, 61300, 0) && alt_same(&p.shown, &a));
    alt_pub_reading(&p, &foreign, 62000);
    check("then Waze: an icon not known is shown as before", alt_pub_tick(&p, 63500, 0) && alt_same(&p.shown, &foreign));
    alt_pub_reading(&p, &a, 64000);
    alt_pub_tick(&p, 64300, 0);
    check("Waze's card, then the iPhone's own guidance", p.ours && !alt_pub_tick(&p, 65000, 1) && !p.ours);
    alt_pub_reading(&p, &words, 65100);
    check("new route: words without a card do not bring Waze's old card back", !alt_pub_tick(&p, 66000, 0) &&
          !alt_pub_tick(&p, 80000, 0) && !p.ours);
    alt_pub_tick(&p, 80100, 1);
    alt_pub_reading(&p, &a, 81000);
    check("Waze again, the same card as before", alt_pub_tick(&p, 81300, 0) && alt_same(&p.shown, &a) && p.ours);

    /* a roundabout with its exit's number says not which way round: as the last one shown that did (discussion 327) */
    memset(&p, 0, sizeof(p));
    struct ac_result num = card(34, "300", "Ring Rd"), left = card(32, "200", "First St"), right = card(34, "100", "Second St");
    num.exit_no = 1;
    left.has_angle = right.has_angle = 1;
    left.angle = right.angle = 90;
    alt_pub_reading(&p, &num, 0);
    check("numbered ring: none seen before, as recorded", alt_pub_tick(&p, 300, 0) && p.shown.type == 34);
    alt_pub_reading(&p, &left, 1000);
    alt_pub_reading(&p, &num, 1033);
    check("numbered ring: a clockwise one that did not stand tells nothing", alt_pub_tick(&p, 1333, 0) == 0 && p.shown.type == 34);
    alt_pub_reading(&p, &left, 2000);
    check("numbered ring: a clockwise one", alt_pub_tick(&p, 2300, 0) && alt_same(&p.shown, &left));
    num.type2 = 34;
    alt_pub_reading(&p, &num, 3000);
    check("numbered ring: clockwise after it, the number kept, no angle, the next one too", alt_pub_tick(&p, 3300, 0) &&
          p.shown.type == 32 && p.shown.exit_no == 1 && !p.shown.has_angle && p.shown.type2 == 32);
    alt_pub_reading(&p, &num, 3400);
    check("numbered ring: the same picture again is no new card", !alt_pub_tick(&p, 3800, 0));
    alt_pub_end(&p);
    alt_pub_reading(&p, &num, 5000);
    check("numbered ring: still clockwise when the phone connects again", alt_pub_tick(&p, 5300, 0) && p.shown.type == 32);
    alt_pub_reading(&p, &right, 6000);
    check("numbered ring: one the other way round", alt_pub_tick(&p, 6300, 0) && alt_same(&p.shown, &right));
    alt_pub_reading(&p, &num, 7000);
    check("numbered ring: and as recorded after it", alt_pub_tick(&p, 7300, 0) && p.shown.type == 34 && p.shown.type2 == 34);
}

int main(int argc, char** argv)
{
    test_drawn();
    test_units();
    test_bold();
    test_publish();
    if (argc >= 3)
        test_recording(argv[1], argv[2]);
    printf("%d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
