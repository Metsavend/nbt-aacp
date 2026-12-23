/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 * overlay_host.c - emulator only: the BMW NBT Emulator's Windows renderer (nbt-glhost-v2) lays the overlay picture
 * from the guest (record 200, overlay_guest.c) over every frame it publishes, and publishes the last frame again
 * when only the overlay changed (an idle iDrive draws no frames). scripts/emulator.py builds it into a copy of the
 * renderer and hooks glh_overlay_* into its validator and record loop.
 *
 * The phone's picture from ChairPlay (the emulator has no phone and no video decoder): record 201 from the guest
 * (overlay_guest.c) says whether nbt_decoder would show the picture now, and in which window. While it would, a thread
 * fetches ChairPlay's latest CarPlay picture (GET /api/frame, I420, patches/chairplay/0002) from 127.0.0.1:7529
 * or NBT_CHAIRPLAY (host[:port], build_all.py --chairplay: ChairPlay on another PC), scales it into that window over iDrive's frame (under the overlay) and publishes the frame.
 * Record 202 is a line nbt_knob wrote for the session; another thread turns it into ChairPlay's buttons
 * (POST /api/control), as nbt_carplay's cp_input.c turns it into the iPhone's. No ChairPlay: nothing is shown, the
 * lines are dropped.
 */
#include "glh.h"
#include <ws2tcpip.h>
#include <stdio.h>
#include <stdlib.h>

static struct {
    int visible, x, y, w, h;
    uint8_t *px;                /* w*h*4 RGBA, rows top-down, straight alpha */
    size_t px_cap;
    uint8_t *clean;             /* the last frame as read back (bottom-up), without the overlay */
    size_t clean_cap;
    int fw, fh, have_clean;
    uint8_t *scratch;           /* buffer handed to the publisher (it may exchange it for its own) */
    size_t scratch_cap;
    unsigned records;
} O;

/* the phone's picture (record 201 and the frame thread) */
static struct {
    CRITICAL_SECTION lock;      /* O, F's picture and the publication, between the GL thread and the frame thread */
    CONDITION_VARIABLE changed;
    volatile int ready;
    int visible, x, y, w, h;
    uint8_t *rgba;              /* w*h*4, rows top-down, the last picture scaled into the window */
    size_t rgba_cap;
    int have;                   /* rgba holds a picture for this window */
    const char *path;           /* the renderer's frame path, as the GL thread last gave it */
    uint8_t *scratch;
    size_t scratch_cap;
} F;

int glh_overlay_validate(const uint8_t *p, uint32_t len)
{
    if (len < 24) return 0;
    uint32_t w = rd_u32(p + 16), h = rd_u32(p + 20);
    if (w > 4096 || h > 4096) return 0;
    return 24ull + (unsigned long long)w * h * 4ull == (unsigned long long)len;
}

static void compose_phone(uint8_t *rgba, int fw, int fh)
{
    if (!F.visible || !F.have) return;
    for (int r = 0; r < F.h; r++) {
        int sy = F.y + r;
        if (sy < 0 || sy >= fh) continue;
        uint8_t *dst = rgba + (size_t)(fh - 1 - sy) * (size_t)fw * 4;
        int x0 = F.x < 0 ? 0 : F.x, x1 = F.x + F.w > fw ? fw : F.x + F.w;
        const uint8_t *src = F.rgba + ((size_t)r * F.w + (size_t)(x0 - F.x)) * 4;
        if (x1 > x0 && F.visible != 2) memcpy(dst + (size_t)x0 * 4, src, (size_t)(x1 - x0) * 4);
        else for (int x = x0; x < x1; x++, src += 4) {   /* behind iDrive's window: through its frame's alpha */
            uint8_t *d = dst + (size_t)x * 4;
            for (int k = 0; k < 3; k++) d[k] = (uint8_t)((d[k] * d[3] + src[k] * (255u - d[3]) + 127u) / 255u);
        }
    }
}

/* the phone's picture, then the overlay "over" a bottom-up RGBA frame */
static void compose(uint8_t *rgba, int fw, int fh)
{
    compose_phone(rgba, fw, fh);
    if (!O.visible || O.w <= 0 || O.h <= 0) return;
    for (int r = 0; r < O.h; r++) {
        int sy = O.y + r;
        if (sy < 0 || sy >= fh) continue;
        uint8_t *dst = rgba + (size_t)(fh - 1 - sy) * (size_t)fw * 4;
        const uint8_t *src = O.px + (size_t)r * (size_t)O.w * 4;
        for (int c = 0; c < O.w; c++) {
            int sx = O.x + c;
            unsigned a = src[c * 4 + 3];
            if (sx < 0 || sx >= fw || !a) continue;
            uint8_t *d = dst + (size_t)sx * 4;
            for (int k = 0; k < 3; k++) d[k] = (uint8_t)((src[c * 4 + k] * a + d[k] * (255u - a) + 127u) / 255u);
        }
    }
}

