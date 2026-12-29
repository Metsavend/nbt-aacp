/* nbt_carplay host test: the car's position over iAP2 (cp_iap2.c with cp_location.c, cp_dr.c and cp_loc_feed.c).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 *   gcc -std=gnu99 -Wall -Wextra -pthread -Isrc/carplay src/carplay/test_iap2_location_host.c src/carplay/cp_iap2.c \
 *       src/carplay/cp_location.c src/carplay/cp_dr.c src/carplay/cp_loc_feed.c -DLOC_RAM='"/tmp/loc"' -lm \
 *       -DBT_TICK_DIR='"/tmp/loc/bt"' -o test_iap2_loc
 *   mkdir -p /tmp/loc && ./test_iap2_loc        (exit 0 = every check passed)
 *
 * Plays the iPhone on each kind of link against iap2_run(). With the setting off every byte we send (identification,
 * subscriptions, ...) must be what the code sent before the feature: the sums below were taken from it (commit 8b1b01e,
 * built with -DGOLDEN). With it on: the identification, 0xFFFA / 0xFFFC, 0xFFFB once a second, per link, and the
 * fallback when an iPhone rejects the identification.
 */
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "cp.h"
#include "cp_tel.h"

struct cp_options g_opt;
void input_media_key(unsigned code) { (void)code; }
volatile int g_stop;
static int g_failed, g_checks;

static void check(const char* what, int ok)
{
    ++g_checks;
    if (!ok) {
        printf("FAIL %s\n", what);
        g_failed = 1;
    }
}

/* ---- what cp_iap2.c and cp_loc_feed.c take from cp_util.c (which needs Mbed TLS) ---- */
static char g_said[200000];   /* the log */
static pthread_mutex_t g_say = PTHREAD_MUTEX_INITIALIZER;
void say(const char* fmt, ...)
{
    size_t n;
    va_list ap;
    pthread_mutex_lock(&g_say);
    n = strlen(g_said);
    va_start(ap, fmt);
    vsnprintf(g_said + n, sizeof(g_said) - n - 1, fmt, ap);
    va_end(ap);
    strcat(g_said, "\n");
    pthread_mutex_unlock(&g_say);
}
void hexdump(const char* w, const void* b, unsigned n) { (void)w; (void)b; (void)n; }
void cp_step(int rank, const char* fmt, ...) { (void)rank; (void)fmt; }
long long ms_now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}
void put16(unsigned char* p, unsigned v) { p[0] = (unsigned char)(v >> 8); p[1] = (unsigned char)v; }
void put32(unsigned char* p, unsigned v) { put16(p, v >> 16); put16(p + 2, v & 0xffff); }
unsigned get16(const unsigned char* p) { return (unsigned)p[0] << 8 | p[1]; }
unsigned get32(const unsigned char* p) { return get16(p) << 16 | get16(p + 2); }
int file_read(const char* path, void* buf, unsigned size)
{
    FILE* f;
    int n;
    f = fopen(path, "rb");
    if (!f)
        return -1;
    n = (int)fread(buf, 1, size, f);
    fclose(f);
    return n;
}
int file_write(const char* path, const void* d, unsigned n)
{
    FILE* f = strncmp(path, "/fs/", 4) ? fopen(path, "wb") : 0;
    if (!f)
        return -1;
    fwrite(d, 1, n, f);
    return fclose(f);
}
int state_read(const char* name, void* buf, unsigned size) { (void)name; (void)buf; (void)size; return -1; }
int state_write(const char* name, const void* d, unsigned n) { (void)name; (void)d; (void)n; return 0; }
static int g_bt_wait;   /* BT_WAIT_FLAG is there (nbt_knob asks the car for the last CarPlay phone) */
static const char* g_tick_then;   /* a tick file made when BT_WAIT_FLAG is set: the menu, while the phone is refused */
void flag_set(const char* path, const char* t)
{
    (void)t;
    g_bt_wait |= !strcmp(path, BT_WAIT_FLAG);
    if (g_tick_then && !strcmp(path, BT_WAIT_FLAG)) {
        FILE* f = fopen(g_tick_then, "w");
        if (f)
            fclose(f);
    }
}
void flag_clear(const char* path) { g_bt_wait &= strcmp(path, BT_WAIT_FLAG) != 0; }

