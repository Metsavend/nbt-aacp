/* nbt_carplay host test: lost sound packets over Wi-Fi (cp_audio.c): asked for again, put back in order, or covered.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 *   gcc -std=gnu99 -O1 -Wall -Wextra -Isrc/carplay src/carplay/test_audio_loss_host.c -lpthread -lrt -ldl -lm -o test_loss
 *   ./test_loss        (exit 0 = every check passed)
 *
 * The iPhone here sends a 441 Hz tone, 1024 frames a packet every 23 ms, loses some and answers the requests (or not).
 * The last part: the queue after a pause and after a skip, with packets that come 17 at a time as over Wi-Fi, one lot late.
 */
#include "cp_audio.c"

struct cp_options g_opt;
volatile int g_stop;
static long long g_clock = 1000000;
static int g_failed, g_checks;

void say(const char* fmt, ...) { (void)fmt; }
long long ms_now(void) { return g_clock; }
void sleep_ms(unsigned ms) { g_clock += ms; }
int file_read(const char* path, void* buf, unsigned size) { (void)path; (void)buf; (void)size; return -1; }
void flag_clear(const char* path) { (void)path; }
void flag_set(const char* path, const char* text) { (void)path; (void)text; }
unsigned get16(const unsigned char* p) { return (unsigned)(p[0] << 8 | p[1]); }
unsigned get32(const unsigned char* p) { return (unsigned)p[0] << 24 | (unsigned)p[1] << 16 | (unsigned)p[2] << 8 | p[3]; }
void put16le(unsigned char* p, unsigned v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); }
void put32le(unsigned char* p, unsigned v) { put16le(p, v); put16le(p + 2, v >> 16); }
void input_media_key(unsigned code) { (void)code; }
void net_close(int s) { (void)s; }
int net_udp(unsigned short port, unsigned short* bound) { (void)port; (void)bound; return -1; }
int audio_format(unsigned long long format, int* codec, int* rate, int* channels) { (void)format; (void)codec; (void)rate; (void)channels; return -1; }
struct bp* bp_add(struct bp* array, struct bp* v) { (void)array; return v; }
struct bp* bp_dict(void) { return 0; }
struct bp* bp_int(long long v) { (void)v; return 0; }
struct bp* bp_set(struct bp* dict, const char* key, struct bp* v) { (void)dict; (void)key; return v; }
struct bp* bp_uint(unsigned long long v) { (void)v; return 0; }
const char* codec_name(int codec) { (void)codec; return "?"; }
int decoder_channels(const struct decoder* d) { (void)d; return 2; }
void decoder_close(struct decoder* d) { (void)d; }
struct decoder* decoder_open(int codec, int rate, int channels) { (void)codec; (void)rate; (void)channels; return 0; }
int decoder_rate(const struct decoder* d) { (void)d; return 44100; }
void tel_call_pcm(const short* pcm, unsigned frames, unsigned channels, unsigned rate) { (void)pcm; (void)frames; (void)channels; (void)rate; }
void tel_ring_pcm(const short* pcm, unsigned frames, unsigned channels, unsigned rate) { (void)pcm; (void)frames; (void)channels; (void)rate; }
int tel_route(const char* audio_type) { (void)audio_type; return 0; }
void tel_stream(const char* audio_type, int open) { (void)audio_type; (void)open; }

static void check(int ok, const char* what)
{
    ++g_checks;
    if (!ok) {
        ++g_failed;
        printf("FAIL  %s\n", what);
    } else
        printf("ok    %s\n", what);
}


static unsigned g_packets = 120;
static int g_answers;                 /* the iPhone answers requests; 2: each twice, the second copy stays unread */
static unsigned g_sent, g_requests, g_wanted[64], g_wanted_n;
static long long g_due;
static int g_wired;
static long long g_teardown_ms, g_teardown_at;   /* the TEARDOWN this long after the last packet (0: 1 s, unmeasured) */

static int g_lot;   /* 17 packets in a row are lost; 2: and the queue has run dry when the next one comes */

static int lost(unsigned seq) { return g_lot ? seq >= 30 && seq < 47 : g_packets > 120 ? seq == 20 || seq == 650 : seq == 20 || seq == 50 || seq == 51 || seq == 90; }

