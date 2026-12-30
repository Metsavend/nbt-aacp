// Host test: Android Auto's sound through aa_media_out.cpp to f3 (input_multich_0, 44.1 kHz), sample by sample.
// SPDX-License-Identifier: GPL-3.0-only
//
//   g++ -std=gnu++0x -O1 -Wall -Isrc/android_auto src/android_auto/test_aa_audio_host.cpp -lpthread -ldl -lm -o test_aa
//   ./test_aa        (exit 0 = every check passed)
//
// The phone's music (48 kHz) goes stream -> queue -> mix -> gain -> 48 -> 44.1 kHz (fillMulti). At the level setting's
// 0 dB what f3 gets must be the music through the converter of hq_resample.h and nothing else, bit for bit: from the
// start (after the 4 ms fade-in), after a guidance prompt (once the duck is back) and after the level went to +3 dB and
// back. Tones keep their level with the rest at the 16-bit floor; 16 kHz guidance is converted as cleanly; the phone's
// bytes are reported played exactly (flow control). After +21 dB the limiter's state ends as a fresh one's, never
// subnormal, and a mix that takes 5 ms does not slow the writer down (a model input freeing a buffer every 21.3 ms).
// The short ways of 2026-12-29 (music copied instead of mixed, silence when nothing plays, packets queued at once, many frames converted in one call) leave the same
// samples and state.
#include "aa_media_out.cpp"
#include "../carplay/hq_resample.h"   // (aa_media_out.cpp has it since 2026-12-13; here for the ideal output)

#include <vector>

using namespace nbt::mediaout;

static int g_failed, g_checks;
static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) ++g_failed;
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
}

static unsigned g_seed = 12345;
static int noise() {
    g_seed = g_seed * 1103515245u + 12345u;
    return (int)((g_seed >> 8) & 0xffff) - 32768;
}

static size_t g_acked[32];
static void acked(uint8_t ch, size_t bytes, void*) { g_acked[ch & 31] += bytes; }

// as start() leaves it, without the A2I library and threads
static void fresh() {
    for (int i = 0; i < S_N; ++i) { free(g_s[i].buf); memset(&g_s[i], 0, sizeof(g_s[i])); }
    initStreams();
    memset(&g_rs, 0, sizeof(g_rs));
    g_mainLim.reset(1.0);
    g_promptLim.reset(1.0);
    g_mFade = g_mLastL = g_mLastR = g_mTailL = g_mTailR = 0.0;
    g_duck = 1.0;
    g_elsewhere = g_ready = g_voiceMedia = false;
    g_gainQ12 = 4096;
    g_main.multich = true;
    g_running = true;
    memset(g_acked, 0, sizeof(g_acked));
    setConsumedCallback(acked, 0);
}

// least squares: the tone of `hz` in x (one channel of `stride`), its level against amp (dB) and the rest (dB)
static void tone(const int16_t* x, unsigned n, unsigned stride, double rate, double hz, double amp, double* level,
                 double* rest) {
    const double w = 2.0 * M_PI * hz / rate;
    double ss = 0, cc = 0, sc = 0, xs = 0, xc = 0, e = 0;
    for (unsigned i = 0; i < n; ++i) {
        const double s = sin(w * i), c = cos(w * i), v = x[i * stride];
        ss += s * s; cc += c * c; sc += s * c; xs += v * s; xc += v * c;
    }
    const double det = ss * cc - sc * sc, a = (xs * cc - xc * sc) / det, b = (xc * ss - xs * sc) / det;
    for (unsigned i = 0; i < n; ++i) {
        const double d = x[i * stride] - a * sin(w * i) - b * cos(w * i);
        e += d * d;
    }
    *level = 20.0 * log10(sqrt(a * a + b * b) / amp);
    *rest = 10.0 * log10((e / n) / ((a * a + b * b) / 2.0) + 1e-30);
}

