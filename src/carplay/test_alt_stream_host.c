/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu. GNU GPL version 3 with the additional permission in NOTICE.md (GPLv3 parts). */
/* Host test of cp_alt.c as nbt_carplay runs it: an AltScreen recording (H.264 Annex B, ChairPlay's) is sent as the
 * iPhone sends stream 111 (the avcC message, then each frame with 4-byte NAL lengths and a 16-byte tag), through a
 * socket and a clock of the test's own; the stream is decoded with FFmpeg 2.8 (built for the PC from the same source),
 * read, and every nav.state written is kept. The encryption is left out (aead_open copies), the rest is cp_alt.c's.
 *
 *   --settle: each frame 400 ms after the last: every reading stands, so what is written is each picture's reading
 *     (compared with local/alt/tools/run.c's output on the same frames decoded by ffmpeg.exe: the decode path)
 *   default: each frame 33 ms after the last, the iPhone's rate while a card moves: nothing that stood less than
 *     300 ms may be written (compared with the reviewed readings: no reading that is not one of them)
 *
 *   gcc -std=gnu99 -O2 -DCP_ALT -I/root/ff28/inst/include -Isrc/carplay src/carplay/test_alt_stream_host.c \
 *       src/carplay/cp_bplist.c /root/ff28/inst/lib/libavcodec.a /root/ff28/inst/lib/libavutil.a -lpthread -lm \
 *       -o test_alt_stream && ./test_alt_stream local/street-val/h264/W1-alt.h264 local/alt/expected.tsv
 */
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define NAV_STATE "/tmp/nbt-tests/alt-nav.state"
#define FLAG_WAZE "/tmp/nbt-tests/alt-decoder.screennav"   /* the Waze arrows on: made by the test */
#define FLAG_NAV_OFF "/tmp/nbt-tests/alt-cluster-nav-off"   /* never made */
#include "cp.h"

/* ---- cp.h's functions as the test's ---- */
volatile int g_stop;
struct cp_options g_opt;
static long long g_clock_ms;
static int g_step_ms = 33;
static int g_quiet;
long long ms_now(void) { return g_clock_ms; }
void say(const char* f, ...)
{
    va_list a;
    if (g_quiet)
        return;
    va_start(a, f);
    printf("  [cp_alt] ");
    vprintf(f, a);
    printf("\n");
    va_end(a);
}
unsigned get16(const unsigned char* p) { return (unsigned)p[0] << 8 | p[1]; }
unsigned get32le(const unsigned char* p) { return p[0] | (unsigned)p[1] << 8 | (unsigned)p[2] << 16 | (unsigned)p[3] << 24; }
void nonce_counter(unsigned char nonce[12], unsigned long long counter) { memset(nonce, 0, 12); memcpy(nonce + 4, &counter, 8); }
int aead_open(const unsigned char key[32], const unsigned char nonce[12], const unsigned char* aad, unsigned aadn,
              const unsigned char* in, unsigned n, unsigned char* out)
{
    (void)key, (void)nonce, (void)aad, (void)aadn;
    memcpy(out, in, n - 16);
    return 0;
}
static int g_keys, g_shows, g_other;
void airplay_alt_key_frame(void) { ++g_keys; }
void airplay_alt_show(const char* url) { (void)url; ++g_shows; }
int iap2_nav_active(void) { return g_other; }
int net_tcp_listen(unsigned short port, unsigned short* bound) { (void)port; *bound = 1; return 3; }
int net_accept(int s, struct net_addr* peer, int timeout_ms) { (void)s, (void)peer, (void)timeout_ms; return 4; }
void net_close(int s) { (void)s; }

/* the stream as the iPhone sends it, and nav.state's writes as they came */
static unsigned char* g_msgs;
static size_t g_msgs_n, g_msgs_at;
static size_t* g_msg_start;   /* where each message starts */
static int g_nmsg, g_msg_next;
static char g_last[700];
static char** g_writes;
static int g_nwrites;

static void watch(void)
{
    char now[700] = "";
    FILE* f = fopen(NAV_STATE, "r");
    if (f) {
        const size_t n = fread(now, 1, sizeof(now) - 1, f);
        now[n] = 0;
        fclose(f);
    }
    char* seq = strstr(now, "status=");   /* past seq=: the same reading written again is no new write */
    if (seq && strcmp(seq, g_last)) {
        strcpy(g_last, seq);
        g_writes = (char**)realloc(g_writes, sizeof(char*) * (size_t)(g_nwrites + 1));
        g_writes[g_nwrites++] = strdup(seq);
    }
}