static int reserve(uint8_t **buf, size_t *cap, size_t need)
{
    if (*cap >= need) return 1;
    uint8_t *nb = (uint8_t *)realloc(*buf, need);
    if (!nb) return 0;
    *buf = nb;
    *cap = need;
    return 1;
}

/* in place of glh_publish_async for the main target's frame */
static void phone_init(void);

void glh_overlay_frame(uint8_t **pixels, int w, int h, const char *path)
{
    phone_init();
    EnterCriticalSection(&F.lock);
    F.path = path;
    size_t n = (size_t)w * (size_t)h * 4;
    if (reserve(&O.clean, &O.clean_cap, n)) {
        memcpy(O.clean, *pixels, n);
        O.fw = w;
        O.fh = h;
        O.have_clean = 1;
    }
    compose(*pixels, w, h);
    glh_publish_async(pixels, w, h, path);
    LeaveCriticalSection(&F.lock);
}

/* the last clean frame with the picture and the overlay, published again (caller holds F.lock) */
static void republish(const char *path)
{
    if (!O.have_clean || !path) return;
    size_t fn = (size_t)O.fw * (size_t)O.fh * 4;
    if (!reserve(&O.scratch, &O.scratch_cap, fn)) return;
    memcpy(O.scratch, O.clean, fn);
    compose(O.scratch, O.fw, O.fh);
    glh_publish_async(&O.scratch, O.fw, O.fh, path);
    O.scratch_cap = fn;   /* the publisher handed back a buffer of exactly this size */
}

void glh_overlay_record(const uint8_t *p, uint32_t len, const char *path)
{
    phone_init();
    EnterCriticalSection(&F.lock);
    int was = O.visible;
    O.visible = rd_u32(p + 4) != 0;
    O.x = rd_i32(p + 8);
    O.y = rd_i32(p + 12);
    O.w = (int)rd_u32(p + 16);
    O.h = (int)rd_u32(p + 20);
    size_t n = (size_t)O.w * (size_t)O.h * 4;
    if (!reserve(&O.px, &O.px_cap, n)) O.visible = 0;
    else {
        memcpy(O.px, p + 24, n);
        if (++O.records <= 3 || was != O.visible)
            glh_log("glhost: overlay seq=%u visible=%d %dx%d at %d,%d", rd_u32(p), O.visible, O.w, O.h, O.x, O.y);
        republish(path);
    }
    LeaveCriticalSection(&F.lock);
}

/* ------------------------------------------------------------------ ChairPlay */
/* ChairPlay's host and port: NBT_CHAIRPLAY "host[:port]", else 127.0.0.1:7529 */
static char cp_host[128] = "127.0.0.1";
static int cp_port = 7529;

static void chairplay_address(void)
{
    const char *e = getenv("NBT_CHAIRPLAY");
    if (!e || !*e || strlen(e) >= sizeof cp_host) return;
    strcpy(cp_host, e);
    char *colon = strrchr(cp_host, ':');
    if (colon) {
        int p = atoi(colon + 1);
        if (p > 0 && p < 65536) cp_port = p;
        *colon = 0;
    }
}

/* one HTTP exchange with ChairPlay; the body into *body (malloc'd, *len bytes). The status, -1 when
 * there was no answer. Headers X-Width / X-Height / X-Seq into hdr[0..2] when given. */