// `frames` stereo 48 kHz frames of `in` to the phone's media channel in 20 ms packets, f3's output pulled in step
// (0.2 s ahead first, as the reserve); `hook` before each packet with the output frame number. Returns the frames made.
static unsigned play(const std::vector<int16_t>& in, unsigned frames, std::vector<int16_t>& out,
                     void (*hook)(unsigned)) {
    const unsigned pkt = 960;
    unsigned at = 0, made = 0;
    out.assign((size_t)frames * kMultiChannels, 0);
    while (at < 9600) { onAudio(9, (const uint8_t*)&in[2 * at], pkt * 4); at += pkt; }
    while (at + pkt <= frames) {
        if (hook) hook(made);
        onAudio(9, (const uint8_t*)&in[2 * at], pkt * 4);
        at += pkt;
        const unsigned want = (unsigned)((unsigned long long)(at - 9600) * kMultiRate / kRate) - made;
        fillMulti(&out[(size_t)made * kMultiChannels], want);
        made += want;
        reportConsumed();
    }
    return made;
}

// what f3 must get: the music with mixMain's fade-in (4 ms from 0) through the converter, nothing else
struct Collect { std::vector<int16_t>* v; };
static void collect(void* c, int l, int r) { ((Collect*)c)->v->push_back((int16_t)l); ((Collect*)c)->v->push_back((int16_t)r); }
static std::vector<int16_t> ideal(const std::vector<int16_t>& in, unsigned frames) {
    std::vector<int16_t> v;
    Collect c = {&v};
    struct hqrs h;
    memset(&h, 0, sizeof(h));
    hqrs_init(&h, 48000, 44100);
    double fade = 0.0;
    for (unsigned i = 0; i < frames; ++i) {
        int l = in[2 * i], r = in[2 * i + 1];
        if (fade < 1.0) {
            fade += 1.0 / 192.0;
            if (fade > 1.0) fade = 1.0;
            l = (int)((double)l * fade);
            r = (int)((double)r * fade);
        }
        hqrs_push(&h, l, r, collect, &c);
    }
    return v;
}

static unsigned firstOff(const std::vector<int16_t>& out, const std::vector<int16_t>& want, unsigned from,
                         unsigned to) {
    // the mix on channels 0 / 1 (what 2014 software plays of f3's input) and 2 / 3 (2013 software), 4..7 silent
    for (unsigned k = from; k < to; ++k)
        for (unsigned c = 0; c < kMultiChannels; ++c) {
            const int got = out[(size_t)k * kMultiChannels + c], w = c < 4 ? want[2 * k + c % 2] : 0;
            if (got == w) continue;
            printf("      frame %u, channel %u: %d, wanted %d\n", k, c, got, w);
            return k;
        }
    return to;
}

static void guidanceAtHalfSecond(unsigned k) {   // a 16 kHz mono prompt of 0.25 s at 0.5 s
    static bool sent;
    if (k == 0) sent = false;
    if (sent || k < 22050) return;
    sent = true;
    onState(8, true, 16000, 1);
    std::vector<int16_t> p(4000);
    for (unsigned i = 0; i < p.size(); ++i) p[i] = (int16_t)lrint(8000.0 * sin(2.0 * M_PI * 1000.0 * i / 16000.0));
    onAudio(8, (const uint8_t*)&p[0], p.size() * 2);
    onState(8, false, 0, 0);
}

static void gainUpAndBack(unsigned k) {   // +3 dB from 0.5 s to 1 s
    if (k >= 22050 && k < 44100) g_gainQ12 = 5786;
    else g_gainQ12 = 4096;
}

static long long usNow() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

// any of the limiter's state in the double's subnormal range (each operation on it a microcode assist)
static bool subnormal(const GainLimiter& g) {
    const double v[] = {g.ll1, g.ll2, g.lh1, g.lh2, g.rl1, g.rl2, g.rh1, g.rh2, g.envL, g.envH, g.gainSmooth};
    for (unsigned i = 0; i < sizeof(v) / sizeof(v[0]); ++i)
        if (fpclassify(v[i]) == FP_SUBNORMAL) return true;
    return false;
}
static bool atRest(const GainLimiter& g) {
    return g.ll1 == 0.0 && g.ll2 == 0.0 && g.lh1 == 0.0 && g.lh2 == 0.0 && g.rl1 == 0.0 && g.rl2 == 0.0 &&
           g.rh1 == 0.0 && g.rh2 == 0.0 && g.envL == 0.0 && g.envH == 0.0 && g.warm == 0;
}
// ns per frame of noise at `q`
static double nsPerFrame(GainLimiter& g, int q, unsigned n) {
    const long long t = usNow();
    for (unsigned i = 0; i < n; ++i) { int l = noise() / 2, r = noise() / 2; g.process(l, r, q); }
    return (usNow() - t) * 1000.0 / n;
}

