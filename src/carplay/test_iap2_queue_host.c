/* nbt_carplay host test: the iPhone's play queue over iAP2 (cp_queue.h, and its use in cp_iap2.c).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 the NBT Android Auto contributors
 *
 *   gcc -std=gnu99 -Wall -Wextra -pthread -Isrc/carplay src/carplay/test_iap2_queue_host.c src/carplay/cp_location.c \
 *       src/carplay/cp_dr.c src/carplay/cp_loc_feed.c -lm -o test_iap2_queue
 *   mkdir -p /tmp/nbt-tests/queue && ./test_iap2_queue        (exit 0 = every check passed; LOG=1 prints the log)
 *
 * Plays the iPhone against iap2_run(), as test_iap2_location_host.c does. The messages are made up after the sources
 * named in cp_queue.h: they show that the code does what those say, not that an iPhone does. All songs are made up.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#define TEST_DIR "/tmp/nbt-tests/queue/"
#define QUEUE_RAM TEST_DIR
#define QUEUE_ANSWER_MS 400
#define QUEUE_AGAIN_MS 300
#define QUEUE_HOLD_MS 600
#define QUEUE_RETRY_MS 800
#define QUEUE_BUILD_MS 700
#define NUDGE_MS 60
#define NUDGE_ANSWER_MS 300
#define QUEUE_FILL_MS 200
#define QUEUE_SONG_MS 1
#define QUEUE_SLACK_MS 100
#define QUEUE_START_MS 60
#include "cp_iap2.c"

#define COUNT(t) (sizeof(t) / sizeof((t)[0]))

struct cp_options g_opt;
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

/* ---- what cp_iap2.c takes from the other parts ---- */
static char g_said[400000];
void say(const char* fmt, ...)
{
    const size_t n = strlen(g_said);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_said + n, sizeof(g_said) - n - 1, fmt, ap);
    va_end(ap);
    strcat(g_said, "\n");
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
    FILE* f = fopen(path, "rb");
    int n;
    if (!f)
        return -1;
    n = (int)fread(buf, 1, size, f);
    fclose(f);
    return n;
}
static char g_now[400];   /* nbt-cp-nowplaying as written last, */
static int g_blinks;      /* ... and how often without a title */
int file_write(const char* path, const void* d, unsigned n)
{
    FILE* f = strncmp(path, "/fs/", 4) ? fopen(path, "wb") : 0;
    if (!strcmp(path, "/fs/ram3/nbt-cp-nowplaying"))
        g_blinks += *(const char*)d == '\n', snprintf(g_now, sizeof(g_now), "%.*s", (int)n, (const char*)d);
    if (!f)
        return -1;
    fwrite(d, 1, n, f);
    return fclose(f);
}
int state_read(const char* name, void* buf, unsigned size) { (void)name; (void)buf; (void)size; return -1; }
int state_write(const char* name, const void* d, unsigned n) { (void)name; (void)d; (void)n; return 0; }
void flag_set(const char* path, const char* t)
{
    if (!strncmp(path, TEST_DIR, strlen(TEST_DIR)))
        file_write(path, t ? t : "", t ? (unsigned)strlen(t) : 0);
}
void flag_clear(const char* path) { if (!strncmp(path, TEST_DIR, strlen(TEST_DIR))) unlink(path); }
void cp_reached(int step) { (void)step; }
int usb_gone(void) { return 0; }
int acp_cert(const unsigned char** c, unsigned* n) { *c = (const unsigned char*)"cert"; *n = 4; return 0; }
int acp_sign(const unsigned char* c, unsigned n, unsigned char* s, unsigned* sl) { (void)c; (void)n; s[0] = 1; *sl = 1; return 0; }
void airplay_tunnel_ready(void) {}
int airplay_event_backlog(void) { return 0; }
int airplay_sessions(void) { return 0; }
long long wifi_link_lease_ms(void) { return 0; }
long long wifi_link_heard_ms(void) { return 0; }
void wifi_link_ask(void) {}
void wifi_link_session(int on) { (void)on; }
void mdns_reannounce(void) {}
void audio_track_changed(void) {}
static int g_stops;   /* the music taken as stopped */
void audio_set_playing(int p) { g_stops += !p; }
void audio_call_state(int on) { (void)on; }
void tel_call_state(int st, int dir, const unsigned char* u, unsigned n) { (void)st; (void)dir; (void)u; (void)n; }

/* ---- made-up queues ---- */
struct queue { unsigned count, start, songs; int flat, bare, no_start; const char* fmt; };
static const struct queue Q25 = {25, 0, 25, 0, 0, 0, 0};

static const char* title_of(const struct queue* q, unsigned index)
{
    static char t[4000];
    snprintf(t, sizeof(t), q && q->fmt ? q->fmt : "Song %u", index);
    return t;
}

static unsigned g_file_count;   /* the list's own count where it is not the queue's length: a car's is the songs in it */

/* the list file (type 6): count, first, a group per song (flat: all songs in one group, as one reader takes it) */
static unsigned char* made_list(const struct queue* q, unsigned* n)
{
    unsigned char* b = (unsigned char*)malloc(64 + q->songs * 4100u);
    static unsigned char g[70000];
    unsigned at, gn = 0, i;
    at = prm_u32(b, 0, 0, g_file_count ? g_file_count : q->count);
    if (!q->no_start)
        at = prm_u32(b, at, 1, q->start);
    for (i = 0; i < q->songs; ++i) {
        const unsigned char id[8] = {1, 2, 3, 4, 5, 6, (unsigned char)(i >> 8), (unsigned char)i};
        if (!q->flat)
            gn = 0;
        gn = prm(g, gn, 0, id, 8);
        if (!q->bare) {
            gn = prm_str(g, gn, 1, title_of(q, q->start + i));
            gn = prm_str(g, gn, 12, "Artist");
        }
        if (!q->flat || i + 1 == q->songs)
            at = prm(b, at, 2, g, gn);
    }
    *n = at;
    return b;
}

/* ---- the iPhone ---- */
struct sent { unsigned id, n; unsigned char* p; };
struct phone {
    unsigned char in[400000];
    unsigned inn, seq, theirs, up;
    struct sent sent[200];   /* our messages; id 1 = a datagram of session 12 */
    unsigned n;
    int rejects;             /* identifications to reject first ... */
    const unsigned char* refused;   /* ... with these parameters */
    unsigned refused_n;
    int silent;              /* no 5001 after the request for the queue */
    int blank;               /* a request is answered as a car's iPhone does: empty and stopped, then the song, no list */
    const char* app;         /* the bundle id told, */
    int repeat;              /* ... the repeat setting, */
    int presses;             /* ... repeat pressed so often; */
    int deaf;                /* ... it does not answer to that; */
    unsigned loads;          /* ... the queue is loaded at this press (0: never) */
    int lost;                /* ... this press gets lost (0: none); */
    int at_once;             /* ... the settings between are not told */
    int length_alone;        /* ... the queue's length is told and no list made, until the next request */
    int windowed;            /* the list has the songs asked for and no more, from the first or (5003) around the song */
    unsigned rows, from;
    struct queue w;
    int plain;               /* ... or one without the queue's fields */
    int mute;                /* no 5001 at all */
    const struct queue* q;   /* sent once asked for, 0: the app has none */
    unsigned playing, file_id;
    long long until;
    void (*step)(struct phone*, int);   /* once nothing is on its way any more: 0, 1, 2, ... */
    int steps;
    unsigned char* out;      /* the file on its way */
    unsigned out_n, out_at;
    int started, whole;
};

static void packet(struct phone* p, unsigned control, unsigned session, const unsigned char* d, unsigned n)
{
    unsigned char* f = p->in + p->inn;
    const unsigned len = 9 + (n ? n + 1 : 0);
    if (p->inn + len > sizeof(p->in)) {
        check("the test's buffer", 0);
        return;
    }
    f[0] = 0xff; f[1] = 0x5a;
    put16(f + 2, len);
    f[4] = (unsigned char)control;
    f[5] = (unsigned char)p->seq;
    f[6] = (unsigned char)p->theirs;
    f[7] = (unsigned char)session;
    f[8] = csum(f, 8);
    if (n) {
        memcpy(f + 9, d, n);
        f[9 + n] = csum(d, n);
    }
    p->inn += len;
}