/* ---- what cp_iap2.c calls in the other parts ---- */
void cp_reached(int step) { (void)step; }
int usb_gone(void) { return 0; }
int acp_cert(const unsigned char** c, unsigned* n) { *c = (const unsigned char*)"cert"; *n = 4; return 0; }
int acp_sign(const unsigned char* c, unsigned n, unsigned char* s, unsigned* sl) { (void)c; (void)n; s[0] = 1; *sl = 1; return 0; }
void airplay_tunnel_ready(void) {}
int airplay_event_backlog(void) { return 0; }   /* the iPhone answers at once here */
int airplay_sessions(void) { return 0; }
long long wifi_link_lease_ms(void) { return 0; }
static long long g_heard;   /* a station on our Wi-Fi heard then */
long long wifi_link_heard_ms(void) { return g_heard; }
void wifi_link_ask(void) {}
static int g_place = 1;   /* the iPhone keeps its place on our Wi-Fi */
void wifi_link_session(int on) { g_place = on; }
void mdns_reannounce(void) {}
void audio_track_changed(void) {}
void audio_set_playing(int p) { (void)p; }
void audio_call_state(int on) { (void)on; }
void tel_call_state(int st, int dir, const unsigned char* u, unsigned n) { (void)st; (void)dir; (void)u; (void)n; }

/* ---- the iPhone ---- */
struct phone {
    int mode;
    unsigned char in[65536];            /* for us to read */
    unsigned inn;
    unsigned char msgs[200000];         /* our control messages, one after the other */
    unsigned n;
    unsigned seq, theirs, step;
    int rejects;                        /* identifications to reject first */
    const unsigned char* refused;       /* the rejections' parameters */
    unsigned refused_n;
    const unsigned char* script;        /* sent after the authentication: one control message */
    unsigned script_n;
    const unsigned char* more[4];       /* ... then these, as script */
    unsigned more_n[4];
    long long until, stop_at;
    int stop_sent;
};

static void packet(struct phone* p, unsigned control, const unsigned char* d, unsigned n)
{
    unsigned char* f = p->in + p->inn;
    const unsigned len = 9 + (n ? n + 1 : 0);
    unsigned i, s = 0;
    f[0] = 0xff; f[1] = 0x5a;
    put16(f + 2, len);
    f[4] = (unsigned char)control;
    f[5] = (unsigned char)p->seq;
    f[6] = (unsigned char)p->theirs;
    f[7] = n && control == 0x40 ? 10 : 0;
    for (i = 0; i < 8; ++i)
        s += f[i];
    f[8] = (unsigned char)(0x100 - (s & 0xff));
    for (s = 0, i = 0; i < n; ++i)
        s += f[9 + i] = d[i];
    if (n)
        f[9 + n] = (unsigned char)(0x100 - (s & 0xff));
    p->inn += len;
}

static void message(struct phone* p, unsigned id, const unsigned char* d, unsigned n)
{
    unsigned char m[300];
    m[0] = m[1] = 0x40;
    put16(m + 2, n + 6);
    put16(m + 4, id);
    if (n)
        memcpy(m + 6, d, n);
    p->seq = (p->seq + 1) & 0xff;
    packet(p, 0x40, m, n + 6);
}

static int phone_write(void* ctx, const unsigned char* b, unsigned n)
{
    static const unsigned char syn[10] = {1, 40, 0xff, 0xff, 0, 0, 0, 0, 0, 0}, marker[6] = {0xff, 0x55, 2, 0, 0xee, 0x10};
    struct phone* p = (struct phone*)ctx;
    unsigned id;
    if (b[0] == 0xff && b[1] == 0x55) {
        memcpy(p->in + p->inn, marker, 6);
        p->inn += 6;
        return 0;
    }
    p->theirs = b[5];
    if (b[4] == 0x80) {
        p->seq = 7;
        packet(p, 0xc0, syn, 10);
        return 0;
    }
    if (n <= 9) {
        if (!p->step) {
            p->step = 1;
            packet(p, 0x40, 0, 0);
            message(p, 0x1d00, 0, 0);
        }
        return 0;
    }
    memcpy(p->msgs + p->n, b + 9, n - 10);
    p->n += n - 10;
    id = get16(b + 13);
    if (id == 0x1d01) {
        if (p->rejects-- > 0)
            message(p, 0x1d03, p->refused, p->refused_n);
        else {
            message(p, 0x1d02, 0, 0);
            message(p, 0xaa05, 0, 0);
        }
    } else if (id == 0x6800 && (p->script || p->more[0])) {
        unsigned i;
        if (p->script)
            message(p, p->script[0] << 8 | p->script[1], p->script + 2, p->script_n - 2);
        for (i = 0; i < 4 && p->more[i]; ++i)
            message(p, p->more[i][0] << 8 | p->more[i][1], p->more[i] + 2, p->more_n[i] - 2);
    } else
        packet(p, 0x40, 0, 0);
    return 0;
}