// a model input of 3 buffers of 1024 frames that plays one every 21.33 ms from g_devT0 (GetNotification waits for a
// free one); the mix takes g_fillUs
static long long g_devT0;
static unsigned g_devGot, g_fillUs;
static unsigned devPlayed() { return (unsigned)((usNow() - g_devT0) * 48 / 1024000); }
static int devNotify(void*) { while (g_devGot >= 3 + devPlayed()) usleep(100); return 0; }
static int devGetbuf(void*, void** b, size_t* n) {
    static int16_t pkg[2 * 1024];
    if (g_devGot >= 3 + devPlayed()) return kNoBuffer;
    ++g_devGot;
    *b = pkg; *n = sizeof(pkg);
    return 0;
}
static uint32_t g_devFlags[3];   // of the first three packages
static unsigned g_devWrites;
static int devWrite(void*, const void*, size_t, uint32_t flags) {
    if (g_devWrites < 3) g_devFlags[g_devWrites] = flags;
    ++g_devWrites;
    return 0;
}
static void slowFill(int16_t* o, size_t frames) {
    memset(o, 0, frames * 4);
    const long long t = usNow();
    while (usNow() - t < g_fillUs) {}
}
// 2 s of the writer's pump: packages written and the buffers the input played (+3 in reserve)
static void paced(unsigned fillUs, unsigned* written, unsigned* slots, bool multich = false) {
    a_notify = devNotify; a_getbuf = devGetbuf; a_write = devWrite;
    Out o;
    memset(&o, 0, sizeof(o));
    o.name = "test"; o.h = &o; o.rate = kRate; o.frameBytes = 4; o.pkgBytes = 4096; o.pkgs = 3;
    o.pkgMs = (long long)o.pkgBytes / o.frameBytes * 1000 / o.rate;   // as openWith
    o.multich = multich;
    g_fillUs = fillUs; g_devGot = 0; g_devWrites = 0; g_devT0 = usNow();
    while (usNow() - g_devT0 < 2000000) pump(o, slowFill);
    *written = (unsigned)o.writes;
    *slots = 3 + devPlayed();
}

// `n` frames of music from `in` on the way to the car: queued, playing (past the reserve and the fade-in), nothing else
static void playing(const std::vector<int16_t>& in, unsigned n) {
    static int16_t o[2 * 256];
    fresh();
    onAudio(9, (const uint8_t*)&in[0], n * 4);
    mixMain(o, 256);
}
// the mix until the music's queue is empty (at most 2 s)
static void playOut(int16_t* o) {
    for (unsigned i = 0; i < 100 && g_s[S_MEDIA].count; ++i) mixMain(o, g_s[S_MEDIA].count < 1024 ? g_s[S_MEDIA].count : 1024);
}
static bool sameLimiter(const GainLimiter& a, const GainLimiter& b) {
    return a.ll1 == b.ll1 && a.ll2 == b.ll2 && a.lh1 == b.lh1 && a.lh2 == b.lh2 && a.rl1 == b.rl1 && a.rl2 == b.rl2 &&
           a.rh1 == b.rh1 && a.rh2 == b.rh2 && a.envL == b.envL && a.envH == b.envH && a.gainSmooth == b.gainSmooth &&
           a.warm == b.warm;
}

static void nextOf(void* at, int* l, int* r) {
    const int16_t*& s = *(const int16_t**)at;
    *l = s[0]; *r = s[1];
    s += 2;
}

