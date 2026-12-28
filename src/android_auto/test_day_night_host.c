/* Host test of day_night.h: aa_video_capture.cpp's car_night with the shared rule answers as it did before it, for
 * every kind of the two files' text.
 * SPDX-License-Identifier: GPL-3.0-only
 *
 *   gcc -std=gnu99 -Wall -Wextra -fsanitize=address,undefined -Isrc/android_auto \
 *       src/android_auto/test_day_night_host.c -o test_day_night && ./test_day_night
 *   g++ -std=gnu++98 -Wall -Wextra -x c++ -Isrc/android_auto src/android_auto/test_day_night_host.c -o test_day_night
 *
 * car_night before the rule moved (old_car_night) and with it (new_car_night), each a copy of that function with its
 * two paths as arguments and open() counted: on real files in a temporary folder, every scheme text against every
 * headlights text (none, an empty file, a folder, the words, the key cut at the buffer's end, numbers in all forms),
 * then 20000 random pairs. Exit 0 = the same answer everywhere, and the headlights file opened only when the old one
 * opened it.
 */
#include "day_night.h"

#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_opens;
static int counted_open(const char* path, int flags)
{
    ++g_opens;
    return open(path, flags);
}

/* aa_video_capture.cpp car_night as it was (its constants the arguments) */
static int old_car_night(const char* kColorSchemeFile, const char* kHeadlightsFile)
{
    char b[96];
    {
        const int cfd = counted_open(kColorSchemeFile, O_RDONLY);
        if (cfd >= 0) {
            const ssize_t cn = read(cfd, b, sizeof(b) - 1);
            close(cfd);
            if (cn > 0) {
                b[cn] = 0;
                if (!strncmp(b, "night", 5)) return 1;
                if (!strncmp(b, "day", 3)) return 0;
            }
        }
    }
    const int fd = counted_open(kHeadlightsFile, O_RDONLY);
    if (fd < 0)
        return -1;
    const ssize_t n = read(fd, b, sizeof(b) - 1);
    close(fd);
    if (n <= 0)
        return -1;
    b[n] = 0;
    const char* p = strstr(b, "\"headlights\":");
    if (!p)
        return -1;
    p += 13;
    if (*p < '0' || *p > '9')
        return -1;
    return atoi(p) != 0 ? 1 : 0;
}

/* and as it is now */
static int new_car_night(const char* kColorSchemeFile, const char* kHeadlightsFile)
{
    char b[NBT_DAY_NIGHT_TEXT];
    {
        const int cfd = counted_open(kColorSchemeFile, O_RDONLY);
        if (cfd >= 0) {
            const ssize_t cn = read(cfd, b, sizeof(b) - 1);
            close(cfd);
            if (cn > 0) {
                b[cn] = 0;
                const int forced = nbt_day_night(b, 0);
                if (forced >= 0) return forced;
            }
        }
    }
    const int fd = counted_open(kHeadlightsFile, O_RDONLY);
    if (fd < 0)
        return -1;
    const ssize_t n = read(fd, b, sizeof(b) - 1);
    close(fd);
    if (n <= 0)
        return -1;
    b[n] = 0;
    return nbt_day_night(0, b);
}

/* a file's content: missing (FILE_NONE), a folder in its place (FILE_DIR), else len bytes of text (NULs too) */
enum { FILE_NONE = -1, FILE_DIR = -2 };
static void put(const char* path, const char* text, int len)
{
    unlink(path);
    rmdir(path);
    if (len == FILE_NONE)
        return;
    if (len == FILE_DIR) {
        mkdir(path, 0700);
        return;
    }
    FILE* f = fopen(path, "wb");
    if (f) {
        fwrite(text, 1, (size_t)len, f);
        fclose(f);
    }
}

static int g_n, g_bad, g_answers[3];
static char g_scheme[80], g_lights[80];

static void compare(const char* s, int sl, const char* h, int hl, const char* what)
{
    put(g_scheme, s, sl);
    put(g_lights, h, hl);
    g_opens = 0;
    const int a = old_car_night(g_scheme, g_lights), old_opens = g_opens;
    g_opens = 0;
    const int b = new_car_night(g_scheme, g_lights);
    ++g_n;
    if (a != b || g_opens != old_opens) {
        ++g_bad;
        printf("FAIL %s: before %d (%d opens), now %d (%d opens)\n", what, a, old_opens, b, g_opens);
    }
    if (a >= -1 && a <= 1)
        ++g_answers[a + 1];
}

struct text {
    const char* s;
    int len;   /* -1: strlen; FILE_NONE / FILE_DIR as put() */
};

static int text_len(const struct text* t)
{
    return t->len == -1 ? (int)strlen(t->s) : t->len;
}