static short tone_at(unsigned t) { return (short)(12000 * sin(2.0 * M_PI * 441.0 * t / 44100.0)); }

static int rtp(unsigned char* p, unsigned seq)   /* header, the time in 4 bytes, tag 16, nonce 8 */
{
    const unsigned ts = seq * 1024;
    memset(p, 0, 40);
    p[0] = 0x80;
    p[1] = 96;
    p[2] = (unsigned char)(seq >> 8);
    p[3] = (unsigned char)seq;
    p[4] = p[12] = (unsigned char)(ts >> 24);
    p[5] = p[13] = (unsigned char)(ts >> 16);
    p[6] = p[14] = (unsigned char)(ts >> 8);
    p[7] = p[15] = (unsigned char)ts;
    return 40;
}

int aead_open(const unsigned char key[32], const unsigned char nonce[12], const unsigned char* aad, unsigned aadn,
              const unsigned char* in, unsigned n, unsigned char* out)
{
    (void)key; (void)nonce; (void)aad; (void)aadn;
    memcpy(out, in, n - 16);
    return 0;
}

int decoder_run(struct decoder* d, const unsigned char* in, unsigned n, short* out, unsigned max)
{
    unsigned i;
    (void)d; (void)n; (void)max;
    for (i = 0; i < 1024; ++i)
        out[2 * i] = out[2 * i + 1] = tone_at(get32(in) + i);
    return 1024;
}

int net_sendto(int s, const void* b, int n, const struct net_addr* to)
{
    const unsigned char* p = (const unsigned char*)b;
    unsigned i;
    if (s == 2 && n == 8 && p[0] == 0x80 && p[1] == 0xd5 && to->port == 49508) {
        ++g_requests;
        for (i = 0; i < get16(p + 6) && g_answers; ++i)
            g_wanted[g_wanted_n++] = get16(p + 4) + i;
        if (g_answers == 2 && g_wanted_n == 1)
            g_wanted[g_wanted_n++] = get16(p + 4);
    }
    return 0;
}

int net_recvfrom(int s, void* b, int n, int t, struct net_addr* from)
{
    unsigned char* p = (unsigned char*)b;
    (void)n;
    memset(from, 0, sizeof(*from));
    from->port = 50000;
    if (s == 2) {   /* the control port */
        if (!g_wanted_n)
            return g_clock += t, -2;
        p[0] = 0x80;
        p[1] = 0xd6;
        p[2] = p[3] = 0;
        n = 4 + rtp(p + 4, g_wanted[0]);   /* in the order they came */
        memmove(g_wanted, g_wanted + 1, --g_wanted_n * sizeof(g_wanted[0]));
        return n;
    }
    while (g_sent < g_packets && lost(g_sent)) {
        if (g_lot == 2)
            g_q[Q_MEDIA].count = 0;
        ++g_sent;
        g_due += 23;
    }
    if (g_sent == g_packets) {
        if (!g_teardown_ms)
            g_s[2].closing = g_clock > g_due + 1000;
        else if (g_clock + t > (g_teardown_at = g_due - 23 + g_teardown_ms))
            g_s[2].closing = 1;   /* came while this receive waited: seen when it returns */
        return g_clock += t, -2;
    }
    if (g_clock + t < g_due)
        return g_clock += t, -2;
    if (g_clock < g_due)
        g_clock = g_due;
    g_due += 23;
    return rtp(p, g_sent++);
}

static void play(int answers)
{
    struct stream* s = &g_s[2];
    g_answers = answers;
    g_sent = g_requests = g_wanted_n = 0;
    g_due = g_clock + 23;
    g_rate = 44100;
    g_opt.wireless = !g_wired;
    free(g_q[Q_MEDIA].buf);
    memset(&g_q[Q_MEDIA], 0, sizeof(g_q[0]));
    q_init(&g_q[Q_MEDIA], "media", 44100 * 20, 0);
    memset(s, 0, sizeof(*s));
    s->type = 102;
    s->queue = Q_MEDIA;
    s->codec = CODEC_AAC_LC;
    s->dec = (struct decoder*)s;
    s->rate = 44100;
    s->channels = 2;
    s->data = 1;
    s->control = 2;
    s->on = 1;
    audio_stream_control(102, 49508);
    stream_thread(s);
}

