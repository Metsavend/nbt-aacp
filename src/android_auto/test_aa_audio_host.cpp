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

    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