static int phone_read(void* ctx, unsigned char* b, unsigned n, unsigned ms)
{
    struct phone* p = (struct phone*)ctx;
    if (!p->inn) {
        if (ms_now() >= p->until)
            return -1;
        if (p->stop_at && ms_now() >= p->stop_at && !p->stop_sent) {
            p->stop_sent = 1;
            message(p, 0xfffc, 0, 0);
        } else {
            usleep((ms < 50 ? ms : 50) * 1000);
            return 0;
        }
    }
    if (n > p->inn)
        n = p->inn;
    memcpy(b, p->in, n);
    memmove(p->in, p->in + n, p->inn - n);
    p->inn -= n;
    return (int)n;
}

static struct iap2_carplay carplay(int wireless, int offer)
{
    struct iap2_carplay cp;
    memset(&cp, 0, sizeof(cp));
    cp.address = "fe80::1"; cp.port = 7000; cp.mac = "02:00:00:00:00:01"; cp.public_key = "ab"; cp.source_version = "1";
    cp.ncm_interface = 3; cp.wireless = wireless; cp.wireless_offer = offer; cp.bt_known = offer;
    memcpy(cp.bt_mac, "\x11\x22\x33\x44\x55\x66", 6);
    cp.ssid = "NBT"; cp.passphrase = "secret12"; cp.channel = 36; cp.security = 2;
    return cp;
}

static void* untick(void* path)   /* the menu, 1 s into a session */
{
    usleep(1000000);
    unlink((const char*)path);
    return 0;
}

static int run(struct phone* p, int mode, int offer, int ms)
{
    struct iap2_io io = {phone_write, phone_read, 0};
    struct iap2_carplay cp = carplay(mode != IAP2_WIRED, offer);
    io.ctx = p;
    p->mode = mode;
    p->until = ms_now() + ms;
    return iap2_run(&io, &cp, mode);
}

static unsigned sum(const struct phone* p)
{
    unsigned h = 2166136261u, i;
    for (i = 0; i < p->n; ++i)
        h = (h ^ p->msgs[i]) * 16777619u;
    return h;
}

static struct phone* fresh(void)
{
    static struct phone p[4];
    static unsigned k;
    memset(&p[k & 3], 0, sizeof(p[0]));
    return &p[k++ & 3];
}

static const struct { const char* name; int mode, offer, rejects; unsigned n, sum; } GOLD[] = {
#include "test_iap2_location_golden.h"
};

#define GOLDS (sizeof(GOLD) / sizeof(GOLD[0]))

#ifdef GOLDEN
int main(void)
{
    unsigned i;
    for (i = 0; i < GOLDS; ++i) {
        struct phone* p = fresh();
        p->rejects = GOLD[i].rejects;
        run(p, GOLD[i].mode, GOLD[i].offer, 400);
        fprintf(stderr, "    {\"%s\", %d, %d, %d, %u, 0x%08xu},\n", GOLD[i].name, GOLD[i].mode, GOLD[i].offer, GOLD[i].rejects,
               p->n, sum(p));
    }
    return 0;
}
#else

/* ---- with the setting on ---- */

static void text_file(const char* name, const char* text)
{
    char p[200];
    FILE* f;
    snprintf(p, sizeof(p), LOC_RAM "/%s", name);
    f = fopen(p, "w");
    if (f) {
        fputs(text, f);
        fclose(f);
    }
}

