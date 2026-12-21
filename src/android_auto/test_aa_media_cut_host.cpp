// Host test: the music queue of aa_media_out.cpp against the phone's ack pacing (when it cuts, when it must not).
// SPDX-License-Identifier: GPL-3.0-only
//
//   g++ -std=gnu++0x -O1 -Wall -Isrc/android_auto src/android_auto/test_aa_media_cut_host.cpp -lpthread -ldl -lm -o test_cut
//   ./test_cut       (exit 0 = every check passed)
//
// A model phone sends frames of 8192 bytes (2048 stereo frames) while fewer than 10 are unacked, and the queue acks
// them as they are played (consumed callback). A burst past that window must play out whole, the queue going back to
// its normal fill by itself; a phone that ignores the acks must stay bounded; guidance and system sounds keep their
// limits.
#include "aa_media_out.cpp"

using namespace nbt::mediaout;

static int g_failed, g_checks;
static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) ++g_failed;
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
}

static size_t g_acked[32];
static void acked(uint8_t ch, size_t bytes, void*) { g_acked[ch & 31] += bytes; }

const size_t kPhoneFrame = 8192;   // bytes: 2048 frames of 48 kHz stereo
const unsigned kWindow = 10;       // the session's ack window (frames)
static uint8_t g_pcm[kPhoneFrame];
static size_t g_sent;              // media bytes the model phone has sent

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
    g_main.multich = false;
    g_running = true;
    memset(g_acked, 0, sizeof(g_acked));
    g_sent = 0;
    setConsumedCallback(acked, 0);
}

static void send() { onAudio(9, g_pcm, kPhoneFrame); g_sent += kPhoneFrame; }
static size_t unacked() { return (g_sent - g_acked[9] + kPhoneFrame - 1) / kPhoneFrame; }
// the car plays `frames` (in 1024-frame packages); a paced phone sends whenever the window has room
static void play(unsigned frames, bool paced) {
    static int16_t o[2 * 1024];
    for (unsigned k = 0; k < frames; k += 1024) {
        mixMain(o, 1024);
        reportConsumed();
        if (paced) while (unacked() < kWindow) send();
    }
}

// normal play with the window full, then `extra` frames at once past it; true if nothing was cut. *maxQ: peak queue
static bool burst(unsigned extra, unsigned* maxQ, unsigned* settled) {
    fresh();
    const Stream& m = g_s[S_MEDIA];
    play(48000 * 3, true);                     // 3 s of normal play
    const unsigned long long cut0 = m.cut;
    for (unsigned i = 0; i < extra; ++i) send();
    *maxQ = m.count;
    play(48000 * 3, true);                     // the acks hold the phone back until the queue is down again
    *settled = m.count;
    return m.cut == cut0 && m.latencyCuts == 0;
}

int main() {
    memset(g_pcm, 0x11, sizeof(g_pcm));
    unsigned peak = 0, settled = 0;

    // (1) a burst the acks will absorb is played whole, and the queue goes back to its normal fill by itself
    fresh();
    play(48000 * 3, true);
    const unsigned normal = g_s[S_MEDIA].count;
    printf("normal fill %u frames\n", normal);
    check(normal >= (kWindow - 1) * 2048 && normal <= kWindow * 2048, "normal play: the window's frames queued, no cut");
    check(g_s[S_MEDIA].cut == 0 && g_s[S_MEDIA].dry == 0, "normal play: nothing cut, never dry");
    const bool whole = burst(12, &peak, &settled);
    printf("burst of 12: peak %u, back to %u frames, cut %llu\n", peak, settled, g_s[S_MEDIA].cut);
    check(whole, "12 frames on top of the normal fill: nothing discarded");
    check(peak >= normal + 12 * 2048, "the burst really was queued");
    check(settled <= normal + 2048, "the queue went back to its normal fill");
    check(g_s[S_MEDIA].in == g_s[S_MEDIA].out + g_s[S_MEDIA].count, "every frame in was played or is still queued");
    check(g_acked[9] == g_s[S_MEDIA].out * 4, "acked exactly what was played");

    // (2) a phone that ignores the acks: the delay stays bounded, each cut leaves more than the acked fill
    fresh();
    unsigned top = 0, lowAfterCut = 0xffffffffu;
    for (unsigned i = 0; i < 400; ++i) {
        const unsigned long long c0 = g_s[S_MEDIA].latencyCuts;
        send(); send();                       // two frames for each one played
        if (g_s[S_MEDIA].count > top) top = g_s[S_MEDIA].count;
        if (g_s[S_MEDIA].latencyCuts != c0 && g_s[S_MEDIA].count < lowAfterCut) lowAfterCut = g_s[S_MEDIA].count;
        play(2048, false);
    }
    printf("runaway: peak %u frames, %llu cuts, lowest after a cut %u\n", top, g_s[S_MEDIA].latencyCuts, lowAfterCut);
    check(g_s[S_MEDIA].latencyCuts > 0, "runaway: cut");
    check(top <= 92000 && top <= 2 * 48000 - 2048, "runaway: the queue stays bounded, below the ring");
    check(g_s[S_MEDIA].cut < g_s[S_MEDIA].in, "runaway: still plays");
    check(lowAfterCut != 0xffffffffu && lowAfterCut > kWindow * 2048, "runaway: a cut leaves more than the acked fill");

    // (3) guidance / system: as before (about 1.9 s queued before a cut, then 1 s)
    fresh();
    static uint8_t mono[4096];
    memset(mono, 0x22, sizeof(mono));
    for (unsigned i = 0; i < 44; ++i) onAudio(8, mono, sizeof(mono));      // 44 x 2048 = 90112 frames at 48 kHz
    for (unsigned i = 0; i < 28; ++i) onAudio(16, mono, 2048);   // 28 x 1024 frames at 16 kHz: ~1.8 s
    check(g_s[S_GUIDE].cut == 0 && g_s[S_GUIDE].count == 90112 && g_s[S_SYSTEM].cut == 0,
          "guidance / system: 1.9 s queued, no cut");
    onAudio(8, mono, sizeof(mono));
    check(g_s[S_GUIDE].latencyCuts == 1 && g_s[S_GUIDE].count == 48000, "guidance past ~1.9 s: cut to 1 s");

    logStats();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