/* the queue empty and waiting: 40 lots of 17 packets (395 ms), the 5th 150 ms late: how often it runs dry */
static unsigned dry_after_start(void)
{
    struct queue* q = &g_q[Q_MEDIA];
    const unsigned lot = 17 * 1024, was = q->dry;
    unsigned t, i, sent = 0;
    int l, r;
    for (t = 0; t < 40 * lot; ++t) {
        if (sent < 40 && t >= sent * lot + (sent == 4 ? 44100 * 15 / 100 : 0))
            for (++sent, i = 0; i < lot; ++i)
                q_push(q, 1, 1);
        q_take(q, &l, &r);
    }
    return q->dry - was;
}

int main(void)
{
    const struct queue* q = &g_q[Q_MEDIA];
    unsigned i, wrong = 0;
    int step = 0;
    play(1);
    for (i = 0; i < q->count; ++i)
        if (q->buf[2 * i] != (i ? tone_at(i - 1) : 0) && !wrong++)   /* resample() is one frame behind */
            printf("      %u frames, the first wrong one %u: %d, not %d\n", q->count, i, q->buf[2 * i], tone_at(i - 1));
    check(q->count == g_packets * 1024 && !wrong, "packets that come when asked for: the sound is whole, sample for sample");
    check(g_requests == 3 && g_s[2].came == 4 && !g_s[2].missing, "one request for each gap, also for two packets in a row");
    play(0);
    check(q->count == g_packets * 1024, "packets that never come: the sound keeps its length");
    for (i = 1; i < q->count; ++i) {
        const int d = abs(q->buf[2 * i] - q->buf[2 * i - 2]);
        step = d > step ? d : step;
    }
    printf("      largest step %d (the tone's own: 754)\n", step);
    check(step < 1000, "... and has no click");
    check(g_s[2].missing == 4 && g_requests > 3 && g_requests <= 9, "... asked for again, at most three times each");
    for (g_lot = 1; g_lot <= 2; ++g_lot) {
        play(0);
        check(q->count == (g_lot == 1 ? g_packets : g_packets - 47) * 1024 && g_s[2].missing == 17,
              g_lot == 1 ? "17 packets in a row that never come: the sound keeps its length"
                         : "... but no silence for them on top of a queue that ran dry");
    }
    g_lot = 0;
    g_packets = 700;
    play(2);
    for (i = wrong = 0; i < q->count; ++i)
        wrong += q->buf[2 * i] != (i ? tone_at(i - 1) : 0);
    check(q->count == g_packets * 1024 && !wrong && !g_s[2].missing,
          "an old answer read at the next request, 630 packets later, is not played (car 2026-12-17)");
    /* the TEARDOWN's answer, and the iPhone's next SETUP after it, wait until the stream is closed (car 2026-12-17:
     * 500 ms after each TEARDOWN, the music after a call that much later) */
    g_packets = 40;
    g_teardown_ms = 5;
    for (g_wired = 1; g_wired >= 0; --g_wired) {
        play(1);
        printf("      closed %lld ms after the TEARDOWN\n", g_clock - g_teardown_at);
        check(g_clock - g_teardown_at <= 50, g_wired ? "a TEARDOWN 5 ms after the last packet: closed within 50 ms (wired)"
                                                     : "... and over Wi-Fi");
    }
    free(g_q[Q_MEDIA].buf);
    q_init(&g_q[Q_MEDIA], "media", RATE * 4, RATE / 4);   /* as audio_start */
    audio_set_playing(1);
    audio_set_playing(0);
    audio_set_playing(1);
    check(!dry_after_start(), "paused on the iPhone and played again: no drop-out when packets come 150 ms late");
    audio_media_pause();
    audio_media_resume();
    check(!dry_after_start(), "... after the pause key");
    audio_media_skip();
    check(!dry_after_start(), "... after next / previous");
    free(g_q[Q_MEDIA].buf);
    printf("%d checks, %s\n", g_checks, g_failed ? "FAILED" : "all passed");
    return g_failed != 0;
}
