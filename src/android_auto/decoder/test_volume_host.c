/* Host regression test of nbt_decoder.c's volume popup overlay repainting (vol_wipe / vol_restore / vol_blit).
 * SPDX-License-Identifier: GPL-3.0-only
 *
 *   gcc -std=gnu99 -Wall -Wextra -Wno-unused-function -fsanitize=address,undefined \
 *       -Isrc/android_auto/decoder/test_volume_stub -Isrc/android_auto/decoder/ffmpeg -Isrc/android_auto/decoder \
 *       src/android_auto/decoder/test_volume_host.c -lm -lpthread -ldl -o test_volume && ./test_volume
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

static uint8_t g_test_frame[1280 * 480];

static void reset_scene(int fw, int fh)
{
    memset(&g_sub, 0, sizeof(g_sub));
    memset(&g_vol, 0, sizeof(g_vol));
    memset(&g_panel, 0, sizeof(g_panel));
    memset(&g_fps, 0, sizeof(g_fps));
    memset(&g_notice, 0, sizeof(g_notice));
    memset(&g_lay, 0, sizeof(g_lay));
    memset(&g_win, 0, sizeof(g_win));
    memset(g_test_frame, 0, sizeof(g_test_frame));
    memset(g_fps_px, 0, sizeof(g_fps_px));
    g_notice_started = 0;
    g_mini = 0;
    g_sub.fw = fw;
    g_sub.fh = fh;
    g_sub.frame = g_test_frame;
    g_win.shown = 1;
    g_lay.bar = CP_NAVBAR_W;
    g_vol.seq = 0;
    g_vol.read_at = 1000000000LL; /* drive vol_policy animations without touching /fs/ram3 */
}

static uint8_t box_pattern(int row, int col)
{
    return (uint8_t)(0xf0 | (1 + ((row * 7 + col) % 9)));
}

static uint8_t fps_pattern(int row, int col)
{
    return (uint8_t)(0xe0 | (10 + ((row * 5 + col) % 6)));
}

static void place_box(int x, int y, int w, int h)
{
    g_sub.x = x;
    g_sub.y = y;
    g_panel.w = w;
    g_panel.h = h;
    for (int row = 0; row < h; ++row)
        for (int col = 0; col < w; ++col)
            g_sub.last[row * w + col] = box_pattern(row, col);
    g_sub.box_in = 1;
    sub_put(x, y, w, h, g_sub.last);
}

static void place_fps(void)
{
    for (int row = 0; row < FPS_H; ++row)
        for (int col = 0; col < FPS_W; ++col)
            g_fps_px[row * FPS_W + col] = fps_pattern(row, col);
    g_sub.fps_in = 1;
    sub_put(fps_x(), fps_y(), FPS_W, FPS_H, g_fps_px);
}

static int box_intact(void)
{
    for (int row = 0; row < g_panel.h; ++row)
        for (int col = 0; col < g_panel.w; ++col) {
            const int fy = g_sub.y + row, fx = g_sub.x + col;
            if (g_sub.frame[(size_t)fy * g_sub.fw + fx] != g_sub.last[row * g_panel.w + col])
                return 0;
        }
    return 1;
}

static int fps_intact(void)
{
    const int fx0 = fps_x(), fy0 = fps_y();
    for (int row = 0; row < FPS_H; ++row)
        for (int col = 0; col < FPS_W; ++col)
            if (g_sub.frame[(size_t)(fy0 + row) * g_sub.fw + (fx0 + col)] != g_fps_px[row * FPS_W + col])
                return 0;
    return 1;
}

static int frame_matches_layers(int with_box, int with_fps, int with_notice)
{
    const int fx0 = fps_x(), fy0 = fps_y();
    for (int row = 0; row < g_sub.fh; ++row)
        for (int col = 0; col < g_sub.fw; ++col) {
            uint8_t expect = 0;
            if (with_box && row >= g_sub.y && row < g_sub.y + g_panel.h &&
                col >= g_sub.x && col < g_sub.x + g_panel.w)
                expect = g_sub.last[(row - g_sub.y) * g_panel.w + (col - g_sub.x)];
            if (with_fps && row >= fy0 && row < fy0 + FPS_H && col >= fx0 && col < fx0 + FPS_W)
                expect = g_fps_px[(row - fy0) * FPS_W + (col - fx0)];
            if (with_notice && row >= g_notice.y && row < g_notice.y + g_notice.h &&
                col >= g_notice.x && col < g_notice.x + g_notice.w) {
                const uint8_t np = g_notice.px[(row - g_notice.y) * g_notice.w + (col - g_notice.x)];
                if (np)
                    expect = np;
            }
            if (g_sub.frame[(size_t)row * g_sub.fw + col] != expect)
                return 0;
        }
    return 1;
}