static void message(struct phone* p, unsigned id, const unsigned char* d, unsigned n)
{
    unsigned char m[5100];
    m[0] = m[1] = 0x40;
    put16(m + 2, n + 6);
    put16(m + 4, id);
    if (n)
        memcpy(m + 6, d, n);
    p->seq = (p->seq + 1) & 0xff;
    packet(p, 0x40, CONTROL, m, n + 6);
}

static void datagram(struct phone* p, unsigned id, unsigned op, const unsigned char* d, unsigned n)
{
    unsigned char m[2100];
    m[0] = (unsigned char)id;
    m[1] = (unsigned char)op;
    if (n)
        memcpy(m + 2, d, n);
    p->seq = (p->seq + 1) & 0xff;
    packet(p, 0x40, FILES, m, n + 2);
}

/* a file transfer's setup: id, op, size u64, type u16 */
static void setup_of(unsigned char* s, unsigned id, unsigned long long size, unsigned type)
{
    s[0] = (unsigned char)id;
    s[1] = QF_SETUP;
    put32(s + 2, (unsigned)(size >> 32));
    put32(s + 6, (unsigned)size);
    put16(s + 10, type);
}
static void setup(struct phone* p, unsigned id, unsigned long long size)
{
    unsigned char s[12];
    setup_of(s, id, size, QT_ITEMS);
    datagram(p, id, QF_SETUP, s + 2, 10);
}

/* NowPlayingUpdate: the song and its place; list 1 / 0: attribute 14; -1: without it */
static void state(struct phone* p, const char* title, unsigned index, unsigned count, int list, unsigned st)
{
    unsigned char b[5000], g[4900];
    unsigned gn = prm_str(g, 0, 1, title), at = prm(b, 0, 0, g, gn);
    gn = prm_u8(g, 0, 0, st);
    gn = prm_u32(g, gn, 2, index);
    gn = prm_u32(g, gn, 3, count);
    if (list >= 0)
        gn = prm_u8(g, gn, 14, (unsigned)list);
    if (p->app && title[0]) {
        gn = prm_u8(g, gn, 6, (unsigned)p->repeat);
        gn = prm_str(g, gn, 16, p->app);
    }
    at = prm(b, at, 1, g, gn);
    message(p, 0x5001, b, at);
}
static void queue_out(struct phone* p, const struct queue* q, unsigned index);
static struct phone* g_phone;
static void playing(struct phone* p, const char* title, unsigned index, unsigned count, int list);
/* repeat pressed: off, all, the song, off; the Music app then names the queue's length and the list comes (car 2026-12-28) */
void input_media_key(unsigned code)
{
    static const int NEXT[] = {2, 0, 1};
    struct phone* p = g_phone;
    unsigned char b[64], g[60];
    unsigned gn;
    if (code != 7 || !p)
        return;
    ++p->presses;
    if (p->deaf || p->presses == p->lost)
        return;
    p->repeat = NEXT[p->repeat];
    gn = prm_u8(g, 0, 6, (unsigned)p->repeat);
    if (!p->at_once)
        message(p, 0x5001, b, prm(b, 0, 1, g, gn));
    if (p->loads && (unsigned)p->presses >= p->loads) {
        if (p->length_alone)
            playing(p, title_of(p->q, p->playing), p->playing, p->q->count, -1);
        else
            queue_out(p, p->q, p->playing);
    }
}

static void playing(struct phone* p, const char* title, unsigned index, unsigned count, int list)
{
    state(p, title, index, count, list, 1);
}

/* the queue as an iPhone would send it: the update that says there is a list, the file's setup; its data after our start */
static void queue_out(struct phone* p, const struct queue* q, unsigned index)
{
    free(p->out);
    p->q = q;
    p->playing = index;
    p->w = *q;
    if (p->windowed && p->rows && p->rows < q->count) {
        p->w.start = p->from;
        p->w.songs = p->rows;
    }
    p->out = made_list(&p->w, &p->out_n);
    p->out_at = 0;
    p->started = p->whole = 0;
    p->file_id = p->file_id ? p->file_id + 1 : 0x81;
    playing(p, title_of(q, index), index, q->count, 1);
    setup(p, p->file_id, p->out_n);
}

static int phone_write(void* ctx, const unsigned char* b, unsigned n)
{
    static const unsigned char syn[10] = {1, 40, 0xff, 0xff, 0, 0, 0, 0, 0, 0}, marker[6] = {0xff, 0x55, 2, 0, 0xee, 0x10};
    struct phone* p = (struct phone*)ctx;
    struct sent* s = &p->sent[p->n];
    if (b[0] == 0xff && b[1] == 0x55) {
        memcpy(p->in + p->inn, marker, 6);
        p->inn += 6;
        return 0;
    }
    p->theirs = b[5];
    if (b[4] == 0x80) {
        p->seq = 7;
        packet(p, 0xc0, 0, syn, 10);
        return 0;
    }
    if (n <= 9) {
        if (!p->up) {
            p->up = 1;
            packet(p, 0x40, 0, 0, 0);
            message(p, 0x1d00, 0, 0);
        }
        return 0;
    }
    if (p->n == COUNT(p->sent))
        return 0;
    ++p->n;
    s->id = b[7] == FILES ? 1 : get16(b + 13);
    s->n = b[7] == FILES ? n - 10 : n - 16;
    s->p = (unsigned char*)malloc(s->n + 1);
    memcpy(s->p, b + (b[7] == FILES ? 9 : 15), s->n);
    if (s->id == 1) {
        packet(p, 0x40, 0, 0, 0);
        if (s->n == 2 && s->p[0] == p->file_id && s->p[1] == QF_START)
            p->started = 1;
        if (s->n == 2 && s->p[0] == p->file_id && s->p[1] == QF_SUCCESS)
            p->whole = 1;
    } else if (s->id == 0x1d01) {
        if (p->rejects-- > 0)
            message(p, 0x1d03, p->refused, p->refused_n);
        else {
            message(p, 0x1d02, 0, 0);
            message(p, 0xaa05, 0, 0);
        }
    } else if (s->id == 0x5000) {
        unsigned len, l2;
        const unsigned char* g = prm_find(s->p, s->n, 1, &len);
        const int queue = prm_find(g, len, 14, &l2) != 0;
        const unsigned char* rows = prm_find(g, len, 17, &l2);
        packet(p, 0x40, 0, 0, 0);
        p->rows = rows ? get32(rows) : 0;
        p->from = 0;
        if (queue && p->blank) {
            state(p, "", 0xffffffff, 0, 0, 0);
            if (p->blank == 1)
                playing(p, "Chapter 1", 4, 25, 0);
            if (p->blank == 3)
                queue_out(p, p->q, p->playing);
            return 0;
        }
        if (p->mute || (queue && p->silent))
            return 0;
        if (queue && p->q && !p->plain)
            queue_out(p, p->q, p->playing);
        else
            playing(p, title_of(p->q, p->playing), p->playing, p->q ? p->q->count : 0, queue && !p->plain ? 0 : -1);
    } else if (s->id == 0x5003 && p->windowed && s->n == 8 && s->p[3] == 2) {
        packet(p, 0x40, 0, 0, 0);
        p->from = p->playing < p->rows / 2 ? 0 : p->playing - p->rows / 2;
        if (p->from + p->rows > p->q->count)
            p->from = p->q->count - p->rows;
        queue_out(p, p->q, p->playing);
    } else
        packet(p, 0x40, 0, 0, 0);
    return 0;
}