int net_recv(int s, void* b, int n, int timeout_ms)
{
    (void)s, (void)timeout_ms;
    watch();
    if (g_msgs_at >= g_msgs_n) {
        if (g_clock_ms < 1000000000LL && g_msgs_n) {   /* the end: a second more of ticks, then closed */
            static int tail;
            if (tail++ < 10) {
                g_clock_ms += 200;
                return -2;
            }
        }
        return 0;
    }
    /* a message starts: its time comes g_step_ms after the last one's, the clock moving in ticks of 200 ms at most */
    static long long due = -1;
    if (g_msg_start[g_msg_next] == g_msgs_at && g_msg_next < g_nmsg) {
        if (due < 0)
            due = g_clock_ms + g_step_ms;
        if (g_clock_ms < due) {
            const long long step = due - g_clock_ms < 200 ? due - g_clock_ms : 200;
            g_clock_ms += step;
            if (g_clock_ms < due)
                return -2;
        }
        due = -1;
        ++g_msg_next;
    }
    const size_t end = g_msg_next < g_nmsg ? g_msg_start[g_msg_next] : g_msgs_n;   /* not past this message */
    const size_t left = end - g_msgs_at, take = (size_t)n < left ? (size_t)n : left;
    memcpy(b, g_msgs + g_msgs_at, take);
    g_msgs_at += take;
    return (int)take;
}

int net_pending(int s) { (void)s; return 0; }

#define ALT_KEEP_DIR "/tmp/nbt-alt-keep"   /* a card with an icon not known: its picture here, not in the car's folder */
#include "cp_alt.c"

