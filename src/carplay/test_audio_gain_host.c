/* nbt_carplay host test: the state of cp_audio.c's gain limiter comes to rest (never the double's subnormal range).
 * SPDX-License-Identifier: GPL-3.0-only
 *
 *   gcc -std=gnu99 -O1 -Wall -Wextra -Isrc/carplay src/carplay/test_audio_gain_host.c -lpthread -lrt -ldl -lm -o test_gain
 *   ./test_gain        (exit 0 = every check passed; also with -m32 -mfpmath=387, the math of the QNX build)
 *
 * After music at +21 dB and 40 s at 0 dB or -6 dB the limiter's envelopes and filter states are those of a fresh one
 * and were subnormal at no frame on the way; at +21 dB in digital silence the crossover and the envelopes rest at 0;
 * the same through the two mixes as their threads call them, with nothing queued. Every sample stays as it was: music
 * with gaps through +3 .. +24, 0 and -6 dB has the checksum of the code before the change. The time a frame takes
 * after + dB and with a fresh state is printed only.
 */
#include "cp_audio.c"

#include <time.h>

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
int net_recvfrom(int s, void* b, int n, int t, struct net_addr* from) { (void)s; (void)b; (void)n; (void)t; (void)from; return -1; }
int net_udp(unsigned short port, unsigned short* bound) { (void)port; (void)bound; return -1; }
int aead_open(const unsigned char key[32], const unsigned char nonce[12], const unsigned char* aad, unsigned aadn,
              const unsigned char* in, unsigned n, unsigned char* out)
{
    (void)key; (void)nonce; (void)aad; (void)aadn; (void)in; (void)n; (void)out;
    return -1;
}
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
int decoder_rate(const struct decoder* d) { (void)d; return 0; }
int decoder_run(struct decoder* d, const unsigned char* in, unsigned n, short* out, unsigned max) { (void)d; (void)in; (void)n; (void)out; (void)max; return 0; }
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

#define FS 48000u
#define P21 45958   /* +21 dB */
#define M6 2053     /* -6 dB */

static unsigned g_seed;
static int noise(void)
{
    g_seed = g_seed * 1103515245u + 12345u;
    return (int)((g_seed >> 8) & 0xffff) - 32768;
}

/* any of the limiter's state in the subnormal range (each operation on it a microcode assist) */
static int subnormal(const struct gain_lim* g)
{
    const double v[] = {g->ll1, g->ll2, g->lh1, g->lh2, g->rl1, g->rl2, g->rh1, g->rh2, g->env_l, g->env_h,
                        g->gain_smooth};
    unsigned i;
    for (i = 0; i < sizeof(v) / sizeof(v[0]); ++i)
        if (fpclassify(v[i]) == FP_SUBNORMAL)
            return 1;
    return 0;
}

/* the filters and the envelopes as lim_reset leaves them */
static int at_rest(const struct gain_lim* g)
{
    return g->ll1 == 0.0 && g->ll2 == 0.0 && g->lh1 == 0.0 && g->lh2 == 0.0 && g->rl1 == 0.0 && g->rl2 == 0.0 &&
           g->rh1 == 0.0 && g->rh2 == 0.0 && g->env_l == 0.0 && g->env_h == 0.0;
}

/* frames seen, those with a subnormal state and the first of them */
struct seen {
    unsigned n, sub, first;
};
static void see(struct seen* s, const struct gain_lim* g)
{
    if (subnormal(g) && !s->sub++)
        s->first = s->n;
    ++s->n;
}

static double ns_per_frame(struct gain_lim* g, int q, unsigned n)
{
    struct timespec a, b;
    unsigned i;
    clock_gettime(CLOCK_MONOTONIC, &a);
    for (i = 0; i < n; ++i) {
        int l = noise() / 2, r = noise() / 2;
        lim_process(g, &l, &r, q);
    }
    clock_gettime(CLOCK_MONOTONIC, &b);
    return ((b.tv_sec - a.tv_sec) * 1e9 + (b.tv_nsec - a.tv_nsec)) / n;
}

/* 1. +21 dB for 1 s of music, then 40 s of music at `q` */
static void after_plus(int q, const char* name)
{
    struct gain_lim lim, ref;
    struct seen s = {0, 0, 0};
    double env_l, env_h, ns, ns_fresh;
    unsigned i;
    int rest;
    char what[240];
    lim_reset(&lim, 1.0);
    lim_reset(&ref, q / 4096.0);
    g_seed = 99;
    for (i = 0; i < 41 * FS; ++i) {
        int l = noise() / 2, r = noise() / 2;
        lim_process(&lim, &l, &r, i < FS ? P21 : q);
        see(&s, &lim);
    }
    rest = at_rest(&lim) && lim.warm == 0 && lim.gain_smooth == ref.gain_smooth;
    env_l = lim.env_l;
    env_h = lim.env_h;
    ns = ns_per_frame(&lim, q, 2 * FS);
    ns_fresh = ns_per_frame(&ref, q, 2 * FS);
    printf("      %s after +21 dB: %.1f ns a frame, with a fresh state %.1f (x %.1f)\n", name, ns, ns_fresh,
           ns / ns_fresh);
    snprintf(what, sizeof(what), "+21 dB, then 40 s at %s: the state as a fresh one's (envelopes %g / %g)", name, env_l,
             env_h);
    check(rest, what);
    snprintf(what, sizeof(what), "+21 dB, then 40 s at %s: subnormal at no frame (%u frames, first %u)", name, s.sub,
             s.first);
    check(!s.sub, what);
}