int main(void)
{
    snprintf(g_scheme, sizeof(g_scheme), "/tmp/day_night_%d_scheme", (int)getpid());
    snprintf(g_lights, sizeof(g_lights), "/tmp/day_night_%d_lights", (int)getpid());
    static char long_day[200], key_cut[120], digit_cut[120], digit_last[120];
    memset(long_day, 'x', sizeof(long_day) - 1);
    memcpy(long_day, "day", 3);
    /* the key across byte 95 (only 95 bytes are read), its digit just past it, its digit the last byte read */
    memset(key_cut, ' ', sizeof(key_cut) - 1);
    memcpy(key_cut + 88, "\"headlights\":1", 14);
    memset(digit_cut, ' ', sizeof(digit_cut) - 1);
    memcpy(digit_cut + 82, "\"headlights\":1", 14);
    memset(digit_last, ' ', sizeof(digit_last) - 1);
    memcpy(digit_last + 81, "\"headlights\":1", 14);
    const struct text schemes[] = {
        {"", FILE_NONE}, {"", FILE_DIR}, {"", 0}, {"night", -1}, {"night\n", -1}, {"nightly", -1}, {"day", -1},
        {"day\n", -1}, {"daylight", -1}, {"Day", -1}, {"NIGHT", -1}, {"nigh", -1}, {"da", -1}, {"auto", -1},
        {" night", -1}, {"\n", -1}, {long_day, -1}, {"\0night", 6}, {"day\0", 4}, {"automatic\n", -1},
    };
    const struct text lights[] = {
        {"", FILE_NONE}, {"", FILE_DIR}, {"", 0}, {"{\"headlights\":0}", -1}, {"{\"headlights\":1}", -1},
        {"{\"headlights\":12}", -1}, {"{\"headlights\":00}", -1}, {"{\"headlights\":07}", -1},
        {"{\"headlights\":-1}", -1}, {"{\"headlights\": 1}", -1}, {"{\"headlights\":}", -1},
        {"{\"headlights\":x}", -1}, {"{}", -1}, {"headlights:1", -1}, {"\"headlights\":0\n", -1},
        {"{\"other\":1,\"headlights\":2}", -1}, {"\0{\"headlights\":1}", 17}, {"{\"headlights\":0", -1},
        {key_cut, -1}, {digit_cut, -1}, {digit_last, -1}, {"{\"headlights\":0}{\"headlights\":1}", -1},
        {"{\"headlights\":0}\n", -1}, {"{\"headlights\":1}\n", -1}, {"{\"headlights\":-1}\n", -1},   /* nightPoll's */
    };
    const int ns = (int)(sizeof(schemes) / sizeof(schemes[0])), nl = (int)(sizeof(lights) / sizeof(lights[0]));
    for (int i = 0; i < ns; ++i)
        for (int j = 0; j < nl; ++j) {
            char what[64];
            snprintf(what, sizeof(what), "scheme %d, headlights %d", i, j);
            compare(schemes[i].s, text_len(&schemes[i]), lights[j].s, text_len(&lights[j]), what);
        }
    /* the classes reach all three answers */
    const int all_three = g_answers[0] && g_answers[1] && g_answers[2];

    /* random pairs: pieces of the words and the key, digits, signs, spaces, NULs; lengths up to past the buffer */
    static const char* const pieces[] = {"night", "day", "\"headlights\":", "0", "1", "9", "-", " ", "\n", "{", "}",
                                         "x", "\"", ":", "\0", "n", "d", "headlights"};
    const int np = (int)(sizeof(pieces) / sizeof(pieces[0]));
    unsigned seed = 12345;
    for (int k = 0; k < 20000; ++k) {
        char s[160], h[160];
        int sl = 0, hl = 0;
        for (int side = 0; side < 2; ++side) {
            char* const out = side ? h : s;
            int len = 0;
            seed = seed * 1103515245u + 12345u;
            const int parts = (int)(seed >> 16) % 14;
            for (int p = 0; p < parts; ++p) {
                seed = seed * 1103515245u + 12345u;
                const int which = (int)(seed >> 16) % np;
                const int pl = which == 14 ? 1 : (int)strlen(pieces[which]);
                if (len + pl > (int)sizeof(s))
                    break;
                memcpy(out + len, pieces[which], (size_t)pl);
                len += pl;
            }
            seed = seed * 1103515245u + 12345u;
            const int kind = (int)(seed >> 16) % 16;   /* now and then no file, or a folder */
            if (side)
                hl = kind == 0 ? FILE_NONE : kind == 1 ? FILE_DIR : len;
            else
                sl = kind == 0 ? FILE_NONE : kind == 1 ? FILE_DIR : len;
        }
        char what[32];
        snprintf(what, sizeof(what), "random pair %d", k);
        compare(s, sl, h, hl, what);
    }
    put(g_scheme, "", FILE_NONE);
    put(g_lights, "", FILE_NONE);

    /* the rule on text alone: the scheme first, the headlights only when it says neither */
    ++g_n;
    const int pure = nbt_day_night("night", "{\"headlights\":0}") == 1 && nbt_day_night("day", "{\"headlights\":1}") == 0 &&
                     nbt_day_night(0, "{\"headlights\":1}") == 1 && nbt_day_night("auto", "{\"headlights\":0}") == 0 &&
                     nbt_day_night(0, 0) == -1 && nbt_day_night("", "") == -1 && nbt_day_night("auto", 0) == -1;
    if (!pure) {
        ++g_bad;
        printf("FAIL the rule on text alone\n");
    }
    /* the files are the session's: the plugin's nightPoll writes nbt-aa-night, which stays at night when the ignition
     * takes the lights with it; nbt-aa-headlights is the lights themselves, not the phones' day or night */
    ++g_n;
    if (strcmp(NBT_DAY_NIGHT_HEADLIGHTS, "/fs/ram3/nbt-aa-night") ||
        strcmp(NBT_DAY_NIGHT_SCHEME, "/var/opt/hmi/data/rw/NbtAndroidAutoRT/color-scheme")) {
        ++g_bad;
        printf("FAIL the files are not the session's\n");
    }
    ++g_n;
    if (!all_three) {
        ++g_bad;
        printf("FAIL the classes do not reach day, night and unknown\n");
    }
    printf("day_night: %d checks, %d failed (answers over the classes and pairs: unknown %d, day %d, night %d)\n", g_n,
           g_bad, g_answers[0], g_answers[1], g_answers[2]);
    return g_bad ? 1 : 0;
}