void put32le(unsigned char* p, unsigned v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

static void message(unsigned op, const unsigned char* body, unsigned n)
{
    g_msg_start = (size_t*)realloc(g_msg_start, sizeof(size_t) * (size_t)(g_nmsg + 2));
    g_msg_start[g_nmsg++] = g_msgs_n;
    g_msg_start[g_nmsg] = (size_t)-1;
    g_msgs = (unsigned char*)realloc(g_msgs, g_msgs_n + 128 + n);
    unsigned char* h = g_msgs + g_msgs_n;
    memset(h, 0, 128);
    put32le(h, n);
    h[4] = (unsigned char)op;
    memcpy(h + 128, body, n);
    g_msgs_n += 128 + n;
}

/* Annex B -> the iPhone's messages: SPS / PPS into an avcC, each access unit (up to the next slice) with 4-byte lengths */
static int build(const char* path)
{
    FILE* f = fopen(path, "rb");
    if (!f)
        return -1;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char* d = (unsigned char*)malloc((size_t)n);
    if (fread(d, 1, (size_t)n, f) != (size_t)n)
        return -1;
    fclose(f);
    long starts[200000];
    int ns = 0;
    for (long i = 0; i + 3 < n && ns < 200000; ++i)
        if (d[i] == 0 && d[i + 1] == 0 && d[i + 2] == 1) {
            starts[ns++] = i + 3;
            i += 2;
        }
    unsigned char sps[256], pps[256], frame[1 << 20];
    unsigned spsn = 0, ppsn = 0, fn = 0, frames = 0, sent_config = 0;
    for (int k = 0; k < ns; ++k) {
        long end = k + 1 < ns ? starts[k + 1] - 3 : n;
        while (end > starts[k] && d[end - 1] == 0)   /* the next start code's leading zero */
            --end;
        const unsigned char* nal = d + starts[k];
        const unsigned len = (unsigned)(end - starts[k]), type = nal[0] & 0x1f;
        if (type == 7 && len < sizeof(sps)) {
            memcpy(sps, nal, len);
            spsn = len;
        } else if (type == 8 && len < sizeof(pps)) {
            memcpy(pps, nal, len);
            ppsn = len;
        } else if ((type == 1 || type == 5) && fn + 4 + len + 16 < sizeof(frame)) {
            if (!sent_config && spsn && ppsn) {   /* the avcC: version, profile, compatibility, level, 4-byte lengths */
                unsigned char c[600];
                unsigned at = 0;
                c[at++] = 1;
                c[at++] = sps[1];
                c[at++] = sps[2];
                c[at++] = sps[3];
                c[at++] = 0xff;
                c[at++] = 0xe1;
                c[at++] = (unsigned char)(spsn >> 8);
                c[at++] = (unsigned char)spsn;
                memcpy(c + at, sps, spsn);
                at += spsn;
                c[at++] = 1;
                c[at++] = (unsigned char)(ppsn >> 8);
                c[at++] = (unsigned char)ppsn;
                memcpy(c + at, pps, ppsn);
                at += ppsn;
                message(1, c, at);
                sent_config = 1;
            }
            frame[fn++] = (unsigned char)(len >> 24);
            frame[fn++] = (unsigned char)(len >> 16);
            frame[fn++] = (unsigned char)(len >> 8);
            frame[fn++] = (unsigned char)len;
            memcpy(frame + fn, nal, len);
            fn += len;
            memset(frame + fn, 0, 16);   /* the tag */
            message(0, frame, fn + 16);
            fn = 0;
            ++frames;
        }
    }
    free(d);
    printf("%s: %u frames as messages\n", path, frames);
    return 0;
}

/* nav.state's road= of a write, and whether such a reading is among the reviewed ones */
static void field(const char* w, const char* key, char* out, size_t cap)
{
    const char* p = strstr(w, key);
    size_t n = 0;
    out[0] = 0;
    if (!p)
        return;
    p += strlen(key);
    while (p[n] && p[n] != '\n' && n + 1 < cap) {
        out[n] = p[n];
        ++n;
    }
    out[n] = 0;
}

int main(int argc, char** argv)
{
    int settle = 0, bad = 0, i;
    const char *stream = 0, *expected = 0;
    for (i = 1; i < argc; ++i)
        if (!strcmp(argv[i], "--settle"))
            settle = 1;
        else if (!stream)
            stream = argv[i];
        else
            expected = argv[i];
    if (!stream || build(stream)) {
        printf("usage: test_alt_stream [--settle] RECORDING.h264 [expected.tsv]\n");
        return 2;
    }
    if (system("mkdir -p /tmp/nbt-tests")) {
    }
    unlink(NAV_STATE);
    g_step_ms = settle ? 400 : 33;
    FILE* flag = fopen(FLAG_WAZE, "w");   /* the reader is on only with the Waze arrows' flag: the test's own path */
    if (flag)
        fclose(flag);
    unlink(FLAG_NAV_OFF);
    unsigned short port;
    if (alt_open((const unsigned char*)"0123456789abcdef0123456789abcdef", &port)) {
        printf("FAIL alt_open\n");
        return 1;
    }
    while (g_msgs_at < g_msgs_n || g_clock_ms == 0)
        usleep(1000);
    usleep(200000);
    alt_close();
    watch();
    printf("%d writes of nav.state, %d key frames asked for, %d showUI\n", g_nwrites, g_keys, g_shows);
    /* every card written must be one of the reviewed readings (by road, distance, type) */
    char (*known)[300] = 0;
    int nk = 0;
    if (expected) {
        FILE* e = fopen(expected, "r");
        char line[600];
        while (e && fgets(line, sizeof(line), e)) {
            char* col[10];
            int c = 0;
            line[strcspn(line, "\r\n")] = 0;
            for (char* t = line; c < 10; ++c) {
                col[c] = t;
                t = strchr(t, '\t');
                if (!t) {
                    ++c;
                    break;
                }
                *t++ = 0;
            }
            if (c < 10 || strcmp(col[1], "1"))
                continue;
            known = realloc(known, sizeof(*known) * (size_t)(nk + 1));
            snprintf(known[nk++], 300, "%s|%s|%s|%s", col[2], col[5], col[8], col[9]);
        }
        if (e)
            fclose(e);
    }
    if (getenv("ALT_WRITES")) {   /* every write, one a line, as status type angle exit dist unit type2 lanes road */
        FILE* o = fopen(getenv("ALT_WRITES"), "w");
        for (i = 0; o && i < g_nwrites; ++i) {
            const char* keys[] = {"status=", "\ntype=", "\nangle=", "exitno=", "dist_text=", "\nunit=", "type2=", "lanes=", "road="};
            for (int k = 0; k < 9; ++k) {
                char v[200];
                field(g_writes[i], keys[k], v, sizeof(v));
                fprintf(o, "%s%s", k ? "\t" : "", v);
            }
            fprintf(o, "\n");
        }
        if (o)
            fclose(o);
    }
    int cards = 0;
    for (i = 0; i < g_nwrites; ++i) {
        char st[8], type[8], dist[16], lanes[48], road[160], key[300];
        field(g_writes[i], "status=", st, sizeof(st));
        if (strcmp(st, "1"))
            continue;
        ++cards;
        field(g_writes[i], "\ntype=", type, sizeof(type));
        field(g_writes[i], "dist_text=", dist, sizeof(dist));
        field(g_writes[i], "lanes=", lanes, sizeof(lanes));
        field(g_writes[i], "road=", road, sizeof(road));
        snprintf(key, sizeof(key), "%s|%s|%s|%s", type, dist, lanes, road);
        int found = !expected;
        for (int k = 0; k < nk && !found; ++k)
            found = !strcmp(known[k], key);
        if (!found) {
            ++bad;
            printf("FAIL written, not a reviewed reading: type %s, %s, lanes '%s', road '%s'\n", type, dist, lanes, road);
        }
    }
    printf("%d cards written%s, %d not reviewed\n", cards, expected ? "" : " (nothing to compare with)", bad);
    if (cards == 0) {
        printf("FAIL no card written\n");
        ++bad;
    }
    return bad != 0;
}