static int http(const char *request, size_t request_len, uint8_t **body, size_t *len, long long *hdr, int timeout_ms)
{
    *body = NULL;
    *len = 0;
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return -1;
    DWORD t = (DWORD)timeout_ms;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&t, sizeof t);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&t, sizeof t);
    struct addrinfo hints, *found = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    char port[8];
    snprintf(port, sizeof port, "%d", cp_port);
    int status = -1;
    size_t cap = 65536, got = 0;
    uint8_t *buf = (uint8_t *)malloc(cap);
    int connected = getaddrinfo(cp_host, port, &hints, &found) == 0 && found &&
                    connect(s, found->ai_addr, (int)found->ai_addrlen) == 0;
    if (found) freeaddrinfo(found);
    if (!buf || !connected || send(s, request, (int)request_len, 0) != (int)request_len)
        goto done;
    for (;;) {
        if (got == cap) {
            uint8_t *nb = (uint8_t *)realloc(buf, cap * 2);
            if (!nb) goto done;
            buf = nb;
            cap *= 2;
        }
        int r = recv(s, (char *)buf + got, (int)(cap - got), 0);
        if (r <= 0) break;
        got += (size_t)r;
    }
    uint8_t *end = NULL;
    for (size_t i = 3; i < got; i++)
        if (!memcmp(buf + i - 3, "\r\n\r\n", 4)) { end = buf + i + 1; break; }
    if (!end || got < 12 || memcmp(buf, "HTTP/1.", 7)) goto done;
    status = atoi((const char *)buf + 9);
    if (hdr) {
        static const char *names[3] = {"\r\nX-Width:", "\r\nX-Height:", "\r\nX-Seq:"};
        for (int k = 0; k < 3; k++) {
            hdr[k] = -1;
            size_t nl = strlen(names[k]);
            for (uint8_t *q = buf; q + nl < end; q++)
                if (!_strnicmp((const char *)q, names[k], nl)) { hdr[k] = _atoi64((const char *)q + nl); break; }
        }
    }
    *len = got - (size_t)(end - buf);
    memmove(buf, end, *len);
    *body = buf;
    buf = NULL;
done:
    free(buf);
    closesocket(s);
    return status;
}

/* BT.601 studio range, as the iPhone sends it */
static inline uint8_t clamp8(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }

/* I420 of sw x sh scaled (nearest) into F.rgba, F.w x F.h; caller holds F.lock */
static void to_window(const uint8_t *i420, int sw, int sh)
{
    if (!reserve(&F.rgba, &F.rgba_cap, (size_t)F.w * F.h * 4)) return;
    const uint8_t *Y = i420, *U = i420 + (size_t)sw * sh, *V = U + (size_t)((sw + 1) / 2) * ((sh + 1) / 2);
    int cw = (sw + 1) / 2;
    for (int r = 0; r < F.h; r++) {
        int sy = (int)((long long)r * sh / F.h);
        uint8_t *d = F.rgba + (size_t)r * F.w * 4;
        for (int c = 0; c < F.w; c++) {
            int sx = (int)((long long)c * sw / F.w);
            int y = (Y[(size_t)sy * sw + sx] - 16) * 298, u = U[(size_t)(sy / 2) * cw + sx / 2] - 128,
                v = V[(size_t)(sy / 2) * cw + sx / 2] - 128;
            d[0] = clamp8((y + 409 * v + 128) >> 8);
            d[1] = clamp8((y - 100 * u - 208 * v + 128) >> 8);
            d[2] = clamp8((y + 516 * u + 128) >> 8);
            d[3] = 255;
            d += 4;
        }
    }
    F.have = 1;
}

static DWORD WINAPI frame_main(LPVOID arg)
{
    (void)arg;
    long long seq = 0;
    int failures = 0;
    char request[200];
    int rl = snprintf(request, sizeof request, "GET /api/frame?after=%%lld&wait=1000 HTTP/1.1\r\nHost: %s:%d\r\n"
                      "Connection: close\r\n\r\n", cp_host, cp_port);
    (void)rl;
    for (;;) {
        EnterCriticalSection(&F.lock);
        while (!F.visible) SleepConditionVariableCS(&F.changed, &F.lock, INFINITE);   /* hidden: no CPU */
        LeaveCriticalSection(&F.lock);
        char line[240];
        int n = snprintf(line, sizeof line, request, seq);
        uint8_t *body;
        size_t len;
        long long hdr[3];
        int status = http(line, (size_t)n, &body, &len, hdr, 3000);
        if (status == 200 && hdr[0] > 0 && hdr[1] > 0 && hdr[0] <= 4096 && hdr[1] <= 4096 &&
            len >= (size_t)(hdr[0] * hdr[1] + 2 * ((hdr[0] + 1) / 2) * ((hdr[1] + 1) / 2))) {
            if (failures || !seq) glh_log("glhost: ChairPlay picture %lldx%lld", hdr[0], hdr[1]);
            failures = 0;
            seq = hdr[2];
            EnterCriticalSection(&F.lock);
            if (F.visible) {
                to_window(body, (int)hdr[0], (int)hdr[1]);
                republish(F.path);
            }
            LeaveCriticalSection(&F.lock);
        } else if (status != 204) {
            if (!failures++) glh_log("glhost: no picture from ChairPlay at %s:%d (status %d): retrying every 2 s",
                                     cp_host, cp_port, status);
            seq = 0;
            Sleep(2000);
        }
        free(body);
    }
    return 0;
}

/* ------------------------------------------------------------------ nbt_knob's lines -> ChairPlay's buttons */
#define INPUT_RING 64
static struct {
    CRITICAL_SECTION lock;
    CONDITION_VARIABLE changed;
    char line[INPUT_RING][64];
    unsigned head, tail;
} I;