/* the car standing: a position written now, the speed 0, with or without the yaw rate */
static void car(int speed, int yaw)
{
    char b[200];
    unlink(LOC_RAM "/nbt-aa-vehicle");
    unlink(LOC_RAM "/nbt-aa-motion");
    text_file("nbt-aa-gps", "481173000 115166667 0 84400000 1 54540 1\n");
    if (speed) {
        snprintf(b, sizeof(b), "p %lld\ng %lld P\ns %lld 0\n", ms_now(), ms_now(), ms_now());
        text_file("nbt-aa-vehicle", b);
    }
    if (yaw) {
        snprintf(b, sizeof(b), "y %lld 20\n", ms_now());
        text_file("nbt-aa-motion", b);
    }
}

/* the k-th of our messages with that id: its parameters, *n their length */
static const unsigned char* sent(const struct phone* p, unsigned id, unsigned k, unsigned* n)
{
    unsigned a = 0;
    while (a + 6 <= p->n) {
        const unsigned len = get16(p->msgs + a + 2);
        if (get16(p->msgs + a + 4) == id && !k--) {
            *n = len - 6;
            return p->msgs + a + 6;
        }
        a += len;
    }
    return 0;
}

static unsigned count(const struct phone* p, unsigned id)
{
    unsigned k = 0, n;
    while (sent(p, id, k, &n))
        ++k;
    return k;
}

static const unsigned char* param(const unsigned char* p, unsigned n, unsigned id, unsigned* len)
{
    unsigned a = 0;
    while (p && a + 4 <= n) {
        if (get16(p + a + 2) == id) {
            *len = get16(p + a) - 4;
            return p + a + 4;
        }
        a += get16(p + a);
    }
    return 0;
}

static int lists(const unsigned char* id, unsigned n, unsigned param_id, unsigned msg)
{
    unsigned len = 0, i;
    const unsigned char* v = param(id, n, param_id, &len);
    for (i = 0; v && i + 1 < len; i += 2)
        if (get16(v + i) == msg)
            return 1;
    return 0;
}

/* the identification k: the location group's components as a bit mask (17 -> 1, 18 -> 2, 20 -> 8, 21 -> 16), 0 = none */
static unsigned offered(const struct phone* p, unsigned k)
{
    unsigned n = 0, len = 0, l2, i, r = 0;
    const unsigned char *id = sent(p, 0x1d01, k, &n), *g = param(id, n, 22, &len), *v;
    const int all = lists(id, n, 6, 0xfffb) && lists(id, n, 7, 0xfffa) && lists(id, n, 7, 0xfffc);
    const int any = lists(id, n, 6, 0xfffb) || lists(id, n, 7, 0xfffa) || lists(id, n, 7, 0xfffc);
    if (!g)
        return any ? 999 : 0;
    if (!all || !(v = param(g, len, 0, &l2)) || l2 != 2 || get16(v) || !(v = param(g, len, 1, &l2)) ||
        strcmp((const char*)v, "BMW NBT"))
        return 999;
    for (i = 17; i < 25; ++i)
        if ((v = param(g, len, i, &l2)) != 0) {
            if (l2)
                return 999;
            r |= 1u << (i - 17);
        }
    return r;
}

static const unsigned char ASK_ALL[] = {0xff, 0xfa, 0, 6, 0, 0, 0, 0, 0, 4, 0, 1, 0, 4, 0, 2, 0, 4, 0, 4, 0, 4, 0, 5,
                                        0, 8, 0x80, 1, 0, 0, 3, 0xe8};
static const unsigned char ASK_POSITION[] = {0xff, 0xfa, 0, 4, 0, 1, 0, 4, 0, 2};

static unsigned sentences(const struct phone* p, const char* start)
{
    unsigned k, n, len, r = 0;
    const unsigned char* m;
    for (k = 0; (m = sent(p, 0xfffb, k, &n)) != 0; ++k) {
        const unsigned char* s = param(m, n, 0, &len);
        if (s && len + 4 == n && s[len - 1] == 0 && s[len - 2] == '\n' && !strncmp((const char*)s, start, strlen(start)))
            ++r;
    }
    return r;
}

static void* other_link(void* arg)
{
    run((struct phone*)arg, IAP2_TUNNEL, 0, 2600);
    return 0;
}

