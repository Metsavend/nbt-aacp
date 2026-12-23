/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 * overlay_guest.c - emulator only: an overlay window for the BMW NBT Emulator's guest GL library (libnbtgl.so,
 * preloaded into HmiMain3D). scripts/emulator.py compiles it into the emulator's library, next to its own sources.
 *
 * In the car the stability notice (nbt_decoder.c) is our video window in front of iDrive's (until 2026-12-07 in the
 * NBT project, its main-menu badge). The emulator has no window system: it shows HmiMain3D's frames only. Here a
 * program in the guest (nbt_decoder --notice-to) writes its picture to OVL_PATH, and a thread in
 * HmiMain3D's process (started on its first eglSwapBuffers) sends it to the emulator's Windows renderer as record
 * OVL_OP, which lays it over iDrive's frame (overlay_host.c).
 *
 * OVL_PATH: 32-byte header (u32 magic "NBTO", seq, visible, x, y, w, h, reserved; x/y = top left on the display, in
 * pixels) and w*h*4 bytes RGBA, rows top-down, straight alpha. The writer replaces the file with rename(), so a read
 * never sees half a picture. No file: the overlay is hidden.
 *
 * Record OVL_OP payload: u32 seq, visible, i32 x, y, u32 w, h, then the pixels.
 *
 * The phone's picture from ChairPlay (overlay_host.c): every PHONE_POLL loops the thread works out what the car's
 * nbt_decoder would show, as it reads it: a session (/fs/ram3/nbt-aa-state "state=running"), our page on screen
 * (no /fs/ram3/nbt-aa-hidden, once the plugin has written it) and the window of the Layout setting (mini-screen 1200 wide at x 40, split800 800 wide,
 * else 1280), and whether that window is behind iDrive's (/fs/ram3/nbt-aa-behind: visible 2), and sends it as record PHONE_OP (u32 visible, i32 x, y, u32 w, h) when it changes. And it reads the
 * lines nbt_knob writes for the session (INPUT_FIFO, "R 65536 <delta>" / "K <keycode> <1|0>", made here: the emulator
 * runs no session program) and sends each as record INPUT_OP (its bytes, no newline).
 */
#include "nbt_guest.h"

NBT_IMPORT int open(const char *path, int oflag, ...);
NBT_IMPORT int mkdir(const char *path, unsigned mode);
NBT_IMPORT int mkfifo(const char *path, unsigned mode);

#define OVL_PATH "/fs/ram3/nbt-overlay.bin"
#define OVL_MAGIC 0x4f54424eu
#define OVL_OP 200u
#define OVL_MAX_W 1280u
#define OVL_MAX_H 480u
#define OVL_POLL_US 15000u
#define PHONE_OP 201u
#define INPUT_OP 202u
#define PHONE_POLL 7u          /* loops: about 100 ms */
#define INPUT_RETRY 70u        /* loops between attempts to make / open the FIFO: about 1 s */
#define INPUT_DIR "/fs/ram3/nbt-aa-native"
#define INPUT_FIFO INPUT_DIR "/input.fifo"
#define RT_DIR "/var/opt/hmi/data/rw/NbtAndroidAutoRT"
#define Q_O_RDWR 2             /* QNX <fcntl.h> */
#define Q_O_NONBLOCK 0200

static volatile int g_ovl_started;

static int read_full(int fd, void *dst, uint32_t n)
{
    uint8_t *p = (uint8_t *)dst;
    while (n) {
        int r = read(fd, p, n);
        if (r <= 0) return -1;
        p += r;
        n -= (uint32_t)r;
    }
    return 0;
}

static void send_overlay(uint32_t seq, uint32_t visible, int32_t x, int32_t y, uint32_t w, uint32_t h,
                         const uint8_t *px)
{
    nbt_thread *t = nbt_self();
    uint32_t n = w * h * 4u;
    nbt_rec_begin(t, OVL_OP, 24u + n);
    nbt_rec_u32(t, seq);
    nbt_rec_u32(t, visible);
    nbt_rec_i32(t, x);
    nbt_rec_i32(t, y);
    nbt_rec_u32(t, w);
    nbt_rec_u32(t, h);
    if (n) nbt_rec_bytes(t, px, n);
    nbt_rec_send(t);
    nbt_flush_if_ready();
}

static int exists(const char *path)
{
    int fd = open(path, 0);
    if (fd < 0) return 0;
    close(fd);
    return 1;
}

static int state_running(void)
{
    char b[200];
    int fd = open("/fs/ram3/nbt-aa-state", 0);
    if (fd < 0) return 0;
    int n = read(fd, b, sizeof b - 1);
    close(fd);
    if (n <= 0) return 0;
    b[n] = 0;
    for (const char *p = b; *p; p++) {
        const char *k = "state=running", *q = p;
        while (*k && *q == *k) { q++; k++; }
        if (!*k) return 1;
    }
    return 0;
}