static void start_pill(long long t0, int level)
{
    g_vol.pill = 1;
    g_vol.level = level;
    g_vol.max = 100;
    g_vol.muted = 0;
    g_vol.type = 1;
    const int fill = (level * PILL_BAR_W + 50) / 100;
    g_vol.disp_fill = fill * 16;
    g_vol.fade = 1;
    g_vol.until = t0;
    pill_draw(fill, level, 0, 1);
}

static void test_pill_restores_trip_box(void)
{
    reset_scene(1280, 480);
    g_vol.pill = 1;
    const int px = vol_x();
    /* Place a trip box intersecting the top-left rounded corner and lower half of the pill. */
    place_box(px - 4, PILL_Y_TARGET - 2, 24, PILL_H + 10);

    const long long t0 = 1000;
    start_pill(t0, 62);
    /* Slide-in starts at PILL_Y_START (-24), clipping negative rows while touching top of box. */
    vol_policy(t0);
    check("pill slide-in starts off-top and active", g_sub.vol_in && g_vol.drawn_y == PILL_Y_START);

    /* Reach hold position at PILL_Y_TARGET. */
    vol_policy(t0 + PILL_IN_MS);
    check("pill reaches hold target", g_sub.vol_in && g_vol.fade == 2 && g_vol.drawn_y == PILL_Y_TARGET);
    /* Top-left corner of pill bounding box is transparent (0 in g_vol_px), so trip box shows through. */
    check("pill corner pixel is transparent", g_vol_px[0] == 0);
    check("pill transparent corner preserves trip box underneath",
          g_sub.frame[(size_t)PILL_Y_TARGET * g_sub.fw + px] ==
              box_pattern(PILL_Y_TARGET - g_sub.y, px - g_sub.x));
    /* Center of pill covers the trip box. */
    check("pill opaque interior draws over trip box",
          g_sub.frame[(size_t)(PILL_Y_TARGET + PILL_H / 2) * g_sub.fw + (px + 10)] ==
              g_vol_px[(PILL_H / 2) * PILL_W + 10]);

    /* Begin slide-out and step mid-retraction: bottom rows exposed again must be restored already. */
    const long long leave = t0 + PILL_IN_MS + PILL_SHOW_MS;
    vol_policy(leave);
    vol_policy(leave + 140);
    check("pill sliding out moves up", g_sub.vol_in && g_vol.fade == 3 && g_vol.drawn_y < PILL_Y_TARGET);
    const int exposed_row = PILL_Y_TARGET + PILL_H - 1;
    check("trip box row uncovered during slide-out is restored immediately",
          g_sub.frame[(size_t)exposed_row * g_sub.fw + (px + 6)] ==
              box_pattern(exposed_row - g_sub.y, (px + 6) - g_sub.x));

    /* Finish dismissal. */
    vol_policy(leave + PILL_OUT_MS);
    check("pill dismissed cleanly", !g_sub.vol_in && g_vol.fade == 0);
    check("trip box restored pixel-exact after pill dismissal", frame_matches_layers(1, 0, 0));
}

static void test_pill_restores_fps_in_split_screen(void)
{
    /* In 800x480 split screen with 140 px CarPlay bar, FPS (x=152..384, y=12..46) overlaps pill (x=282..658, y=14..62). */
    reset_scene(800, 480);
    g_vol.pill = 1;
    check("split-screen FPS and pill genuinely overlap", fps_x() + FPS_W > vol_x() && fps_y() < PILL_Y_TARGET + PILL_H);
    place_fps();

    const long long t0 = 2000;
    start_pill(t0, 40);
    vol_policy(t0);
    vol_policy(t0 + PILL_IN_MS / 2);
    vol_policy(t0 + PILL_IN_MS);
    vol_policy(t0 + PILL_IN_MS + PILL_SHOW_MS);
    vol_policy(t0 + PILL_IN_MS + PILL_SHOW_MS + PILL_OUT_MS);
    check("pill dismissed in split screen", !g_sub.vol_in);
    check("split-screen FPS restored pixel-exact after pill", fps_intact() && frame_matches_layers(0, 1, 0));
}

static void test_both_layers_and_mid_animation_clear(void)
{
    reset_scene(800, 480);
    g_vol.pill = 1;
    place_box(vol_x() + PILL_W - 20, PILL_Y_TARGET + 10, 32, 40);
    place_fps();

    const long long t0 = 3000;
    start_pill(t0, 80);
    vol_policy(t0 + PILL_IN_MS);
    check("pill active over both layers", g_sub.vol_in);
    /* Style toggle or novolume calls vol_clear() mid-hold. */
    vol_clear();
    check("mid-animation vol_clear restores both box and FPS",
          !g_sub.vol_in && box_intact() && fps_intact() && frame_matches_layers(1, 1, 0));

    /* Calling vol_clear() again while inactive must not force an unnecessary upload. */
    g_sub.upload = 0;
    vol_clear();
    check("vol_clear while inactive does not dirty upload", g_sub.upload == 0);
}