/* 2. music for 1 s, then 4 s of zeros, all at +21 dB */
static void silence_above(void)
{
    struct gain_lim lim;
    struct seen s = {0, 0, 0};
    unsigned i;
    char what[240];
    lim_reset(&lim, 1.0);
    g_seed = 7;
    for (i = 0; i < 5 * FS; ++i) {
        int l = i < FS ? noise() / 2 : 0, r = i < FS ? noise() / 2 : 0;
        lim_process(&lim, &l, &r, P21);
        see(&s, &lim);
    }
    snprintf(what, sizeof(what), "+21 dB in silence: crossover and envelopes at 0 (ll1 %g, rh2 %g, envelopes %g / %g)",
             lim.ll1, lim.rh2, lim.env_l, lim.env_h);
    check(at_rest(&lim), what);
    snprintf(what, sizeof(what), "+21 dB in silence: subnormal at no frame (%u frames, first %u)", s.sub, s.first);
    check(!s.sub, what);
}

/* 3. a mix as its thread calls it: 1 s of music and 4 s with nothing queued at +21 dB, then 40 s of music at 0 dB */
static void through_mix(const char* name, int queue, void (*mix)(short*, unsigned), struct gain_lim* lim)
{
    struct seen quiet = {0, 0, 0}, after = {0, 0, 0};
    unsigned i;
    int rest;
    short o[2];
    char what[240];
    for (i = 0; i < Q_N; ++i) {
        free(g_q[i].buf);
        memset(&g_q[i], 0, sizeof(g_q[i]));
        q_init(&g_q[i], i == Q_MEDIA ? "media" : "prompts", (unsigned)RATE * 4, 0);
    }
    lim_reset(lim, 1.0);
    g_m_fade = g_m_last_l = g_m_last_r = g_m_tail_l = g_m_tail_r = 0.0;
    g_duck = 1.0;
    g_elsewhere = g_ready = queue == Q_PROMPT;
    g_seed = 5;
    g_gain_q12 = P21;
    for (i = 0; i < 5 * FS; ++i) {
        const int l = noise() / 2, r = noise() / 2;
        if (i < FS)
            q_push(&g_q[queue], l, r);
        mix(o, 1);
        see(&quiet, lim);
    }
    rest = at_rest(lim);
    snprintf(what, sizeof(what), "%s at +21 dB, nothing queued: at rest (%s), subnormal at no frame (%u frames, first "
             "%u)", name, rest ? "yes" : "NO", quiet.sub, quiet.first);
    check(rest && !quiet.sub, what);
    for (i = 0; i < 41 * FS; ++i) {
        const int l = noise() / 2, r = noise() / 2;
        q_push(&g_q[queue], l, r);
        if (i == FS)
            g_gain_q12 = 4096;
        mix(o, 1);
        see(&after, lim);
    }
    rest = at_rest(lim);
    snprintf(what, sizeof(what), "%s after +21 dB, 40 s of music at 0 dB: at rest (%s), subnormal at no frame (%u "
             "frames, first %u)", name, rest ? "yes" : "NO", after.sub, after.first);
    check(rest && !after.sub, what);
    g_gain_q12 = 4096;
    g_elsewhere = g_ready = 0;
}

/* 4. the samples: per step 1 s of music, a gap, 1 s of music (loud and quiet stretches). The gaps are long enough for
 * the crossover (under 1 s) and the envelopes (2.5 s) to come to rest and, at 0 and -6 dB, for the old code's envelopes
 * to go subnormal (30 s). */
static void same_samples(void)
{
    static const struct { int q; unsigned gap; } step[] = {
        {5786, 4}, {8173, 4}, {11544, 4}, {16306, 4}, {23034, 4}, {32536, 4}, {45958, 4}, {64917, 4},
        {4096, 35}, {16306, 4}, {2053, 35}, {64917, 4}, {5786, 4}
    };
    /* of the code before the change, the same from x86-64 and x87 (gcc 15.2) */
    const unsigned long long want = 0xbffd591989c4462eULL;
    unsigned long long sum = 14695981039346656037ULL;   /* FNV-1a */
    struct gain_lim lim;
    unsigned k, i, n = 0;
    int level = 1;
    char what[200];
    lim_reset(&lim, 1.0);
    g_seed = 2026;
    for (k = 0; k < sizeof(step) / sizeof(step[0]); ++k)
        for (i = 0; i < (step[k].gap + 2) * FS; ++i, ++n) {
            const int music = i < FS || i >= (step[k].gap + 1) * FS;
            int l = 0, r = 0;
            if (i % 4800 == 0)
                level = 1 << ((unsigned)noise() % 12u);   /* full range down to 24 dB above the last bit */
            if (music) {
                l = noise() / level;
                r = noise() / level;
            }
            lim_process(&lim, &l, &r, step[k].q);
            sum = (sum ^ (unsigned)l) * 1099511628211ULL;
            sum = (sum ^ (unsigned)r) * 1099511628211ULL;
        }
    snprintf(what, sizeof(what), "%u s of music with gaps, +3 .. +24, 0 and -6 dB: every sample as before the change "
             "(%016llx, wanted %016llx)", n / FS, sum, want);
    check(sum == want, what);
}

int main(void)
{
    after_plus(4096, "0 dB");
    after_plus(M6, "-6 dB");
    silence_above();
    through_mix("the main mix", Q_MEDIA, mix_main, &g_main_lim);
    through_mix("the prompt mix", Q_PROMPT, mix_prompt, &g_prompt_lim);
    same_samples();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