int main(void)
{
    unsigned i;
    struct phone *p, *q;
    pthread_t t;
    char b[1000];
    unsetenv("NBT_CAR_GPS");
    mkdir(LOC_RAM, 0755);
    unlink(LOC_RAM "/nbt-aa-location-status");
    unlink(LOC_RAM "/nbt-aa-location-offset");
    car(1, 1);   /* the files there, the setting off */
    location_start();
    for (i = 0; i < GOLDS; ++i) {
        p = fresh();
        p->rejects = GOLD[i].rejects;
        p->script = ASK_ALL;
        p->script_n = sizeof(ASK_ALL);
        run(p, GOLD[i].mode, GOLD[i].offer, 1300);
        snprintf(b, sizeof(b), "off, %s: byte for byte as before", GOLD[i].name);
        check(b, p->n == GOLD[i].n && sum(p) == GOLD[i].sum);
    }
    location_poll();
    location_end();
    check("off: no file, no log", access(LOC_RAM "/nbt-aa-location-status", F_OK) != 0 && !strstr(g_said, "location"));

    setenv("NBT_CAR_GPS", "1", 1);
    location_start();
    check("on: the status file", access(LOC_RAM "/nbt-aa-location-status", F_OK) == 0);
    car(0, 0);
    p = fresh();
    run(p, IAP2_WIRED, 0, 300);
    check("no speed: GGA and RMC offered only", offered(p, 0) == 3);
    check("not asked: nothing sent", count(p, 0xfffb) == 0);
    car(1, 0);
    p = fresh();
    p->script = ASK_ALL;
    p->script_n = sizeof(ASK_ALL);
    run(p, IAP2_WIRED, 0, 3500);
    check("wired: the speed offered too", offered(p, 0) == 11);
    check("wired: GGA, RMC, PASCD once a second", sentences(p, "$GPGGA,") == 4 && sentences(p, "$GPRMC,") == 4 &&
                                                      sentences(p, "$PASCD,") == 4 && sentences(p, "$PAGCD,") == 0);
    check("one message per sentence", count(p, 0xfffb) == 12);
    check("route guidance and the rest still there", count(p, 0x5200) == 1 && count(p, 0x5000) == 1 && count(p, 0x4170) == 1);
    car(1, 1);
    p = fresh();
    p->script = ASK_POSITION;
    p->script_n = sizeof(ASK_POSITION);
    run(p, IAP2_BLUETOOTH, 0, 1500);
    check("the bridge board's Bluetooth: speed and yaw offered", offered(p, 0) == 27);
    check("Bluetooth: asked for the position only: no PASCD", sentences(p, "$GPGGA,") == 2 && count(p, 0xfffb) == 4);

    /* one link of a session only, the one that stays (DiPlay PR #157): the board's Bluetooth, the local mode's tunnel */
    p = fresh();
    p->script = ASK_ALL;
    p->script_n = sizeof(ASK_ALL);
    run(p, IAP2_TUNNEL, 0, 1300);
    check("the board: a tunnel as before the feature", p->n == GOLD[3].n && sum(p) == GOLD[3].sum);
    g_opt.wireless = g_opt.wireless_local = 1;
    p = fresh();
    p->script = ASK_ALL;
    p->script_n = sizeof(ASK_ALL);
    run(p, IAP2_BLUETOOTH, 0, 1300);
    check("local wireless: Bluetooth as before the feature, also when asked", p->n == GOLD[3].n && sum(p) == GOLD[3].sum);
    car(1, 1);
    p = fresh();
    p->script = ASK_ALL;
    p->script_n = sizeof(ASK_ALL);
    run(p, IAP2_TUNNEL, 0, 1500);
    check("local wireless: the tunnel offers and sends", offered(p, 0) == 27 && sentences(p, "$GPGGA,") == 2 &&
                                                             sentences(p, "$PASCD,") == 2);
    check("an iPhone's own request: 0 and the intervals are no sentences",
          strstr(g_said, "(components 0 1 2 4 5 0x8001, kinds 0x36)") != 0);

    /* per link: the wired one asks, the tunnel (at the same time) does not */
    car(1, 1);
    p = fresh();
    q = fresh();
    p->script = ASK_ALL;
    p->script_n = sizeof(ASK_ALL);
    p->stop_at = ms_now() + 1500;
    pthread_create(&t, 0, other_link, q);
    run(p, IAP2_WIRED, 0, 2600);
    pthread_join(t, 0);
    check("asked on one link: sent there only", count(q, 0xfffb) == 0 && offered(q, 0) == 27);
    check("stopped (fffc): no more", sentences(p, "$GPGGA,") == 2);

    /* the test offset's file */
    car(1, 0);
    text_file("nbt-aa-location-offset", "300\n");
    p = fresh();
    p->script = ASK_POSITION;
    p->script_n = sizeof(ASK_POSITION);
    run(p, IAP2_WIRED, 0, 700);
    unlink(LOC_RAM "/nbt-aa-location-offset");
    {
        unsigned n = 0;
        const unsigned char* m = sent(p, 0xfffb, 0, &n);
        check("the test offset: 300 m north", m && strstr((const char*)m + 4, ",4807.1999,N,") != 0);
    }
    check("the test offset is in the log", strstr(g_said, "TEST: positions go out 300 m north") != 0);

    /* an iPhone that rejects the identification: never worse than without the feature */
    car(1, 0);
    p = fresh();
    p->rejects = 1;
    run(p, IAP2_WIRED, 0, 300);
    check("rejected once: without the speed", count(p, 0x1d01) == 2 && offered(p, 1) == 3 && count(p, 0x4170) == 1);
    car(1, 0);
    p = fresh();
    p->rejects = 2;
    p->script = ASK_ALL;
    p->script_n = sizeof(ASK_ALL);
    run(p, IAP2_WIRED, 0, 1500);
    check("rejected twice: without the position, the rest kept", offered(p, 2) == 0 && count(p, 0x4170) == 1 &&
                                                                     count(p, 0xfffb) == 0);
    car(1, 0);
    p = fresh();
    p->rejects = 3;
    run(p, IAP2_WIRED, 0, 300);
    check("rejected three times: the basic one, CarPlay starts", count(p, 0x1d01) == 4 && count(p, 0x4170) == 0 &&
                                                                     count(p, 0x5200) == 1);
    {   /* an iPhone that says what it refuses */
        static const unsigned char lists_only[] = {0, 8, 0, 6, 0x41, 0x70, 0x41, 0x72, 0, 6, 0, 7, 0x41, 0x71};
        static const unsigned char group[] = {0, 8, 0, 22, 0, 4, 0, 21}, message_id[] = {0, 6, 0, 6, 0xff, 0xfb};
        static const unsigned char whole_list[] = {0, 4, 0, 6};
        car(1, 0);
        p = fresh();
        p->rejects = 1;
        p->refused = lists_only;
        p->refused_n = sizeof(lists_only);
        p->script = ASK_ALL;
        p->script_n = sizeof(ASK_ALL);
        run(p, IAP2_WIRED, 0, 1500);
        check("only the cluster's messages refused: those go, the position stays", count(p, 0x1d01) == 2 && offered(p, 1) == 11 &&
                                                                                      count(p, 0x4170) == 0 && sentences(p, "$GPGGA,") == 2);
        car(1, 0);
        p = fresh();
        p->rejects = 2;
        p->refused = lists_only;
        p->refused_n = sizeof(lists_only);
        run(p, IAP2_WIRED, 0, 300);
        check("refused again without them: then the position", count(p, 0x1d01) == 3 && offered(p, 1) == 11 && offered(p, 2) == 3 &&
                                                                    count(p, 0x5200) == 1);
        car(1, 0);
        p = fresh();
        p->rejects = 1;
        p->refused = group;
        p->refused_n = sizeof(group);
        run(p, IAP2_WIRED, 0, 300);
        check("the position's group refused: without the speed and yaw, the lists stay", offered(p, 1) == 3 && count(p, 0x4170) == 1);
        car(1, 0);
        p = fresh();
        p->rejects = 1;
        p->refused = message_id;
        p->refused_n = sizeof(message_id);
        run(p, IAP2_WIRED, 0, 300);
        check("its message refused: the same", offered(p, 1) == 3 && count(p, 0x4170) == 1);
        car(1, 0);
        p = fresh();
        p->rejects = 1;
        p->refused = whole_list;
        p->refused_n = sizeof(whole_list);
        run(p, IAP2_WIRED, 0, 300);
        check("a list as a whole refused: the position first", offered(p, 1) == 3 && count(p, 0x4170) == 1);
    }
    location_end();
    check("the status file goes", access(LOC_RAM "/nbt-aa-location-status", F_OK) != 0);
    check("no position in the log", !strstr(g_said, "4807") && !strstr(g_said, "4811") && !strstr(g_said, "48.11"));
    /* Bluetooth CarPlayStartSession retry / timeout decision */
    check("bt start: not held, nothing to send", !iap2_bt_start_now(90000, 0, 0, 0));
    check("bt start: held until 2 s after the iPhone is heard", !iap2_bt_start_now(4999, 1000, 3000, 2500) && iap2_bt_start_now(5000, 1000, 3000, 2500));
    check("bt start: not heard: after 15 s", !iap2_bt_start_now(15999, 1000, 0, 0) && iap2_bt_start_now(16000, 1000, 0, 0));
    check("bt start: its address from before it asked: at once when heard", !iap2_bt_start_now(1100, 1000, 0, 500) && iap2_bt_start_now(1200, 1000, 1200, 500));
    check("bt retry: nothing before first start", iap2_bt_start_retry(10000, 0, 0, 5000, 0, 0) == 0);
    check("bt retry: nothing once AirPlay is up", iap2_bt_start_retry(60000, 1000, 1000, 2000, 1, 1) == 0);
    check("bt retry: wait <3 s after DHCP lease", iap2_bt_start_retry(4999, 1000, 1000, 2000, 1, 0) == 0);
    check("bt retry: retry 3 s after DHCP finished after start", iap2_bt_start_retry(5000, 1000, 1000, 2000, 1, 0) == 1);
    check("bt retry: no immediate repeat after post-DHCP retry", iap2_bt_start_retry(6000, 1000, 5000, 2000, 2, 0) == 0);
    check("bt retry: periodic retry 10 s after last send", iap2_bt_start_retry(15000, 1000, 5000, 2000, 2, 0) == 1);
    check("bt retry: stop retrying after 4 sends until timeout", iap2_bt_start_retry(40000, 1000, 25000, 0, 4, 0) == 0);
    check("bt retry: timeout after 45 s without AirPlay", iap2_bt_start_retry(46000, 1000, 25000, 0, 4, 0) == -1);
    {   /* whose iPhone (owner 2026-12-21): only a phone ticked for wireless gets our Wi-Fi */
        static const unsigned char ask_wifi[] = {0x57, 0x02}, available[] = {0x43, 0x00};
        static unsigned char ids[3][12], as_text[6 + 18];
        static const char* const names[4] = {"a ticked", "one not ticked", "one ticked while it is refused",
                                             "one whose 4e0e has no address"};
        unsigned char a[6];
        int k, r[4];
        for (k = 0; k < 3; ++k) {   /* 4e0e: parameter 0, the address (made up) */
            static const unsigned char head[6] = {0x4e, 0x0e, 0, 10, 0, 0}, addr[5] = {0x02, 0x11, 0x22, 0x33, 0x44};
            memcpy(ids[k], head, 6);
            memcpy(ids[k] + 6, addr, 5);
            ids[k][11] = (unsigned char)(k + 1);
        }
        mkdir("/tmp/loc", 0755);
        mkdir(BT_TICK_DIR, 0755);
        unlink(BT_TICK_DIR "/021122334402.on");
        unlink(BT_TICK_DIR "/021122334403.on");
        fclose(fopen(BT_TICK_DIR "/021122334401.on", "w"));
        g_heard = 1LL << 50;   /* a station is on our Wi-Fi */
        g_opt.wireless = g_opt.wireless_local = 1;
        for (k = 0; k < 4; ++k) {
            static const unsigned char none[] = {0x4e, 0x0e, 0, 8, 0, 0, 1, 2};   /* parameter 0: 4 bytes */
            p = fresh();
            p->script = ask_wifi;
            p->script_n = sizeof(ask_wifi);
            p->more[0] = available;
            p->more_n[0] = sizeof(available);
            p->more[1] = k < 3 ? ids[k] : none;
            p->more_n[1] = k < 3 ? sizeof(ids[0]) : sizeof(none);
            g_bt_wait = 0;
            g_tick_then = k == 2 ? BT_TICK_DIR "/021122334403.on" : 0;
            r[k] = run(p, IAP2_BLUETOOTH, 0, k == 2 ? 5500 : 3300);
            g_tick_then = 0;
            snprintf(b, sizeof(b), "whose iPhone, %s phone: %u x 5703, %u x 4301, wait flag %d, %d", names[k],
                     count(p, 0x5703), count(p, 0x4301), g_bt_wait, r[k]);
            check(b, k == 1   ? !count(p, 0x5703) && !count(p, 0x4301) && g_bt_wait && r[k] < 0
                     : k == 2 ? count(p, 0x5703) == 1 && count(p, 0x4301) == 1 && !g_bt_wait && !r[k]
                              : count(p, 0x5703) == 2 && count(p, 0x4301) == 1 && !g_bt_wait && !r[k]);
        }
        check("whose iPhone: the log names the one not ticked", strstr(g_said, "02:11:22:33:44:02 (4e0e parameter 0, 6 bytes): not ticked") != 0);
        check("whose iPhone: ... and the one that cannot be told apart", strstr(g_said, "not told apart") != 0);
        p = fresh();   /* no 4e0e: the Wi-Fi 2 s after 5702 */
        p->script = ask_wifi;
        p->script_n = sizeof(ask_wifi);
        run(p, IAP2_BLUETOOTH, 0, 2600);
        check("whose iPhone: no 4e0e, the Wi-Fi after 2 s", count(p, 0x5703) == 1);
        /* the address as text (17 characters and a 0), as an iPhone may send it; the one not ticked, in the tunnel */
        memcpy(as_text, "\x4e\x0e\x00\x16\x00\x00", 6);
        memcpy(as_text + 6, "02:11:22:33:44:02", 18);
        p = fresh();
        p->script = ask_wifi;
        p->script_n = sizeof(ask_wifi);
        p->more[0] = as_text;
        p->more_n[0] = sizeof(as_text);
        g_stop = 0;
        run(p, IAP2_TUNNEL, 0, 3000);
        check("whose iPhone: not ticked, in the tunnel: no Wi-Fi, the session ends, its place is free",
              !count(p, 0x5703) && g_stop && !g_place);
        for (k = 0; k < 2; ++k) {   /* a ticked one in the tunnel: stays, and goes once unticked */
            pthread_t t;
            p = fresh();
            p->script = ask_wifi;
            p->script_n = sizeof(ask_wifi);
            p->more[0] = ids[0];
            p->more_n[0] = sizeof(ids[0]);
            g_stop = 0;
            g_place = 1;
            if (k)
                pthread_create(&t, 0, untick, (void*)(BT_TICK_DIR "/021122334401.on"));
            run(p, IAP2_TUNNEL, 0, 4000);
            if (k)
                pthread_join(t, 0);
            check(k ? "whose iPhone: unticked while its CarPlay runs: the session ends, its place is free"
                    : "whose iPhone: ticked, in the tunnel: the session stays", g_stop == k && g_place == !k);
        }
        g_stop = 0;
        g_opt.wireless = g_opt.wireless_local = 0;
        g_heard = 0;
        unlink(BT_TICK_DIR "/021122334403.on");
        check("bt address: 6 bytes", !iap2_bt_addr(ids[0] + 6, 6, a) && a[0] == 0x02 && a[5] == 1);
        check("bt address: as text", !iap2_bt_addr((const unsigned char*)"02:11:22:33:44:02", 17, a) && a[5] == 2 &&
                                         !iap2_bt_addr((const unsigned char*)"02:11:22:33:44:03", 18, a) && a[5] == 3);
        check("bt address: something else", iap2_bt_addr((const unsigned char*)"0123456789abcdef01234567", 24, a) < 0 &&
                                                iap2_bt_addr((const unsigned char*)"\x01\x02\x03\x04", 4, a) < 0);
    }
    printf("%d checks, %s\n", g_checks, g_failed ? "FAILED" : "all passed");
    return g_failed;
}
#endif