/* what nbt_decoder would show: sent when it changes (and the first time) */
static void phone_poll(void)
{
    static int32_t last[5] = {-1, -1, -1, -1, -1};
    int32_t x = 0, w = 1280;
    if (exists(RT_DIR "/mini-screen")) { x = 40; w = 1200; }
    else if (exists(RT_DIR "/split800")) w = 800;
    /* the emulator's session "runs" from the start; in the car the plugin has written the flag (on its start)
     * before any session: so nothing until it has been there once */
    static int plugin;
    const int hidden = exists("/fs/ram3/nbt-aa-hidden");
    plugin |= hidden;
    const int behind = exists("/fs/ram3/nbt-aa-behind");
    int32_t now[5] = {!plugin || (hidden && !behind) || !state_running() ? 0 : behind ? 2 : 1, x, 0, w, 480};
    int same = 1;
    for (int i = 0; i < 5; i++) same &= now[i] == last[i];
    if (same) return;
    for (int i = 0; i < 5; i++) last[i] = now[i];
    nbt_thread *t = nbt_self();
    nbt_rec_begin(t, PHONE_OP, 20u);
    nbt_rec_u32(t, (uint32_t)now[0]);
    nbt_rec_i32(t, now[1]);
    nbt_rec_i32(t, now[2]);
    nbt_rec_u32(t, (uint32_t)now[3]);
    nbt_rec_u32(t, (uint32_t)now[4]);
    nbt_rec_send(t);
    nbt_flush_if_ready();
    NBT_LOG("NBT_PHONE picture %s, window %dx%d at %d,%d\n", now[0] == 2 ? "behind iDrive's" : now[0] ? "shown" : "hidden", (int)w, 480, (int)x, 0);
}

/* nbt_knob's lines, each to the renderer */
static void input_poll(uint32_t loop)
{
    static int fd = -1;
    static char line[64];
    static uint32_t used, sent;
    if (fd < 0) {
        if (loop % INPUT_RETRY) return;
        mkdir(INPUT_DIR, 0777);
        mkfifo(INPUT_FIFO, 0666);   /* EEXIST when it is there */
        fd = open(INPUT_FIFO, Q_O_RDWR | Q_O_NONBLOCK);   /* read and write: no end of file while nbt_knob restarts */
        if (fd >= 0) NBT_LOG("NBT_PHONE reading %s\n", INPUT_FIFO);
        return;
    }
    char b[256];
    int n;
    while ((n = read(fd, b, sizeof b)) > 0) {
        for (int i = 0; i < n; i++) {
            if (b[i] != '\n') {
                if (used < sizeof line) line[used++] = b[i];
                continue;
            }
            if (used && used < sizeof line) {
                nbt_thread *t = nbt_self();
                nbt_rec_begin(t, INPUT_OP, used);
                nbt_rec_bytes(t, line, used);
                nbt_rec_send(t);
                nbt_flush_if_ready();
                if (++sent <= 5) NBT_LOG("NBT_PHONE input %.*s\n", (int)used, line);
            }
            used = 0;
        }
    }
}

static void *overlay_main(void *arg)
{
    (void)arg;
    uint8_t *px = 0;
    uint32_t cap = 0, last_seq = 0, sent = 0;
    int shown = 0;   /* the renderer has a picture from us */
    for (uint32_t loop = 0;; loop++) {
        usleep(OVL_POLL_US);
        input_poll(loop);
        if (loop % PHONE_POLL == 0) phone_poll();
        int fd = open(OVL_PATH, 0);
        if (fd < 0) {
            if (shown) {
                send_overlay(last_seq + 1u, 0, 0, 0, 0, 0, 0);
                shown = 0;
                NBT_LOG("NBT_OVERLAY hidden (no file)\n");
            }
            continue;
        }
        uint32_t h[8];
        if (read_full(fd, h, sizeof h) != 0 || h[0] != OVL_MAGIC || (shown && h[1] == last_seq) ||
            h[5] > OVL_MAX_W || h[6] > OVL_MAX_H) {
            close(fd);
            continue;
        }
        uint32_t n = h[5] * h[6] * 4u;
        if (n > cap) {
            uint8_t *nb = (uint8_t *)realloc(px, n);
            if (!nb) { close(fd); continue; }
            px = nb;
            cap = n;
        }
        int ok = n == 0 || read_full(fd, px, n) == 0;
        close(fd);
        if (!ok) continue;
        send_overlay(h[1], h[2], (int32_t)h[3], (int32_t)h[4], h[5], h[6], px);
        last_seq = h[1];
        shown = 1;
        if (++sent <= 3 || (sent & (sent - 1)) == 0)
            NBT_LOG("NBT_OVERLAY sent seq=%u visible=%u %ux%u at %d,%d (%u pictures)\n", h[1], h[2], h[5], h[6],
                    (int)h[3], (int)h[4], sent);
    }
    return 0;
}

void nbt_overlay_start(void)
{
    if (g_ovl_started || !__sync_bool_compare_and_swap(&g_ovl_started, 0, 1)) return;
    qnx_pthread_t thread;
    if (pthread_create(&thread, 0, overlay_main, 0) != 0) {
        NBT_LOG("NBT_OVERLAY thread failed\n");
        return;
    }
    NBT_LOG("NBT_OVERLAY thread started, watching %s\n", OVL_PATH);
}