int main() {
    const unsigned frames = 48000 * 3;
    std::vector<int16_t> in(2 * frames), out;
    char what[200];

    // 1. noise at 0 dB: f3 gets the converter's frames, bit for bit (until 2026-12-13: the crossover's all-pass at 0 dB
    // and a straight line from 48 to 44.1 kHz)
    g_seed = 4242;
    for (unsigned i = 0; i < 2 * frames; ++i) in[i] = (int16_t)noise();
    std::vector<int16_t> want = ideal(in, frames);
    fresh();
    unsigned made = play(in, frames, out, 0);
    unsigned k = firstOff(out, want, 0, made);
    snprintf(what, sizeof(what), "AA music at 0 dB: f3 gets the music through the converter, bit for bit, from the "
             "first frame (%u of %u)", k, made);
    check(k == made && made > 120000, what);

    // 2. a guidance prompt (16 kHz) over the music: ducked, then bit for bit again once the duck is back up
    fresh();
    made = play(in, frames, out, guidanceAtHalfSecond);
    k = firstOff(out, want, 88200, made);
    snprintf(what, sizeof(what), "after a guidance prompt: bit for bit again from 2 s on, the duck exactly 1 (%.17g)",
             g_duck);
    check(k == made && g_duck == 1.0, what);
    check(firstOff(out, want, 23000, 25000) < 25000, "during the prompt the music is ducked / mixed (not bit for bit)");
    {   // the prompt ends near 0.72 s; the duck takes 0.41 s back up from x0.25: 0.82-0.91 s is the music alone, lower
        double eOut = 0.0, eIn = 0.0;
        for (unsigned j = 36000; j < 40000; ++j) {
            const double ol = out[(size_t)j * kMultiChannels], orr = out[(size_t)j * kMultiChannels + 1];
            eOut += ol * ol + orr * orr;
            eIn += (double)want[2 * j] * want[2 * j] + (double)want[2 * j + 1] * want[2 * j + 1];
        }
        snprintf(what, sizeof(what), "the duck coming back up after the prompt (0.82-0.91 s): the music %.1f dB down",
                 10.0 * log10(eOut / eIn));
        check(eOut < 0.5 * eIn && eOut > 0.01 * eIn, what);
    }

    // 3. the level to +3 dB and back to 0 dB: bit for bit again (the glide ends on 1.0 exactly)
    fresh();
    made = play(in, frames, out, gainUpAndBack);
    k = firstOff(out, want, 88200, made);
    snprintf(what, sizeof(what), "level +3 dB and back to 0 dB: bit for bit again from 2 s on (gain %.17g)",
             g_mainLim.gainSmooth);
    check(k == made && g_mainLim.gainSmooth == 1.0, what);

    // 4. tones: level and the rest at f3 (the straight line: -1.3 dB and -22 dB at 10 kHz, -5.3 dB at 20 kHz)
    static const double hz[] = {1000.0, 10000.0, 18000.0, 20000.0};
    for (unsigned q = 0; q < 4; ++q) {
        for (unsigned i = 0; i < frames; ++i)
            in[2 * i] = in[2 * i + 1] = (int16_t)lrint(20000.0 * sin(2.0 * M_PI * hz[q] * i / 48000.0));
        fresh();
        made = play(in, frames, out, 0);
        double level, rest;
        tone(&out[8192 * kMultiChannels], made - 8192, kMultiChannels, 44100.0, hz[q], 20000.0, &level, &rest);
        snprintf(what, sizeof(what), "AA %.0f Hz at f3: %+.4f dB, rest %.1f dB (16-bit floor -91)", hz[q], level, rest);
        check(fabs(level) < 0.01 && rest < -88.0, what);
    }

    // 5. guidance at 16 kHz alone: 16 -> 48 -> 44.1 kHz, clean; and every byte of it reported played
    for (unsigned q = 0; q < 2; ++q) {
        const double f = q ? 6000.0 : 1000.0;
        fresh();
        onState(8, true, 16000, 1);
        std::vector<int16_t> p(16000);   // 1 s (the queue holds up to 92000 frames at 48 kHz)
        for (unsigned i = 0; i < p.size(); ++i) p[i] = (int16_t)lrint(16000.0 * sin(2.0 * M_PI * f * i / 16000.0));
        onAudio(8, (const uint8_t*)&p[0], p.size() * 2);
        onState(8, false, 0, 0);
        std::vector<int16_t> o((size_t)48000 * kMultiChannels);
        fillMulti(&o[0], 48000);
        reportConsumed();
        double level, rest;
        tone(&o[4096 * kMultiChannels], 36000, kMultiChannels, 44100.0, f, 16000.0, &level, &rest);
        snprintf(what, sizeof(what), "AA guidance 16 kHz, %.0f Hz at f3: %+.4f dB, rest %.1f dB; %zu of %zu bytes acked",
                 f, level, rest, g_acked[8], p.size() * 2);
        check(fabs(level) < 0.01 && rest < -85.0 && g_acked[8] + 6 >= p.size() * 2 && g_acked[8] <= p.size() * 2, what);
    }

    // 6. the limiter's crossover only where it is used (2026-12-13; it ran all the time): at 0 dB it rests and every
    // sample passes; to +3 dB the gain holds at 1 for its 960 frames from rest, then rises
    {
        GainLimiter lim;
        lim.reset(1.0);
        bool rest = true, held = true;
        g_seed = 31;
        for (unsigned i = 0; i < 24000 + 960 + 10; ++i) {
            const int x = noise() / 4;
            int l = x, r = x;
            lim.process(l, r, i < 24000 ? 4096 : 5786);
            if (i < 24000) rest = rest && lim.ll1 == 0.0 && lim.lh1 == 0.0 && lim.warm == 0 && l == x && r == x;
            else if (i < 24000 + 960) held = held && lim.gainSmooth == 1.0;
            else if (i == 24000 + 961) held = held && lim.gainSmooth > 1.0;
        }
        check(rest, "AA limiter at 0 dB: the crossover rests (no work, state 0), every sample as it came");
        check(held, "AA limiter to +3 dB: the gain held at 1 for the crossover's 960 frames from rest, then rising");

        // below 0 dB (-6 dB: x 2053 / 4096): after the glide each sample times the gain, rounded
        GainLimiter low;
        low.reset(1.0);
        bool scaled = true;
        g_seed = 77;
        for (unsigned i = 0; i < 24000; ++i) {
            const int x = noise();
            int l = x, r = -x;
            low.process(l, r, 2053);
            const double v = x * (2053.0 / 4096.0);
            const int w = (int)(v >= 0.0 ? v + 0.5 : v - 0.5);
            if (i >= 16000) scaled = scaled && l == w && r == -w;
        }
        check(scaled && low.gainSmooth == 2053.0 / 4096.0, "AA limiter at -6 dB: every sample x 0.50122, rounded (after "
              "the glide)");
    }

    // 7. +21 dB, then 0 dB and -6 dB (2026-12-21: the envelopes decayed into the subnormal range ~30 s after a + dB
    // setting and stayed there, slow on every frame for good): the state ends as a fresh one's and is never subnormal;
    // above 0 dB in silence (paused music: the mix still runs) the crossover rests at 0 as well
    {
        GainLimiter lim, ref;
        lim.reset(1.0);
        ref.reset(1.0);
        g_seed = 99;
        unsigned firstSub = 0;
        bool sub = false;
        for (unsigned i = 0; i < 48000 * 41; ++i) {   // +21 dB 1 s, 0 dB 20 s, -6 dB 20 s
            const int q = i < 48000 ? 45958 : i < 48000 * 21 ? 4096 : 2053;
            int l = noise() / 2, r = noise() / 2;
            lim.process(l, r, q);
            if (!sub && subnormal(lim)) { sub = true; firstSub = i; }
        }
        const bool rest = atRest(lim) && lim.gainSmooth == 2053.0 / 4096.0;
        const double envL = lim.envL, envH = lim.envH;
        const double nsAfter = nsPerFrame(lim, 2053, 480000), nsFresh = nsPerFrame(ref, 2053, 480000);
        snprintf(what, sizeof(what), "AA limiter after +21 dB, 40 s at 0 / -6 dB: state as fresh (%s), never subnormal "
                 "(%s, frame %u); envelopes %g / %g; %.1f ns a frame, fresh %.1f", rest ? "yes" : "NO",
                 sub ? "WAS" : "ok", firstSub, envL, envH, nsAfter, nsFresh);
        check(rest && !sub, what);

        GainLimiter quiet;
        quiet.reset(1.0);
        g_seed = 7;
        sub = false; firstSub = 0;
        for (unsigned i = 0; i < 48000 * 5; ++i) {   // music 1 s, then 4 s of zeros, all at +21 dB
            int l = i < 48000 ? noise() / 2 : 0, r = i < 48000 ? noise() / 2 : 0;
            quiet.process(l, r, 45958);
            if (!sub && subnormal(quiet)) { sub = true; firstSub = i; }
        }
        snprintf(what, sizeof(what), "AA limiter at +21 dB in silence: crossover and envelopes rest at 0 (%s), never "
                 "subnormal (%s, frame %u)", quiet.ll1 == 0.0 && quiet.rh2 == 0.0 && quiet.envL == 0.0 &&
                 quiet.envH == 0.0 ? "yes" : "NO", sub ? "WAS" : "ok", firstSub);
        check(!sub && quiet.ll1 == 0.0 && quiet.ll2 == 0.0 && quiet.lh1 == 0.0 && quiet.lh2 == 0.0 && quiet.rl1 == 0.0 &&
              quiet.rl2 == 0.0 && quiet.rh1 == 0.0 && quiet.rh2 == 0.0 && quiet.envL == 0.0 && quiet.envH == 0.0, what);
    }

    // 8. the writer's pace: the next package is due a package time after the last one was asked for, so the mix's
    // time does not add to the period (until 2026-12-21 it did: with 5 ms of mix the input ran short of packages)
    for (unsigned q = 0; q < 2; ++q) {
        unsigned written = 0, slots = 0;
        paced(q ? 5000 : 0, &written, &slots);
        snprintf(what, sizeof(what), "AA writer with %u ms of mix: %u packages for the input's %u in 2 s", q ? 5 : 0,
                 written, slots);
        check(written + 1 >= slots && written <= slots, what);
        paced(0, &written, &slots, q != 0);
        check(g_devFlags[0] == (q ? 0xb0100800u : 0) && !g_devFlags[1] && !g_devFlags[2],
              q ? "AA f3's input: the first package says stereo, 44.1 kHz" : "AA stereo input: no layout");
    }

    // 9. while only music plays at 0 dB the mix copies it (2026-12-29); anything else goes through the loop, and what the
    // copy leaves behind is what the loop would have left
    g_seed = 909;
    for (unsigned i = 0; i < 2 * frames; ++i) in[i] = (int16_t)noise();
    {
        static int16_t o[2 * 1024];
        const uint8_t prompt[2 * 3000] = {0};   // more than the reserve of 2400 frames
        playing(in, 20000);
        bool ok = mixCopy(o, 1024, 4096) == 1024 && !memcmp(o, &in[2 * 256], sizeof(o)) &&
                  g_s[S_MEDIA].out == 256 + 1024 && g_s[S_MEDIA].count == 20000 - 256 - 1024;
        check(ok, "only music at 0 dB: copied, the queue 1024 frames on");
        bool only = !mixCopy(o, 64, 5786);
        g_s[S_MEDIA].waiting = true; only = only && !mixCopy(o, 64, 4096); g_s[S_MEDIA].waiting = false;
        g_s[S_MEDIA].cutFlag = true; only = only && !mixCopy(o, 64, 4096); g_s[S_MEDIA].cutFlag = false;
        g_mFade = 0.5; only = only && !mixCopy(o, 64, 4096); g_mFade = 1.0;
        g_duck = 0.5; only = only && !mixCopy(o, 64, 4096); g_duck = 1.0;
        g_mainLim.envH = 1.0; only = only && !mixCopy(o, 64, 4096); g_mainLim.envH = 0.0;
        g_mainLim.warm = 1; only = only && !mixCopy(o, 64, 4096); g_mainLim.warm = 0;
        g_mainLim.gainSmooth = 0.99; only = only && !mixCopy(o, 64, 4096); g_mainLim.gainSmooth = 1.0;
        g_elsewhere = g_voiceMedia = true; only = only && !mixCopy(o, 64, 4096); g_elsewhere = g_voiceMedia = false;
        g_s[S_SYSTEM].waiting = false; only = only && !mixCopy(o, 64, 4096); g_s[S_SYSTEM].waiting = true;
        onAudio(8, prompt, 2 * 1000); only = only && mixCopy(o, 64, 4096) == 64;    // its reserve is still being collected
        onAudio(8, prompt, sizeof(prompt)); only = only && !mixCopy(o, 64, 4096);
        g_elsewhere = true; only = only && mixCopy(o, 64, 4096) == 64;              // it goes to the prompt output
        check(only, "a level, the reserve, a cut, a fade, the duck, the limiter's rest, a prompt: mixed");
    }

    // 9b. "Music in navigation": at 100 % the prompt is added to the music (not copied past), at 0 % only the prompt is left
    {
        static int16_t o[2 * 64];
        bool ok = true;
        for (int pct = 0; pct <= 100; pct += 100) {
            fresh();
            for (int i = 0; i < 64; ++i) { g_s[S_MEDIA].put(2000 + i, -i); g_s[S_GUIDE].put(1000, 1000); }
            g_s[S_MEDIA].waiting = g_s[S_GUIDE].waiting = false;
            g_mFade = 1.0; g_duckPercent = pct; g_duck = pct ? 1.0 : kDuckStep;   // 0 %: the ramp's last step
            mixMain(o, 64);
            for (int i = 0; i < 64; ++i)
                ok = ok && o[2 * i] == 1000 + (pct ? 2000 + i : 0) && o[2 * i + 1] == 1000 - (pct ? i : 0);
        }
        g_duckPercent = 25;
        check(ok, "music in navigation: 100 % music and prompt, 0 % only the prompt");
    }

    // 10. the queue runs dry right after a copy: the sound dies away from the last sample copied
    {
        static int16_t o[2 * 1024];
        in[2 * 9999] = 30000; in[2 * 9999 + 1] = -20000;
        playing(in, 10000);
        playOut(o);
        const bool last = g_mLastL == 30000.0 && g_mLastR == -20000.0;
        mixMain(o, 2);
        snprintf(what, sizeof(what), "dry after a copy: %d %d, %d %d after 30000 -20000", o[0], o[1], o[2], o[3]);
        check(last && o[0] == 29550 && o[1] == -19700 && o[2] == 29106 && o[3] == -19404, what);
    }

    // 11. the level to +21 dB and back while music plays: every sample and the limiter's state as frame by frame, up to and
    // into the copy (its envelopes take about 2.3 s to rest)
    {
        static int16_t o[2 * 1024];
        unsigned at = 256, fed = 20480, off = 0, copied = 0;
        GainLimiter ref;
        playing(in, fed);
        ref.reset(1.0);
        bool state = true;
        for (unsigned pkg = 0; at + 1024 <= fed; ++pkg) {
            const int q = pkg >= 2 && pkg < 5 ? 45958 : 4096;
            g_gainQ12 = q;
            if (fed + 1024 <= frames) { onAudio(9, (const uint8_t*)&in[2 * fed], 1024 * 4); fed += 1024; }
            copied += ref.through(q);
            mixMain(o, 1024);
            for (unsigned i = 0; i < 1024; ++i, ++at) {
                int l = in[2 * at], r = in[2 * at + 1];
                ref.process(l, r, q);
                clamp(l); clamp(r);
                off += o[2 * i] != l || o[2 * i + 1] != r;
            }
            state = state && sameLimiter(ref, g_mainLim);
        }
        snprintf(what, sizeof(what), "level +21 dB and back: as frame by frame (%u samples off, the limiter's state %s), %u "
                 "packages copied", off, state ? "the same" : "NOT the same", copied);
        check(!off && state && copied > 8 && atRest(g_mainLim), what);
    }

    // 12. a packet of 48 kHz stereo goes into the queue at once: the same ring as frame by frame, also round its end, when it
    // overflows (the oldest go) and for a packet longer than the ring
    {
        Stream a, b;
        a.init("a", 48000, 2, 1, 1, 1); b.init("b", 48000, 2, 1, 1, 1);
        std::vector<int16_t> big(2 * 200000 + 1);
        for (unsigned i = 0; i < big.size(); ++i) big[i] = (int16_t)noise();
        bool same = true;
        unsigned rounds = 0;
        for (unsigned k = 0; k < 400; ++k) {
            const unsigned n = k % 40 == 39 ? 90000 + (unsigned)(noise() + 32768) : (unsigned)(noise() + 32768) % 5000;
            const uint8_t* pcm = (const uint8_t*)&big[0] + k % 2;   // also from an odd address
            a.putAll(pcm, n);
            for (unsigned i = 0; i < n; ++i) { int16_t f[2]; memcpy(f, pcm + 4 * i, 4); b.put(f[0], f[1]); }
            same = same && a.rd == b.rd && a.count == b.count && a.cut == b.cut && !memcmp(a.buf, b.buf, a.cap * 4);
            int al = 0, ar = 0, bl = 0, br = 0;
            for (unsigned t = (unsigned)(noise() + 32768) % 6000; t--;) {
                rounds += a.rd + 1 == a.cap;
                same = same && a.take(al, ar) == b.take(bl, br) && al == bl && ar == br && a.rd == b.rd && a.count == b.count;
            }
        }
        snprintf(what, sizeof(what), "packets into the queue at once: the same as frame by frame (%llu frames overflowed, "
                 "%u times round)", a.cut, rounds);
        check(same && a.cut > 100000 && rounds > 5, what);
        free(a.buf); free(b.buf);
    }

    // 13. the converter many frames at a time (hqrs_block) against frame by frame (hqrs_pull): the same samples and the
    // same place in the input, whatever the lots, with silence in between, with SSE and without, up and down
    for (int simd = 0; simd < 2; ++simd) {
        const int was = g_hqrs_simd;
#if defined(HQRS_SSE)
        g_hqrs_simd = simd;
#else
        g_hqrs_simd = 0;
#endif
        std::vector<int16_t> x(in.begin(), in.begin() + 2 * 40000);
        for (unsigned i = 0; i < x.size(); ++i) if (i / 2 % 9000 > 8000) x[i] = 0;
        for (unsigned i = 2000; i < 2400; ++i) x[i] = (int16_t)(i / 80 % 2 ? 32767 : -32768);   // clamped sums
        bool same = true;
        unsigned made[2] = {0, 0};
        for (unsigned dir = 0; dir < 2; ++dir) {
            struct hqrs a, b;
            memset(&a, 0, sizeof(a)); memset(&b, 0, sizeof(b));
            hqrs_init(&a, dir ? 44100 : 48000, dir ? 48000 : 44100); hqrs_init(&b, dir ? 44100 : 48000, dir ? 48000 : 44100);
            const int16_t* next = &x[0];
            for (unsigned at = 0, lots = 0; at < 39000 && lots < 10000; ++lots) {
                int16_t o[2 * 300];
                unsigned used = 99;
                const unsigned n = (unsigned)(noise() + 32768) % 130, want = (unsigned)(noise() + 32768) % 300;
                const unsigned got = hqrs_block(&a, &x[2 * at], n, &used, o, want);
                at += used;
                for (unsigned i = 0; i < got; ++i) {
                    int l, r;
                    hqrs_pull(&b, nextOf, &next, &l, &r);
                    same = same && o[2 * i] == l && o[2 * i + 1] == r;
                }
                same = same && used <= n && (got == want || used == n);
                // input it took with nothing to show for it yet: frame by frame that comes with the next output
                if (got == want) same = same && next == &x[2 * at] && a.w == b.w && a.pos == b.pos && a.zeros == b.zeros;
                made[dir] += got;
            }
        }
        g_hqrs_simd = was;
        snprintf(what, sizeof(what), "the converter many frames at a time, %s: as frame by frame (%u and %u frames)",
                 simd ? "SSE" : "x87", made[0], made[1]);
        check(same && made[0] > 35000 && made[1] > 42000, what);
    }

    // 14. nothing plays: silence at once, but only when the last sample has died away and no prompt is due
    {
        static int16_t o[2 * 1024];
        playing(in, 6000);
        playOut(o);
        bool ok = !mixCopy(o, 64, 4096);          // still !waiting: the loop counts it as dry
        mixMain(o, 64);
        ok = ok && g_s[S_MEDIA].dry == 1 && !mixCopy(o, 64, 4096) && o[0] && o[126];   // dying away
        mixMain(o, 1024);
        memset(o, 1, sizeof(o));
        ok = ok && mixCopy(o, 1024, 4096) == 1024 && !o[0] && !memcmp(o, o + 1, sizeof(o) - 2);
        ok = ok && !mixCopy(o, 64, 5786);
        g_mFade = 1.0; ok = ok && !mixCopy(o, 64, 4096); g_mFade = 0.0;   // music that ended in silence: the next fades in
        const std::vector<int16_t> p(3000, 1000);
        onAudio(8, (const uint8_t*)&p[0], p.size() * 2);
        ok = ok && !mixCopy(o, 64, 4096);
        mixMain(o, 64);
        ok = ok && o[0] == 1000 && o[127] == 1000;
        check(ok, "nothing plays: silence at once, after the last sample has died away and until a prompt comes");
        playing(in, 256);                         // the reserve not there yet: waiting, silent; then the music from its start
        const bool silent = mixCopy(o, 64, 4096) == 64 && g_s[S_MEDIA].count == 256;
        onAudio(9, (const uint8_t*)&in[2 * 256], 8000 * 4);
        const bool starts = !mixCopy(o, 64, 4096);
        mixMain(o, 1024);
        check(silent && starts && g_mFade == 1.0 && !memcmp(o + 2 * 200, &in[2 * 200], 824 * 4),
              "music that has just begun: silence until its reserve is there, then all of it");
    }

    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