static int phone_read(void* ctx, unsigned char* b, unsigned n, unsigned ms)
{
    struct phone* p = (struct phone*)ctx;
    (void)ms;
    if (!p->inn && p->out && p->started && p->out_at <= p->out_n) {   /* some pieces of the file */
        int k;
        for (k = 0; k < 20 && p->out_at <= p->out_n; ++k) {
            const unsigned left = p->out_n - p->out_at, m = left < 1400 ? left : 1400;
            datagram(p, p->file_id, (p->out_at ? 0 : QF_FIRST) | (m == left ? QF_LAST : 0), p->out + p->out_at, m);
            p->out_at += m == left ? m + 1 : m;
        }
    }
    if (!p->inn) {
        if (ms_now() >= p->until)
            return -1;
        if (p->step && p->up && (p->whole || p->silent || p->plain || p->mute || !p->q))
            p->step(p, p->steps++);
        if (!p->inn) {
            usleep(5000);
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

static struct phone* fresh(const struct queue* q, unsigned index)
{
    static struct phone* p;
    if (p) {
        while (p->n)
            free(p->sent[--p->n].p);
        free(p->out);
    }
    free(p);
    p = (struct phone*)calloc(1, sizeof(*p));
    p->q = q;
    p->playing = index;
    memset(&g_np, 0, sizeof(g_np));
    g_np.index = ~0u;
    g_np.state = g_np.repeat = -1;
    g_said[0] = 0;
    g_file_count = 0;
    return p;
}

static void run(struct phone* p, int mode, int ms)
{
    struct iap2_io io = {phone_write, phone_read, 0};
    struct iap2_carplay cp;
    memset(&cp, 0, sizeof(cp));
    cp.address = "fe80::1"; cp.port = 7000; cp.mac = "02:00:00:00:00:01"; cp.public_key = "ab"; cp.source_version = "1";
    cp.ncm_interface = 3; cp.wireless = mode != IAP2_WIRED;
    cp.ssid = "NBT"; cp.passphrase = "secret12"; cp.channel = 36; cp.security = 2;
    io.ctx = p;
    p->until = ms_now() + ms;
    iap2_run(&io, &cp, mode);
}

static const struct sent* sent(const struct phone* p, unsigned id, unsigned k)
{
    unsigned i;
    for (i = 0; i < p->n; ++i)
        if (p->sent[i].id == id && !k--)
            return &p->sent[i];
    return 0;
}
static unsigned count(const struct phone* p, unsigned id)
{
    unsigned k = 0;
    while (sent(p, id, k))
        ++k;
    return k;
}
static int is(const struct sent* s, const char* hex)
{
    char b[1200];
    unsigned i;
    if (!s || 2 * s->n >= sizeof(b))
        return 0;
    b[0] = 0;
    for (i = 0; i < s->n; ++i)
        sprintf(b + 2 * i, "%02x", s->p[i]);
    if (!strcmp(b, hex))
        return 1;
    printf("  got  %s\n  want %s\n", b, hex);
    return 0;
}
static int declares(const struct sent* s, unsigned msg)
{
    unsigned len = 0, i;
    const unsigned char* v = s ? prm_find(s->p, s->n, 6, &len) : 0;
    for (i = 0; v && i + 1 < len; i += 2)
        if (get16(v + i) == msg)
            return 1;
    return 0;
}

/* the 5003s that choose a song (the others ask for the part around the one playing) */
static unsigned chosen(const struct phone* p)
{
    const struct sent* s;
    unsigned k, r = 0, len;
    for (k = 0; (s = sent(p, 0x5003, k)) != 0; ++k)
        r += prm_find(s->p, s->n, 1, &len) != 0;
    return r;
}

/* QUEUE_FILE now: its header, its lines; "" when it is not there */
static char g_file[40000];
static const char* shown(void)
{
    static char head[100];
    const int n = file_read(QUEUE_FILE, g_file, sizeof(g_file) - 1);
    g_file[n > 0 ? n : 0] = 0;
    snprintf(head, sizeof(head), "%.*s", (int)strcspn(g_file, "\n"), g_file);
    return head;
}
static const char* row(unsigned k)
{
    static char b[300];
    const char* s = g_file;
    for (++k; k && (s = strchr(s, '\n')) != 0; --k)
        ++s;
    snprintf(b, sizeof(b), "%.*s", s ? (int)strcspn(s, "\n") : 0, s ? s : "");
    return b;
}
/* the header without the list's number */
static const char* part(void)
{
    const char* h = shown();
    const char* s = strchr(h, ' ');
    return s ? s + 1 : "";
}
static void choose(const char* what)
{
    file_write(QUEUE_SONG, what, (unsigned)strlen(what));
}
static void choose_song(unsigned index, unsigned rev)
{
    char b[60];
    snprintf(b, sizeof(b), "%u %u\n", index, rev);
    choose(b);
}

/* ---- cp_queue.h alone ---- */
struct seen { unsigned n; char last[4000]; };
static void see(void* ctx, unsigned k, const unsigned char* t, unsigned n)
{
    struct seen* s = (struct seen*)ctx;
    if (k == s->n++)
        snprintf(s->last, sizeof(s->last), "%.*s", (int)n, t ? (const char*)t : "");
}

static void read_lists(void)
{
    static const struct { const char* what; struct queue q; unsigned titles; } LISTS[] = {
        {"empty", {0, 0, 0, 0, 0, 0, 0}, 0},
        {"one song", {1, 0, 1, 0, 0, 0, 0}, 1},
        {"200 songs", {200, 0, 200, 0, 0, 0, 0}, 200},
        {"5,000 songs", {5000, 0, 5000, 0, 0, 0, 0}, 5000},
        {"30 songs in one group", {40, 7, 30, 1, 0, 0, 0}, 30},
        {"songs without titles", {9, 0, 9, 0, 1, 0, 0}, 0},
        {"no first song named", {9, 0, 9, 0, 0, 1, 0}, 9},
    };
    static const struct { const char* what; const char* d; unsigned n; int result; unsigned songs; } RAW[] = {
        {"nothing", "", 0, 0, 0},
        {"not parameters", "\0\2\0\0\0\0", 6, -1, 0},
        {"a parameter past the end", "\0\x40\0\2ab", 6, -1, 0},
        {"one past its group's end", "\0\x08\0\2\0\x09\0\1", 8, -1, 0},
        {"an empty group is a song without a title", "\0\4\0\2", 4, 0, 1},
    };
    struct q_list l;
    struct seen s;
    unsigned i, n;
    unsigned char* d;
    for (i = 0; i < COUNT(LISTS); ++i) {
        const struct queue* q = &LISTS[i].q;
        d = made_list(q, &n);
        memset(&s, 0, sizeof(s));
        check(LISTS[i].what, q_list_read(d, n, &l, see, &s) == 0 && l.songs == q->songs && s.n == q->songs &&
                                 l.titles == LISTS[i].titles && l.count == q->count && l.start_known == !q->no_start &&
                                 l.start == q->start && (!LISTS[i].titles || !strcmp(s.last, title_of(q, q->start + q->songs - 1))));
        free(d);
    }
    for (i = 0; i < COUNT(RAW); ++i)
        check(RAW[i].what, q_list_read((const unsigned char*)RAW[i].d, RAW[i].n, &l, 0, 0) == RAW[i].result &&
                               l.songs == RAW[i].songs);
    d = made_list(&Q25, &n);
    for (i = 0; i < n; ++i)
        q_list_read(d, i, &l, 0, 0);   /* cut anywhere: no read past the end (run it with -fsanitize=address) */
    check("cut in a song: not understood", q_list_read(d, n - 1, &l, 0, 0) == -1);
    free(d);
}

/* a transfer of file 0x81: the setup's size, one datagram after it, what comes of it */
static void read_files(void)
{
    static const struct { const char* what; unsigned size, op; const char* data; int result; unsigned reply; } ONE[] = {
        {"in one piece", 6, QF_FIRST | QF_LAST, "ghijkl", Q_DONE, QF_SUCCESS},
        {"less than said", 6, QF_FIRST | QF_LAST, "ghij", Q_FAILED, QF_FAILURE},
        {"more than said", 6, QF_FIRST | QF_LAST, "ghijklm", Q_FAILED, QF_FAILURE},
        {"a size not said", 0, QF_FIRST | QF_LAST, "abc", Q_DONE, QF_SUCCESS},
        {"an empty file", 0, QF_FIRST | QF_LAST, "", Q_DONE, QF_SUCCESS},
        {"cancelled by the iPhone", 6, QF_CANCEL, "", Q_FAILED, 0},
        {"failed by the iPhone", 6, QF_FAILURE, "", Q_FAILED, 0},
    };
    static unsigned char big[Q_FILE_MAX + 3];
    unsigned char s[12], d[40];
    struct q_file f;
    unsigned i, r;
    memset(&f, 0, sizeof(f));
    for (i = 0; i < COUNT(ONE); ++i) {
        const unsigned n = (unsigned)strlen(ONE[i].data);
        setup_of(s, 0x81, ONE[i].size, QT_ITEMS);
        check(ONE[i].what, q_file_in(&f, s, 12, 0, &r) == Q_NEW && r == QF_START);
        d[0] = 0x81;
        d[1] = (unsigned char)ONE[i].op;
        memcpy(d + 2, ONE[i].data, n);
        check(ONE[i].what, q_file_in(&f, d, n + 2, 1, &r) == ONE[i].result && r == ONE[i].reply && !f.on &&
                               (ONE[i].result != Q_DONE || (f.n == n && !memcmp(f.d, ONE[i].data, n))));
    }
    setup_of(s, 0x81, 6, QT_ITEMS);
    q_file_in(&f, s, 12, 0, &r);
    check("the first piece", q_file_in(&f, (const unsigned char*)"\x81\x80" "abc", 5, 1, &r) == Q_NOTHING && !r);
    check("another file's piece", q_file_in(&f, (const unsigned char*)"\x82\x40" "xyz", 5, 1, &r) == Q_NOTHING && !r);
    setup_of(s, 0x82, 16, 3);
    check("another kind of file meanwhile: left alone", q_file_in(&f, s, 12, 1, &r) == Q_NOTHING && !r);
    check("the last piece: success", q_file_in(&f, (const unsigned char*)"\x81\x40" "def", 5, 2, &r) == Q_DONE &&
                                         r == QF_SUCCESS && f.n == 6 && !memcmp(f.d, "abcdef", 6));
    check("a piece after the end", q_file_in(&f, (const unsigned char*)"\x81\x40" "def", 5, 2, &r) == Q_NOTHING && !r);
    setup_of(s, 0x81, 1ull << 56, QT_ITEMS);
    check("a size beyond everything: cancelled", q_file_in(&f, s, 12, 0, &r) == Q_NEW && r == QF_CANCEL && !f.on);
    setup_of(s, 0x81, Q_FILE_MAX + 1, QT_ITEMS);
    check("... and one byte too many", q_file_in(&f, s, 12, 0, &r) == Q_NEW && r == QF_CANCEL && !f.on);
    setup_of(s, 0x81, 0, QT_ITEMS);
    q_file_in(&f, s, 12, 0, &r);
    big[0] = 0x81;
    check("a size not said, too much comes", q_file_in(&f, big, sizeof(big), 0, &r) == Q_FAILED && r == QF_FAILURE);
    setup_of(s, 0x81, 6, QT_ITEMS);
    check("a setup cut short, one byte", q_file_in(&f, s, 11, 0, &r) == Q_NOTHING && q_file_in(&f, s, 1, 0, &r) == Q_NOTHING);
    q_file_in(&f, s, 12, 100, &r);
    check("half a file: not yet", !q_file_stalled(&f, 100 + Q_STALL_MS - 1));
    check("... then forgotten", q_file_stalled(&f, 100 + Q_STALL_MS) && !f.on && !q_file_stalled(&f, 1 << 30));
    q_file_free(&f);
}

/* whatever comes: no crash, nothing outside the buffers (with -fsanitize=address,undefined) */
static void anything(void)
{
    const struct queue q = {40, 0, 40, 0, 0, 0, 0};
    unsigned n, i, k, r, seed = 1;
    unsigned char* d = made_list(&q, &n);
    unsigned char* m = (unsigned char*)malloc(n);
    unsigned char g[64];
    struct q_list l;
    struct q_file f;
    memset(&f, 0, sizeof(f));
    for (i = 0; i < 20000; ++i) {
        memcpy(m, d, n);
        for (k = 0; k < 4; ++k) {
            seed = seed * 1103515245u + 12345u;
            m[(seed >> 8) % n] = (unsigned char)(seed >> 24);
        }
        q_list_read(m, n, &l, 0, 0);
        memcpy(g, m + (seed >> 8) % (n - sizeof(g)), sizeof(g));
        g[0] = 1;
        if ((g[1] & 0x0f) == QF_SETUP)
            setup_of(g, 1, (seed >> 4) % 100, QT_ITEMS);
        q_file_in(&f, g, 2 + (seed >> 20) % (sizeof(g) - 1), i, &r);
    }
    check("20,000 broken lists and datagrams", 1);
    q_file_free(&f);
    free(m);
    free(d);
}

static void parts(void)
{
    unsigned i, first, was = 0, moves = 0, inside = 1;
    char s[100];
    check("a short list is there whole", !q_first(5, 4) && !q_first(Q_ROWS, Q_ROWS - 1));
    check("a long one, at both ends", !q_first(5000, 0) && q_first(5000, 4999) == 4500 && q_first(5000, 2500) == 2300);
    for (i = 0; i < 5000; ++i) {
        first = q_first(5000, i);
        inside = inside && i >= first && i < first + Q_ROWS && first + Q_ROWS <= 5000;
        moves += first != was;
        was = first;
    }
    check("the song is always in it", inside);
    check("... and it does not move at every song", moves <= 50);
    check("the whole queue: nothing to ask for", !q_centre(0, 25, 24, 25) && !q_centre(0, 25, 0, 25));
    check("near the end of a part", q_centre(100, 200, 260, 5000) && !q_centre(100, 200, 259, 5000));
    check("near its beginning", q_centre(100, 200, 139, 5000) && !q_centre(100, 200, 140, 5000));
    check("outside of it", q_centre(100, 200, 99, 5000) && q_centre(100, 200, 300, 5000));
    strcpy(s, "\xd0\x96\xd0\x96\xd0\x96");
    q_cut(s, 5);
    check("cut between two letters", !strcmp(s, "\xd0\x96\xd0\x96"));
    strcpy(s, "\xf0\x9f\x94\xa5");
    q_cut(s, 3);
    check("cut in the first character", !s[0]);
}

/* ---- the link ---- */
static const char PLAIN[] = "001800000004000100040004000400060004000c0004001a" "00180001000400000004000100040002000400030004"
                            "0007";
static const char ASKED[] = "001400000004000100040004000400060004000c"
                            "002c0001" "0004000000040001000400020004000300040007" "00040006" "00040010" "0004000e" "0008001100000005"
                            "00100002" "00040000" "00040001" "0004000c";

static unsigned g_rev;   /* the list's number as QUEUE_FILE says it */

static void choices(struct phone* p, int step)
{
    static const char* const LEFT[] = {"17 %u\n", "25 %u\n", "rubbish %u"};   /* %u: the number before, this one's */
    if (step == 0) {
        check("the list", !strcmp(part(), "0 25 25") && !strcmp(row(0), "Song 0") && !strcmp(row(24), "Song 24") && !row(25)[0]);
        g_rev = (unsigned)atoi(shown());
        choose_song(17, g_rev);
    } else if (step == 3) {
        check("song 18 chosen", count(p, 0x5003) == 1 && is(sent(p, 0x5003, 0), "0008000100000011"));
        check("the choice is taken away", access(QUEUE_SONG, F_OK) != 0);
    } else if (step >= 4 && step < 4 + 3 * (int)COUNT(LEFT) && !((step - 4) % 3)) {
        const unsigned i = (step - 4) / 3;
        char b[60];
        snprintf(b, sizeof(b), LEFT[i], i ? g_rev : g_rev - 1);
        choose(b);
    } else if (step == 16) {
        check("another list's number, a song that is not there, rubbish: nothing sent", count(p, 0x5003) == 1);
        playing(p, "Song 17", 17, 25, -1);
    } else if (step == 19) {
        check("the next song: the file stays", (unsigned)atoi(shown()) == g_rev);
        p->until = 0;
    }
}

/* the list stays in the cluster, but nothing is chosen from it */
static int held(void)
{
    return access(QUEUE_WAIT, F_OK) == 0 && shown()[0];
}

/* whatever may make the list name other songs than a choice in it plays: it stays, nothing is chosen from it, until the
 * next one comes; without a queue it goes */
static void changing(struct phone* p, int step)
{
    static const struct { const char* what; const char* title; unsigned index, count; int list; unsigned size; } T[] = {
        {"another song at that place", "Other song", 4, 25, -1, 0},
        {"the song playing is not in it", "Song 30", 30, 25, -1, 0},
        {"a song put in: the queue's length", "Song 4", 4, 26, -1, 0},
        {"\"no list\" while a queue plays", "Song 4", 4, 25, 0, 0},
        {"a new list announced, never sent", 0, 0, 0, 0, 500},
    };
    const unsigned c = (unsigned)step / 9, s = (unsigned)step % 9;
    if (c >= COUNT(T)) {
        if (step == 9 * (int)COUNT(T))
            playing(p, "Radio", 0, 0, 0);
        else if (step == 9 * (int)COUNT(T) + 3) {
            check("no queue any more: gone", !shown()[0] && access(QUEUE_WAIT, F_OK) != 0);
            p->until = 0;
        }
    } else if (s == 0) {
        check(T[c].what, !strcmp(part(), "0 25 25") && (unsigned)atoi(shown()) > g_rev && !held());
        g_rev = (unsigned)atoi(shown());
        if (T[c].title)
            playing(p, T[c].title, T[c].index, T[c].count, T[c].list);
        else
            setup(p, 0xf0, T[c].size);
    } else if (s == 3) {
        check(T[c].what, held());
        choose_song(4, g_rev);
        if (!T[c].title) {
            datagram(p, 0xf0, QF_CANCEL, 0, 0);
            playing(p, "Song 4", 4, 25, -1);
        }
    } else if (s == 6) {
        check(T[c].what, held() && !chosen(p) && access(QUEUE_SONG, F_OK) != 0);
        queue_out(p, &Q25, 4);
    }
}

/* a part of a long queue: the next one is asked for near its end */
static void window(struct phone* p, int step)
{
    static const struct queue next = {5000, 2560, 200, 0, 0, 0, 0};
    if (step == 0) {
        check("window: the part the iPhone sent", !strcmp(part(), "2500 5000 200"));
        choose_song(2499, (unsigned)atoi(shown()));
    } else if (step == 3) {
        playing(p, "Song 2540", 2540, 5000, -1);
    } else if (step == 6) {
        check("window: well inside, or a song before it chosen: nothing sent", !count(p, 0x5003));
        playing(p, "Song 2660", 2660, 5000, -1);
    } else if (step == 9) {
        check("window: near its end the next part is asked for",
              count(p, 0x5003) == 1 && is(sent(p, 0x5003, 0), "00080002ffffffff"));
        playing(p, "Song 2660", 2660, 5000, -1);
    } else if (step == 12) {
        check("window: ... not again for the same song", count(p, 0x5003) == 1);
        queue_out(p, &next, 2660);
    } else if (step == 15) {
        check("window: the next part", !strcmp(part(), "2560 5000 200") && !strcmp(row(100), "Song 2660"));
        p->until = 0;
    }
}

static char g_head[100];
static void keep_head(struct phone* p, int step)
{
    if (!step) {
        snprintf(g_head, sizeof(g_head), "%s", part());
        p->until = 0;   /* g_file keeps the lines; the file itself goes with the session */
    }
}

/* one session per queue: what the file says */
static void lists_(void)
{
    static char big[2003];
    static const struct queue cyr = {700, 0, 700, 0, 0, 0,
        "%u \xd0\x9e\xd1\x87\xd0\xb5\xd0\xbd\xd1\x8c \xd0\xb4\xd0\xbb\xd0\xb8\xd0\xbd\xd0\xbd\xd0\xbe\xd0\xb5 "
        "\xd0\xbd\xd0\xb0\xd0\xb7\xd0\xb2\xd0\xb0\xd0\xbd\xd0\xb8\xd0\xb5 \xd0\xbf\xd0\xb5\xd1\x81\xd0\xbd\xd0\xb8 "
        "\xd0\xb1\xd0\xb5\xd0\xb7 \xd0\xba\xd0\xbe\xd0\xbd\xd1\x86\xd0\xb0"};
    static const struct queue one = {1, 0, 1, 0, 0, 0, 0}, none = {0, 0, 0, 0, 0, 0, 0}, all = {5000, 0, 5000, 0, 0, 0, 0},
        lng = {300, 0, 300, 0, 0, 0, big}, bare = {25, 0, 25, 0, 1, 0, 0}, nostart = {25, 0, 25, 0, 0, 1, 0};
    static const struct { const char* what; const struct queue* q; unsigned index; const char* head; } T[] = {
        {"a queue of one", &one, 0, "0 1 1"},
        {"an empty queue", &none, 0, ""},
        {"5,000 songs: 500 around the one playing", &all, 4990, "4500 5000 500"},
        {"Cyrillic titles", &cyr, 350, "100 700 500"},
        {"titles of 2,000 characters", &lng, 0, "0 300 300"},
        {"no titles: no list", &bare, 4, ""},
        {"no first song named: no list", &nostart, 4, ""},
    };
    struct phone* p;
    unsigned i, k;
    int ok;
    memset(big, 'x', 2000);
    strcpy(big + 2000, "%u");
    for (i = 0; i < COUNT(T); ++i) {
        g_head[0] = 0;
        p = fresh(T[i].q, T[i].index);
        p->step = keep_head;
        run(p, IAP2_WIRED, 3000);
        check(T[i].what, p->steps && count(p, 1) == 2 && !strcmp(g_head, T[i].head) && !strstr(g_said, "Song "));
        if (T[i].q == &all)
            check("... to the last one", !strcmp(row(499), "Song 4999"));
        if (T[i].q == &cyr || T[i].q == &lng) {
            for (ok = strlen(g_file) < 65536, k = 0; k < (T[i].q == &cyr ? 500u : 300u); ++k) {
                const char* s = row(k);
                const size_t n = strlen(s);
                const char* t = title_of(T[i].q, (T[i].q == &cyr ? 100 : 0) + k);
                ok = ok && n && n <= QUEUE_TITLE && !strncmp(s, t, n) && ((unsigned char)t[n] & 0xc0) != 0x80;
            }
            check("... cut between two letters, all within what nbt_knob reads", ok);
        }
        check("the end of the session takes the file away", !shown()[0]);
    }
}

/* wireless: only the link that stays asks (as for the car's position) */
static void links(void)
{
    static const struct { const char* what; int mode, wireless_local, asks; } T[] = {
        {"wired", IAP2_WIRED, 0, 1},
        {"bridge board, Bluetooth", IAP2_BLUETOOTH, 0, 1},
        {"bridge board, the tunnel", IAP2_TUNNEL, 0, 0},
        {"local wireless, Bluetooth", IAP2_BLUETOOTH, 1, 0},
        {"local wireless, the tunnel", IAP2_TUNNEL, 1, 1},
    };
    struct phone* p;
    unsigned i;
    for (i = 0; i < COUNT(T); ++i) {
        g_opt.wireless_local = T[i].wireless_local;
        g_head[0] = 0;
        p = fresh(&Q25, 4);
        p->step = keep_head;
        if (!T[i].asks)
            p->plain = 1;
        run(p, T[i].mode, 700);
        check(T[i].what, declares(sent(p, 0x1d01, 0), 0x5003) == T[i].asks && count(p, 0x5000) == 1u + T[i].asks &&
                             !strcmp(g_head, T[i].asks ? "0 25 25" : ""));
    }
    g_opt.wireless_local = 0;
}

static void asking(void)
{
    static const struct queue secret = {25, 0, 25, 0, 0, 0, "Secret %u"};
    struct phone* p = fresh(&secret, 4);
    p->step = keep_head;
    run(p, IAP2_WIRED, 500);
    check("asked as before, then once for the queue",
          count(p, 0x5000) == 2 && is(sent(p, 0x5000, 0), PLAIN) && is(sent(p, 0x5000, 1), ASKED));
    check("5003 declared, accepted at once", declares(sent(p, 0x1d01, 0), 0x5003) && count(p, 0x1d01) == 1);
    check("start and success", count(p, 1) == 2 && is(sent(p, 1, 0), "8101") && is(sent(p, 1, 1), "8105"));
    check("the log: how many, never a title", strstr(g_said, "25 songs, 25 with a title") && !strstr(g_said, "Secret"));

    p = fresh(&Q25, 4);
    p->step = choices;
    run(p, IAP2_WIRED, 3000);
    check("choices: every step ran", p->steps > 19);
    p = fresh(&Q25, 4);
    p->step = changing;
    g_rev = 0;
    run(p, IAP2_WIRED, 6000);
    check("changing: every step ran", p->steps > 48);
    {
        static const struct queue part_ = {5000, 2500, 200, 0, 0, 0, 0};
        p = fresh(&part_, 2600);
        p->step = window;
        run(p, IAP2_WIRED, 3000);
        check("window: every step ran", p->steps > 15);
    }
}

/* a session that did not end well, and a file that was never asked for */
static void unasked(struct phone* p, int step)
{
    if (!step) {
        check("an old list and an old choice are taken away", !shown()[0] && access(QUEUE_SONG, F_OK) != 0);
        setup(p, 0x90, 10);
    }
}

static void unanswered(void)
{
    struct phone* p;
    file_write(QUEUE_FILE, "1 0 1 1\nold\n", 12);
    choose("0 1");
    p = fresh(&Q25, 4);
    p->mute = 1;   /* nothing plays, no 5001 ever */
    p->step = unasked;
    run(p, IAP2_WIRED, 600);
    check("an iPhone that says nothing is asked nothing more, its files left alone",
          p->steps && count(p, 0x5000) == 1 && !count(p, 1) && !count(p, 0x5003));

    p = fresh(&Q25, 4);
    p->silent = 1;
    run(p, IAP2_WIRED, 900);
    check("no answer: asked for the song playing alone again, once",
          count(p, 0x5000) == 3 && is(sent(p, 0x5000, 2), PLAIN) && strstr(g_said, "does not answer") && !shown()[0]);

    p = fresh(&Q25, 4);
    p->plain = 1;
    run(p, IAP2_WIRED, 900);
    check("goes on without the queue's fields: said so, not asked again",
          count(p, 0x5000) == 2 && strstr(g_said, "without the queue's fields") && !shown()[0]);

    p = fresh(0, 0);   /* an app without a queue */
    run(p, IAP2_WIRED, 700);
    check("no list: said so", count(p, 0x5000) == 2 && !count(p, 1) && strstr(g_said, "no list for what plays"));
}

static void refused(void)
{
    static const unsigned char MSG[] = {0, 6, 0, 6, 0x50, 0x03};
    static const struct { const char* what; const unsigned char* p; unsigned n; int lists; } T[] = {
        {"5003 named: that alone goes", MSG, sizeof(MSG), 1},
        {"nothing named: it goes with the cluster's messages, no extra round", 0, 0, 0},
    };
    struct phone* p;
    unsigned i;
    for (i = 0; i < COUNT(T); ++i) {
        const struct sent *a, *b;
        g_head[0] = 0;
        p = fresh(&Q25, 4);
        p->rejects = 1;
        p->refused = T[i].p;
        p->refused_n = T[i].n;
        p->step = keep_head;
        p->plain = 1;
        run(p, IAP2_WIRED, 500);
        a = sent(p, 0x1d01, 0);
        b = sent(p, 0x1d01, 1);
        check(T[i].what, count(p, 0x1d01) == 2 && declares(a, 0x5003) && !declares(b, 0x5003) &&
                             declares(b, 0x4170) == T[i].lists && (!T[i].lists || b->n == a->n - 2));
        check("... accepted, no request for the queue, no list",
              strstr(g_said, "identification accepted") && count(p, 0x5000) == 1 && !g_head[0]);
    }
}

/* the place in the queue beside the title (nbt-cp-nowplaying's third line) */
static void title_only(struct phone* p, const char* title)
{
    unsigned char b[200], g[100];
    message(p, 0x5001, b, prm(b, 0, 0, g, prm_str(g, 0, 1, title)));
}
static void index_only(struct phone* p, unsigned index)
{
    unsigned char b[200], g[100];
    message(p, 0x5001, b, prm(b, 0, 1, g, prm_u32(g, 0, 2, index)));
}
static void places(struct phone* p, int step)
{
    if (step == 0) {
        check("place: with the queue's list", !strcmp(g_now, "Song 4\n\n4 25\n"));
        index_only(p, 5);
        title_only(p, "Song 5");
    } else if (step == 3) {
        check("place: the index just before the title", !strcmp(g_now, "Song 5\n\n5 25\n"));
        g_np.place_at -= 60000;
        title_only(p, "Song 6");
        index_only(p, 6);
    } else if (step == 6) {
        check("place: ... or just after it", !strcmp(g_now, "Song 6\n\n6 25\n"));
        g_np.place_at -= 60000;
        title_only(p, "Song 6");
    } else if (step == 9) {
        check("place: the same title again", !strcmp(g_now, "Song 6\n\n6 25\n"));
        title_only(p, "Podcast");   /* another app's */
    } else if (step == 12) {
        check("place: another title with none: not the old one", !strcmp(g_now, "Podcast\n\n-1 25\n"));
        index_only(p, 0);
    } else if (step == 15) {
        check("place: known again", !strcmp(g_now, "Podcast\n\n0 25\n"));
        playing(p, "Radio", 0, 0, 0);
    } else if (step == 18) {
        check("place: an app without a queue: none", !strcmp(g_now, "Radio\n\n-1 0\n"));
        p->until = 0;
    }
}
static void place(void)
{
    struct phone* p = fresh(&Q25, 4);
    p->step = places;
    run(p, IAP2_WIRED, 3000);
    check("place: every step ran", p->steps > 18);
    p = fresh(&Q25, 4);
    p->silent = 1;
    g_np.listed = 1;   /* as a session with a list left it */
    run(p, IAP2_WIRED, 200);
    check("place: without the list the title stands alone, as before", !strcmp(g_now, "Song 4\n\n-1 25\n"));
}

/* a long queue as an iPhone sends it: 200 songs from the start, their number as the list's count */
static void long_queue(struct phone* p, int step)
{
    static const struct queue next = {709, 60, 200, 0, 0, 0, 0};
    if (step == 0) {
        snprintf(g_head, sizeof(g_head), "%s", part());
        g_rev = (unsigned)atoi(shown());
        playing(p, "Song 159", 159, 709, -1);
    } else if (step == 3) {
        check("long queue: 41 songs before the part's end: nothing asked", !count(p, 0x5003));
        playing(p, "Song 160", 160, 709, -1);
    } else if (step == 6) {
        check("long queue: 40: the part around it asked for",
              count(p, 0x5003) == 1 && is(sent(p, 0x5003, 0), "00080002ffffffff"));
        queue_out(p, &next, 160);
    } else if (step == 9) {
        check("long queue: the next part", !strcmp(part(), "60 709 200") && !strcmp(row(100), "Song 160") && !held() &&
                                               (unsigned)atoi(shown()) > g_rev);
        choose_song(210, (unsigned)atoi(shown()));
    } else if (step == 12)
        check("long queue: a song of the new part chosen", chosen(p) == 1 && is(sent(p, 0x5003, 1), "00080001000000d2"));
}
/* the queue's new length is the number of songs in the list held: a change all the same */
static void as_long_as_a_part(struct phone* p, int step)
{
    if (step == 0) {
        p->silent = 1;
        playing(p, "Song 4", 4, 200, -1);
    } else if (step == 3)
        check("long queue: now 200 long, the list's own count: held", held());
}
/* no new list comes: the old one stays, asked once more, then goes */
static void never_comes(struct phone* p, int step)
{
    if (step == 0) {
        g_rev = (unsigned)atoi(shown());
        p->silent = 1;   /* also to the request made once more */
        playing(p, "Song 4", 4, 26, -1);
    } else if (step == 3) {
        check("never comes: the list stays", held());
        choose_song(5, g_rev);
    } else if (step == 6)
        check("never comes: no choice from it", !chosen(p) && access(QUEUE_SONG, F_OK) != 0 &&
                                                    strstr(g_said, "a choice left: the list is changing"));
}
/* the title before its index, or the index before the title: held, then free again */
static void fits_again(struct phone* p, int step)
{
    if (step == 0) {
        g_rev = (unsigned)atoi(shown());
        playing(p, "Another title", 4, 25, -1);
    } else if (step == 3) {
        check("mismatch: held", held());
        choose_song(9, g_rev);
    } else if (step == 6) {
        check("mismatch: no choice", !chosen(p));
        playing(p, "Song 5", 5, 25, -1);
    } else if (step == 9) {
        check("mismatch over: the same list, free again", !held() && (unsigned)atoi(shown()) == g_rev);
        choose_song(9, g_rev);
    } else if (step == 12)
        check("mismatch over: chosen", chosen(p) == 1);
}
/* another order, the same length and place, no word of it: the request once more brings the new list */
static void reordered(struct phone* p, int step)
{
    static const struct queue other = {25, 0, 25, 0, 0, 0, "Other %u"};
    if (step == 0) {
        p->q = &other;
        playing(p, "Other 4", 4, 25, -1);
    } else if (step == 3)
        check("reordered: held", held());
    else if (step == 90)
        check("reordered: asked once more, the new list then",
              !held() && shown()[0] && !strcmp(row(4), "Other 4") && count(p, 0x5000) == 3);
}
/* "no list" while a list is still on its way: that one is from before the change */
static void stale(struct phone* p, int step)
{
    static const struct queue next = {25, 0, 25, 0, 0, 0, "Next %u"}, after = {25, 0, 25, 0, 0, 0, "After %u"};
    if (step == 0) {
        g_rev = (unsigned)atoi(shown());
        queue_out(p, &next, 4);
        playing(p, "Next 4", 4, 25, 0);   /* before the file's data */
        p->q = &after;
    } else if (step == 3) {
        check("stale: the list from before the change is not taken",
              (unsigned)atoi(shown()) == g_rev && held() && strstr(g_said, "a list from before the change: left"));
        playing(p, "After 4", 4, 25, -1);
    } else if (step == 90)
        check("stale: asked once more, the new list then",
              !held() && shown()[0] && !strcmp(row(4), "After 4") && count(p, 0x5000) == 3);
}
/* the file before the update that names the new length: held until the request made again brings it once more */
static void file_first(struct phone* p, int step)
{
    static const struct queue more = {26, 0, 26, 0, 0, 0, 0};
    if (step == 0) {
        free(p->out);
        p->q = &more;
        p->out = made_list(&more, &p->out_n);
        p->out_at = 0;
        p->started = p->whole = 0;
        setup(p, ++p->file_id, p->out_n);
    } else if (step == 3) {
        check("file first: taken", !strcmp(part(), "0 26 26"));
        playing(p, "Song 4", 4, 26, -1);
    } else if (step == 6)
        check("file first: then held by the new length", held());
    else if (step == 90)
        check("file first: asked once more, shown again",
              !held() && !strcmp(part(), "0 26 26") && count(p, 0x5000) == 3);
}

/* from an audiobook without a queue back to music, or to another playlist: the iPhone says there is a list, its file never
 * comes. Asked again, the list is there */
static const struct queue* g_back;
static void comes_back(struct phone* p, int step)
{
    if (step == 0) {
        p->silent = 1;
        playing(p, "Chapter 1", 0, 0, 0);
    } else if (step == 200) {   /* longer than QUEUE_RETRY_MS */
        check("audiobook: no list, none asked for", !shown()[0] && count(p, 0x5000) == 2);
        p->silent = 0;
        p->q = g_back;
        playing(p, title_of(g_back, 4), 4, 25, 1);
    }
}
/* another playlist as a car's iPhone tells it (2026-12-28): no list and no queue for its first song, whatever is asked; the
 * next song comes with its place alone, and only a request brings the list */
static void denied(struct phone* p, int step)
{
    if (step == 6) {
        p->blank = 1;
        g_stops = 0;
        playing(p, "Song 3", 0, 0, 0);
    } else if (step == 60) {
        check("a new playlist's first song: the track list, nothing asked for", !shown()[0] && count(p, 0x5000) == 2);
        p->blank = 3;
        p->q = g_back;
        p->playing = 4;
        playing(p, title_of(g_back, 4), 4, 25, -1);
    }
}
/* an app without a queue: nothing to ask for */
static void no_queue(struct phone* p, int step)
{
    if (step == 0) {
        p->silent = 1;
        playing(p, "Chapter 1", 0xffffffff, 0, 0);
    }
}
/* the same as a car's iPhone answers (2026-12-28): each request with an empty title and "stopped" first */
static void no_queue_blank(struct phone* p, int step)
{
    if (step == 0) {
        p->blank = 1;
        g_stops = 0;
        g_blinks = 0;
        playing(p, "Chapter 1", 4, 25, 0);
    }
}
/* ... and one that has really stopped */
static void stopped_blank(struct phone* p, int step)
{
    if (step == 0) {
        p->blank = 2;
        g_stops = 0;
        playing(p, "Chapter 1", 4, 25, 0);
    }
}
/* ... and an iPhone that says so and never sends one: three times for a song, then for the next one */
static void stays_away(struct phone* p, int step)
{
    if (step == 0) {
        p->silent = 1;
        playing(p, "Chapter 1", 0, 0, 0);
        playing(p, "Song 4", 4, 25, 1);
    }
}

/* the first song of a new playlist in the Music app: no queue is named, repeat pressed round brings it */
static const char* g_app;
static int g_repeat, g_deaf, g_again, g_lost, g_at_once, g_alone;
static unsigned g_loads;
static void first_song(struct phone* p, int step)
{
    if (step > 20)
        shown();   /* the file goes with the session: g_file keeps the lines */
    if (step == 6 || (g_again && step == 120)) {
        if (step == 6) {
            g_phone = p;
            p->app = g_app;
            p->repeat = g_repeat;
            p->deaf = g_deaf;
            p->lost = g_lost;
            p->at_once = g_at_once;
            p->length_alone = g_alone;
            p->loads = g_loads;
        } else
            p->loads = (unsigned)p->presses + 1;
        g_stops = 0;
        p->playing = 0;
        playing(p, title_of(p->q, 0), 0, 0, 0);
    }
}
static void first_songs(void)
{
    static const struct { const char* what; const char* app; int repeat, deaf, again; unsigned loads; int presses, list, lost, at_once, alone; } T[] = {
        {"first song, repeat off", "com.apple.Music", 0, 0, 0, 1, 3, 1},
        {"first song, repeat all", "com.apple.Music", 2, 0, 0, 1, 3, 1},
        {"first song, repeat the song", "com.apple.Music", 1, 0, 0, 1, 3, 1},
        {"a queue loaded late: once more", "com.apple.Music", 0, 0, 0, 4, 6, 1},
        {"never loaded: twice, no more", "com.apple.Music", 0, 0, 0, 0, 6, 0},
        {"the same song from another playlist", "com.apple.Music", 0, 0, 1, 1, 6, 1},
        {"a station: does not answer, once round", "com.apple.Music", 0, 1, 0, 0, 3, 0},
        {"a press lost, repeat off: still off after", "com.apple.Music", 0, 0, 0, 1, 4, 1, 2},
        {"a press lost, repeat all: still all after", "com.apple.Music", 2, 0, 0, 1, 4, 1, 3},
        {"three presses told as none: once round", "com.apple.Music", 0, 0, 0, 3, 3, 1, 0, 1},
        {"the length told and no list made: asked at once", "com.apple.Music", 0, 0, 0, 3, 3, 1, 0, 1, 1},
        {"an audiobook: not touched", "com.audible.iphone", 0, 0, 0, 0, 0, 0},
        {"music, not Apple's: not touched", "com.spotify.client", 0, 0, 0, 0, 0, 0},
    };
    unsigned i;
    for (i = 0; i < COUNT(T); ++i) {
        struct phone* p = fresh(&Q25, 4);
        int ok;
        g_app = T[i].app;
        g_repeat = T[i].repeat;
        g_deaf = T[i].deaf;
        g_again = T[i].again;
        g_loads = T[i].loads;
        g_lost = T[i].lost;
        g_at_once = T[i].at_once;
        g_alone = T[i].alone;
        g_file[0] = 0;
        p->step = first_song;
        run(p, IAP2_WIRED, 3200);
        g_phone = 0;
        ok = p->presses == T[i].presses && p->repeat == T[i].repeat && count(p, 0x5000) == 2u + (unsigned)T[i].alone && !g_stops &&
             !strncmp(g_file + strcspn(g_file, "\n") + 1, "Song 0\n", 7) == T[i].list;
        ok = ok && !strstr(g_said, "makes no list by itself") == !T[i].alone;
        if (T[i].at_once)
            ok = ok && !strstr(g_said, "does not answer");
        if (!ok)
            printf("%d presses, repeat %d, %u requests, %d stops, file %.60s\n%s\n", p->presses, p->repeat, count(p, 0x5000),
                   g_stops, g_file, g_said);
        check(T[i].what, ok);
    }
}

static char g_heads[600];
/* a song far down a new playlist: the iPhone names the queue's length, its list is to come. The part around that song is
 * asked for at once, not after a list from the first song */
static void far_down(struct phone* p, int step)
{
    if (step == 1)
        playing(p, title_of(p->q, p->playing), p->playing, p->q->count, 0);
    if (step > 1 && shown()[0])
        snprintf(g_heads, sizeof(g_heads), "%s", part());
}
static void tapped(void)
{
    static const struct queue q = {86, 0, 86, 0, 0, 0, 0};
    static const struct { const char* what; unsigned index; int early; } T[] = {
        {"song 9 of a new playlist: around it at once", 8, 1},
        {"song 1 of a new playlist: the list as it comes", 0, 0},
    };
    unsigned i;
    for (i = 0; i < COUNT(T); ++i) {
        struct phone* p = fresh(&q, T[i].index);
        const char *ask, *list;
        int ok;
        p->windowed = 1;
        p->silent = 1;   /* only 5003 brings a list */
        p->step = far_down;
        g_heads[0] = 0;
        run(p, IAP2_WIRED, 90);
        ask = strstr(g_said, "the part around song 9 asked for");
        list = strstr(g_said, "a list came");
        ok = T[i].early ? ask && list && ask < list && !strcmp(g_heads, "6 86 5") : !ask && !list && !count(p, 0x5003);
        if (!ok)
            printf("%s, %u parts asked for\n%s\n", g_heads, count(p, 0x5003), g_said);
        check(T[i].what, ok);
    }
}

/* a long queue: Q_FIRST songs around the one playing first, then the rest, and a choice is possible all the time */
static int g_waits;
static void keep_heads(struct phone* p, int step)
{
    static char last[100];
    const char* h = shown();
    (void)p;
    if (!step)
        last[0] = 0;
    if (h[0] && access(QUEUE_WAIT, F_OK) == 0)
        ++g_waits;
    if (h[0] && strcmp(h, last) && strchr(h, ' ')) {
        snprintf(last, sizeof(last), "%s", h);
        snprintf(g_heads + strlen(g_heads), sizeof(g_heads) - strlen(g_heads), "%s;", strchr(h, ' ') + 1);
    }
}
static void long_queues(void)
{
    static const struct { const char* what; struct queue q; unsigned index; const char* heads; unsigned asks; } T[] = {
        {"25 songs: in steps", {25, 0, 25, 0, 0, 0, 0}, 4, "2 25 5;0 25 20;0 25 25;", 4},
        {"4 songs: once", {4, 0, 4, 0, 0, 0, 0}, 1, "0 4 4;", 2},
        {"334 songs: in steps", {334, 0, 334, 0, 0, 0, 0}, 0, "0 334 5;0 334 20;0 334 60;0 334 128;0 334 256;0 334 334;", 7},
        {"334 songs, the last: around it, in steps", {334, 0, 334, 0, 0, 0, 0}, 333, "329 334 5;314 334 20;274 334 60;206 334 128;78 334 256;0 334 334;", 7},
        {"709 songs, song 696: around it, in steps", {709, 0, 709, 0, 0, 0, 0}, 695, "693 709 5;685 709 20;649 709 60;581 709 128;453 709 256;325 709 384;209 709 500;", 8},
    };
    unsigned i;
    for (i = 0; i < COUNT(T); ++i) {
        struct phone* p = fresh(&T[i].q, T[i].index);
        int ok;
        p->windowed = 1;
        p->blank = 3;
        p->step = keep_heads;
        g_heads[0] = 0;
        g_waits = 0;
        run(p, IAP2_WIRED, 4500);
        ok = !strcmp(g_heads, T[i].heads) && count(p, 0x5000) == T[i].asks && !g_waits;
        if (!ok)
            printf("%s, %u requests, %d waits\n%s\n", g_heads, count(p, 0x5000), g_waits, g_said);
        check(T[i].what, ok);
    }
}

static void changes(void)
{
    static const struct queue lng = {709, 0, 200, 0, 0, 0, 0};
    static const struct { const char* what; void (*step)(struct phone*, int); int ms, steps; } T[] = {
        {"mismatch", fits_again, 500, 12},
        {"reordered", reordered, 1200, 90},
        {"stale", stale, 1200, 90},
        {"file first", file_first, 1200, 90},
    };
    struct phone* p;
    unsigned i;

    p = fresh(&Q25, 4);
    p->step = never_comes;
    run(p, IAP2_WIRED, 1100);
    check("never comes: asked once more, then gone",
          count(p, 0x5000) == 3 && is(sent(p, 0x5000, 2), ASKED) && !shown()[0] && access(QUEUE_WAIT, F_OK) != 0 &&
              strstr(g_said, "no new list came)"));
    for (i = 0; i < COUNT(T); ++i) {
        p = fresh(&Q25, 4);
        p->step = T[i].step;
        run(p, IAP2_WIRED, T[i].ms);
        check(T[i].what, p->steps > T[i].steps);
        check("... the end of the session takes both files away", !shown()[0] && access(QUEUE_WAIT, F_OK) != 0);
    }

    for (i = 0; i < 2; ++i) {
        static const struct queue other = {25, 0, 25, 0, 0, 0, "Other %u"};
        g_back = i ? &other : &Q25;
        p = fresh(&Q25, 4);
        g_file[0] = 0;
        p->step = comes_back;
        run(p, IAP2_WIRED, 3500);
        check(i ? "back to another playlist: asked again, its list" : "back to the music: asked again, the list",
              strstr(g_said, "asked again (1 of 3)") && count(p, 0x5000) == 3 &&
                  strstr(strstr(g_said, "asked again"), "for the cluster: songs 1 to 25 of 25"));
    }
    g_back = &Q25;
    p = fresh(&Q25, 4);
    g_file[0] = 0;
    p->step = denied;
    run(p, IAP2_WIRED, 3500);
    check("a new playlist: its list with the next song, the music goes on", !g_stops &&
          strstr(g_said, "names no list for what plays (app ") && strstr(g_said, "asked again (1 of 3)") &&
              strstr(strstr(g_said, "asked again"), "for the cluster: songs 1 to 25 of 25"));
    p = fresh(&Q25, 4);
    p->step = no_queue;
    run(p, IAP2_WIRED, 11500);
    check("an app without a queue: nothing asked for", count(p, 0x5000) == 2 && !strstr(g_said, "asked again"));
    p = fresh(&Q25, 4);
    p->step = no_queue_blank;
    run(p, IAP2_WIRED, 11500);
    check("... each answered with an empty title first: three times all the same, the music goes on",
          count(p, 0x5000) == 6 && strstr(g_said, "asked once more") && strstr(g_said, "asked again (3 of 3)") && !g_stops &&
              !g_blinks);
    p = fresh(&Q25, 4);
    p->step = stopped_blank;
    run(p, IAP2_WIRED, 11500);
    check("... and stopped after a request, nothing else: taken as stopped", g_stops > 0 && g_now[0] == '\n');
    p = fresh(&Q25, 4);
    p->step = stays_away;
    run(p, IAP2_WIRED, 11500);
    check("never again: asked three times, not more", count(p, 0x5000) == 5 && !strstr(g_said, "asked again (4"));

    p = fresh(&lng, 4);
    g_file_count = 200;
    p->step = long_queue;
    run(p, IAP2_WIRED, 700);
    check("long queue: the first part", !strcmp(g_head, "0 709 200") && p->steps > 12);
    p = fresh(&lng, 4);
    g_file_count = 200;
    p->step = as_long_as_a_part;
    run(p, IAP2_WIRED, 200);
    check("long queue: that step ran", p->steps > 3);
}

int main(void)
{
    mkdir("/tmp/nbt-tests", 0755);
    mkdir(TEST_DIR, 0755);
    unlink(QUEUE_FILE);
    unlink(QUEUE_SONG);
    read_lists();
    read_files();
    anything();
    parts();
    asking();
    changes();
    first_songs();
    tapped();
    long_queues();
    lists_();
    links();
    unanswered();
    refused();
    place();
    if (g_failed && getenv("LOG"))
        puts(g_said);
    printf("%d checks, %s\n", g_checks, g_failed ? "FAILED" : "all passed");
    return g_failed;
}
