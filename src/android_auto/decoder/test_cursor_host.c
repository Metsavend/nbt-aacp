/* Host test of nbt_decoder.c's touchpad cursor (cursor_policy, cursor_lay): in the picture only for the upload, whole
 * overlays after it, gliding, gone when it should be.
 * SPDX-License-Identifier: GPL-3.0-only
 *
 *   gcc -std=gnu99 -Wall -Wextra -Wno-unused-function -U_FORTIFY_SOURCE -fsanitize=address,undefined \
 *       -Isrc/android_auto/decoder/test_volume_stub -Isrc/android_auto/decoder/ffmpeg -Isrc/android_auto/decoder \
 *       src/android_auto/decoder/test_cursor_host.c -lm -lpthread -ldl -lrt -o test_cursor && ./test_cursor [picture.pgm]
 */
#define main decoder_main
#include "nbt_decoder.c"
#undef main

static int g_bad, g_n;
static void check(const char* what, int ok)
{
    ++g_n;
    if (!ok) {
        ++g_bad;
        printf("FAIL %s\n", what);
    }
}

static uint8_t g_pixels[1280 * 480], g_before[1280 * 480];

/* the pixels the upload has more or other than the frame; the frame as before afterwards */
static int laid(void)
{
    int n = 0;
    memcpy(g_before, g_pixels, sizeof(g_pixels));
    cursor_lay(1);
    for (size_t i = 0; i < sizeof(g_pixels); ++i)
        n += g_pixels[i] != g_before[i];
    cursor_lay(0);
    check("the frame as it was", !memcmp(g_pixels, g_before, sizeof(g_pixels)));
    return n;
}

int main(int argc, char** argv)
{
    uint32_t word = 0;
    long long t = 100000;
    memset(&g_win, 0, sizeof(g_win));
    g_win.shown = 1;
    g_carplay = 0;
    g_sub.fw = 1280;
    g_sub.fh = 480;
    g_sub.frame = g_pixels;
    g_cur.word = &word;
    cursor_policy(t);
    check("nothing at first", !g_sub.cur_in && !g_sub.upload && !laid());
    word = nbt_cursor_word(NBT_CURSOR_SHOWN, 640, 240);
    cursor_policy(t += 20);
    check("shown at once in the middle", g_sub.cur_in && g_sub.upload && g_cur.x == 640 && g_cur.y == 240 && laid() > 1200);
    g_sub.upload = 0;
    cursor_policy(t += 40);
    check("still: no upload", !g_sub.upload && !g_cur_moving);
    word = nbt_cursor_word(NBT_CURSOR_SHOWN, 740, 200);
    cursor_policy(t += 40);
    check("glides", g_cur.x > 680 && g_cur.x < 740 && g_cur.y < 240 && g_cur.y > 200 && g_cur_moving);
    for (int i = 0; i < 8; ++i)
        cursor_policy(t += 40);
    check("arrives", g_cur.x == 740 && g_cur.y == 200 && !g_cur_moving);
    word = nbt_cursor_word(NBT_CURSOR_PRESSED, 900, 210);
    cursor_policy(t += 5);
    check("pushed: at once at its place, smaller", g_cur.x == 900 && g_cur.y == 210 && laid() < 1000);
    for (int i = 0; i < 4; ++i) {
        word = nbt_cursor_word(NBT_CURSOR_PRESSED, i & 1 ? 1279 : 0, i & 2 ? 479 : 0);
        cursor_policy(t += 40);
        check("a corner", laid() > 100);
    }
    /* over the trip box and a popup */
    memset(g_pixels, 11 << 4 | 1, 1280 * 200);
    memset(g_pixels + 1280 * 200, 14 << 4 | 12, 1280 * 40);
    word = nbt_cursor_word(NBT_CURSOR_SHOWN, 640, 100);
    for (int i = 0; i < 20; ++i)
        cursor_policy(t += 40);
    check("over the box: lighter, not a hole", laid() > 1000);
    cursor_lay(1);
    {
        const uint8_t p = g_pixels[100 * 1280 + 640];
        check("mixed with the box", (p >> 4) >= 11 && (p & 15) > 1 && (p & 15) < 9);
    }
    cursor_lay(0);
    word = nbt_cursor_word(NBT_CURSOR_SHOWN, 640, 220);
    for (int i = 0; i < 20; ++i)
        cursor_policy(t += 40);
    check("over the popup: its rim", laid() > 50);
    g_carplay = 1;
    cursor_policy(t += 40);
    check("over CarPlay too", g_sub.cur_in && laid());
    g_carplay = 0;
    cursor_policy(t += 40);
    g_win.shown = 0;
    g_sub.upload = 0;
    cursor_policy(t += 40);
    check("not with the window hidden, taken out", !g_sub.cur_in && g_sub.upload);
    g_win.shown = 1;
    word = 0;
    g_sub.upload = 0;
    cursor_policy(t += 40);
    check("gone, nothing more to do", !g_sub.cur_in && !g_sub.upload);
    if (argc > 1) {   /* what it looks like: light, dark and mid backgrounds, plain and pushed */
        FILE* f = fopen(argv[1], "wb");
        memset(g_pixels, 0, sizeof(g_pixels));
        fprintf(f, "P5\n480 160\n255\n");
        static uint8_t out[160 * 480];
        for (int k = 0; k < 6; ++k) {
            const int bg = k % 3 == 0 ? 20 : k % 3 == 1 ? 128 : 240;
            g_cur.look = k < 3 ? NBT_CURSOR_SHOWN : NBT_CURSOR_PRESSED;
            g_cur.x = g_cur.y = 40;
            g_sub.cur_in = 1;
            cursor_lay(1);
            for (int y = 0; y < 80; ++y)
                for (int x = 0; x < 160; ++x) {
                    const uint8_t p = g_pixels[y * 1280 + x];
                    const int a = p >> 4, v = p ? ((p & 15) - 1) * 255 / 8 : 0;
                    out[((k / 3) * 80 + y) * 480 + (k % 3) * 160 + x] = (uint8_t)((v * a + bg * (15 - a)) / 15);
                }
            cursor_lay(0);
        }
        fwrite(out, 1, sizeof(out), f);
        fclose(f);
    }
    printf("%d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