static void control(const char *action, int down)
{
    char json[96], req[400];
    int jl = snprintf(json, sizeof json, "{\"action\":\"%s\",\"down\":%s}", action, down ? "true" : "false");
    int n = snprintf(req, sizeof req, "POST /api/control HTTP/1.1\r\nHost: %s:%d\r\nContent-Type: application/json"
                     "\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s", cp_host, cp_port, jl, json);
    uint8_t *body;
    size_t len;
    int status = http(req, (size_t)n, &body, &len, NULL, 1000);
    if (status != 200) glh_log("glhost: ChairPlay %s %s: status %d", action, down ? "down" : "up", status);
    free(body);
}

/* nbt_knob's Android keycodes as cp_input.c takes them */
static const char *key_action(long code)
{
    switch (code) {
    case 19: return "knob.up";
    case 20: return "knob.down";
    case 21: return "knob.left";
    case 22: return "knob.right";
    case 23: return "select";
    case 4: return "back";
    case 3: return "home";
    case 85: case 126: case 127: return "media.playpause";
    case 87: return "media.next";
    case 88: return "media.previous";
    case 84: return "siri";
    case 5: return "call.answer";
    case 6: return "call.end";
    default: return NULL;
    }
}

static DWORD WINAPI input_main(LPVOID arg)
{
    (void)arg;
    for (;;) {
        char line[64];
        EnterCriticalSection(&I.lock);
        while (I.head == I.tail) SleepConditionVariableCS(&I.changed, &I.lock, INFINITE);
        memcpy(line, I.line[I.tail % INPUT_RING], sizeof line);
        I.tail++;
        LeaveCriticalSection(&I.lock);
        char kind = 0;
        long code = 0, value = 0;
        if (sscanf(line, "%c %ld %ld", &kind, &code, &value) != 3) continue;
        if (kind == 'R' && code == 65536) {
            const char *a = value > 0 ? "knob.next" : "knob.previous";
            for (long i = value > 0 ? value : -value; i > 0; i--) { control(a, 1); control(a, 0); }
        } else if (kind == 'K' && key_action(code)) {
            control(key_action(code), value != 0);
        } else {
            glh_log("glhost: %s: no ChairPlay button for it", line);
        }
    }
    return 0;
}

static void phone_init(void)
{
    static volatile LONG once;
    if (InterlockedCompareExchange(&once, 1, 0) != 0) {
        while (!F.ready) Sleep(1);
        return;
    }
    WSADATA w;
    WSAStartup(MAKEWORD(2, 2), &w);
    chairplay_address();
    glh_log("glhost: ChairPlay at %s:%d", cp_host, cp_port);
    InitializeCriticalSection(&F.lock);
    InitializeConditionVariable(&F.changed);
    InitializeCriticalSection(&I.lock);
    InitializeConditionVariable(&I.changed);
    HANDLE a = CreateThread(NULL, 0, frame_main, NULL, 0, NULL), b = CreateThread(NULL, 0, input_main, NULL, 0, NULL);
    if (a) CloseHandle(a);
    if (b) CloseHandle(b);
    F.ready = 1;
}

/* record 201: u32 visible, i32 x, y, u32 w, h */
void glh_phone_record(const uint8_t *p, uint32_t len, const char *path)
{
    (void)len;
    phone_init();
    EnterCriticalSection(&F.lock);
    int visible = (int)rd_u32(p), x = rd_i32(p + 4), y = rd_i32(p + 8), w = (int)rd_u32(p + 12), h = (int)rd_u32(p + 16);
    if (w != F.w || h != F.h || x != F.x || y != F.y) F.have = 0;   /* a picture for another window */
    F.x = x;
    F.y = y;
    F.w = w;
    F.h = h;
    F.visible = visible;
    if (path) F.path = path;
    glh_log("glhost: phone picture %s, window %dx%d at %d,%d", visible == 2 ? "behind iDrive's" : visible ? "shown" : "hidden", w, h, x, y);
    WakeAllConditionVariable(&F.changed);
    republish(F.path);
    LeaveCriticalSection(&F.lock);
}

/* record 202: one of nbt_knob's lines */
void glh_input_record(const uint8_t *p, uint32_t len)
{
    phone_init();
    EnterCriticalSection(&I.lock);
    if (I.head - I.tail < INPUT_RING) {
        char *d = I.line[I.head++ % INPUT_RING];
        memcpy(d, p, len);
        d[len] = 0;
        WakeAllConditionVariable(&I.changed);
    }
    LeaveCriticalSection(&I.lock);
}