static void test_notice_stays_on_top_across_vol_clear(void)
{
    reset_scene(1280, 480);
    g_vol.pill = 1;
    const int px = vol_x();
    place_box(px + 20, PILL_Y_TARGET + 4, 40, 40);

    static uint8_t notice_buf[24 * 16];
    g_notice.x = px + 30;
    g_notice.y = PILL_Y_TARGET + 10;
    g_notice.w = 24;
    g_notice.h = 16;
    g_notice.px = notice_buf;
    for (int i = 0; i < g_notice.w * g_notice.h; ++i)
        g_notice.px[i] = 0xf0; /* opaque notice text/panel marker */
    g_notice.px[0] = 0;        /* transparent notice corner */
    g_sub.notice_in = 1;
    g_notice_started = 1;
    notice_on_top();

    const long long t0 = 4000;
    start_pill(t0, 50);
    vol_policy(t0 + PILL_IN_MS);
    check("notice pixel stays on top of pill",
          g_sub.frame[(size_t)(g_notice.y + 4) * g_sub.fw + (g_notice.x + 4)] == 0xf0);

    /* Direct vol_clear() (as from settings_poll / layout_poll) restores box and keeps notice on top. */
    vol_clear();
    check("vol_clear restores box under notice and keeps notice on top", frame_matches_layers(1, 0, 1));

    /* vol_put_rect with alpha15 <= 0 also wipes cleanly and keeps notice on top. */
    vol_put_rect(px, PILL_Y_TARGET, PILL_W, PILL_H, g_vol_px, 15);
    notice_on_top();
    vol_put_rect(px, PILL_Y_TARGET, PILL_W, PILL_H, g_vol_px, 0);
    check("vol_put_rect alpha=0 restores box and keeps notice on top", !g_sub.vol_in && frame_matches_layers(1, 0, 1));
}

static void test_stock_bmw_fade_preserves_and_restores_trip_box(void)
{
    reset_scene(1280, 480);
    g_vol.pill = 0;
    const int vx = vol_x(), vy = vol_y();
    /* Overlap stock popup's rounded top-left corner and interior. */
    place_box(vx - 2, vy - 2, 32, 32);

    vol_draw(55, 100, 0, 1);
    vol_put_rect(vx, vy, VOL_W, VOL_H, g_vol_px, 15);
    g_vol.until = 5000;
    g_vol.fade = 0;
    check("stock corner pixel is transparent", g_vol_px[0] == 0);
    check("stock transparent corner preserves trip box",
          g_sub.frame[(size_t)vy * g_sub.fw + vx] == box_pattern(vy - g_sub.y, vx - g_sub.x));

    /* Step through stock fade-out: transparent corners and faded-out pixels must never erase the box. */
    for (int dt = 50; dt < VOL_FADE_MS; dt += 50) {
        vol_policy(5000 + dt);
        check("stock fade step preserves trip box at rounded corner",
              g_sub.frame[(size_t)vy * g_sub.fw + vx] == box_pattern(vy - g_sub.y, vx - g_sub.x));
    }
    vol_policy(5000 + VOL_FADE_MS);
    check("stock popup dismissed cleanly", !g_sub.vol_in);
    check("trip box restored pixel-exact after stock fade", frame_matches_layers(1, 0, 0));
}

static void test_upstream_palettes_preserved(void)
{
    reset_scene(1280, 480);
    uint8_t stock_pal[48], pill_pal[48], expect_pill[3], expect_stock[3];
    g_vol.pill = 0;
    sub_palette_make(stock_pal);
    g_vol.pill = 1;
    sub_palette_make(pill_pal);
    sub_ycrcb(g_vol_rgb[0][0], g_vol_rgb[0][1], g_vol_rgb[0][2], expect_stock);
    sub_ycrcb(g_vol_pill_rgb[0][0], g_vol_pill_rgb[0][1], g_vol_pill_rgb[0][2], expect_pill);
    check("stock palette uses upstream g_vol_rgb", memcmp(stock_pal + 3 * VOL_DARK, expect_stock, 3) == 0);
    check("pill palette uses upstream g_vol_pill_rgb", memcmp(pill_pal + 3 * VOL_DARK, expect_pill, 3) == 0);
}

int main(void)
{
    test_pill_restores_trip_box();
    test_pill_restores_fps_in_split_screen();
    test_both_layers_and_mid_animation_clear();
    test_notice_stays_on_top_across_vol_clear();
    test_stock_bmw_fade_preserves_and_restores_trip_box();
    test_upstream_palettes_preserved();
    printf("%d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
