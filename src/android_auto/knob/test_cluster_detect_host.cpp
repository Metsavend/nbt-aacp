// Host test of cluster_detect.hpp: 6WA or 6WB from the cluster's FktIDs and C04 answers, as nbt_cluster waits for them.
//   - the four 6WA answers seen in cars (valinet/nbt-aacp discussion 38, JayJay3071/nbt-android-auto #104) list C01,
//     and their C04 ErrorAck came 3.3 s after the request: they must come out 6WA (they all came out 6WB before);
//   - a 6WB (C01 listed, C04 ResultAck) stays 6WB and is not held up;
//   - a 6WA without C01 (4355f6b's C03..C0A) is still 6WA; no answers at all is 6WB after a bounded wait;
//   - an ErrorAck (op 9, discussion 38's F10) counts like the Error (op F); ProcessingAck is no answer.
//   g++ -Wall -Wextra -Isrc/android_auto/knob src/android_auto/knob/test_cluster_detect_host.cpp -o /tmp/tcd && /tmp/tcd
#include "cluster_detect.hpp"
#include <stdio.h>
#include <string>
#include <vector>

static int g_fail = 0, g_n = 0;
static void check(const char* what, bool ok) { ++g_n; if (!ok) { ++g_fail; printf("FAIL %s\n", what); } }

static std::vector<uint8_t> bytes(const char* hex) {
    std::vector<uint8_t> v;
    unsigned b;
    for (const char* p = hex; *p;) {
        while (*p == ' ') ++p;
        if (!*p || sscanf(p, "%2x", &b) != 1) break;
        v.push_back((uint8_t)b);
        p += 2;
    }
    return v;
}
// packed 12-bit values, as the cluster sends them
static std::vector<uint8_t> pack(const std::vector<unsigned>& vals) {
    std::vector<uint8_t> o((vals.size() * 3 + 1) / 2, 0);
    for (size_t k = 0; k < vals.size(); ++k) {
        const size_t b = (3 * k) / 2;
        if (k & 1) { o[b] |= (uint8_t)((vals[k] >> 8) & 0x0F); o[b + 1] = (uint8_t)vals[k]; }
        else { o[b] = (uint8_t)(vals[k] >> 4); o[b + 1] |= (uint8_t)((vals[k] & 0x0F) << 4); }
    }
    return o;
}

// nbt_cluster's detectCluster on a timeline: the FktIDs answer at fktMs, the C04 answer (0 ErrorAck, 1 ResultAck) at
// c04Ms (-1: never); returns 6WA or not and how long it waited
struct Result { bool is6wa; long long waited; };
static Result run(const std::vector<uint8_t>& fkt, long long fktMs, int c04, long long c04Ms, long long limitMs = -1) {
    long long t = 0;
    bool fktDone = false, hasC01 = false;
    int seenC04 = -1;
    for (;;) {
        if (!fktDone && fktMs >= 0 && t >= fktMs) { fktDone = true; hasC01 = cdetect::listsC01(&fkt[0], fkt.size()); }
        if (seenC04 < 0 && c04Ms >= 0 && t >= c04Ms) seenC04 = c04;
        const bool more = limitMs < 0 ? cdetect::waiting(fktDone, seenC04, t) : ((!fktDone || seenC04 < 0) && t < limitMs);
        if (!more) break;
        t += cdetect::kStepMs;
    }
    Result r = { cdetect::is6wa(fktDone, hasC01, seenC04), t };
    return r;
}

int main() {
    // the four 6WA answers (fkt 000 of 0101 82/00), 41 bytes each
    const char* real6wa[] = {
        "00 32 00 20 22 03 20 62 0E 20 F2 10 21 22 15 21 62 18 21 A2 1B 22 12 26 22 82 29 22 A2 2B 22 C2 47 24 83 00 30 1C 01 C0 A0",  // F31, d38
        "00 32 00 20 22 03 20 62 0E 20 F2 10 21 22 15 21 62 18 21 A2 1B 22 12 26 22 82 29 22 A2 2B 22 C2 47 24 83 00 30 1C 00 C0 70",  // F10, d38
        "00 32 00 20 22 03 20 62 0E 20 F2 10 21 22 15 21 62 18 21 A2 1B 22 12 26 22 82 29 22 A2 2B 22 C2 47 24 83 00 30 1C 00 C0 70",  // F15, d38
        "00 32 00 20 22 03 20 62 0E 20 F2 10 21 22 15 21 62 18 21 A2 1B 22 12 26 22 82 29 22 A2 2B 22 C2 47 24 83 00 30 1C 00 C0 70",  // F10, #104
    };
    for (int i = 0; i < 4; ++i) {
        const std::vector<uint8_t> f = bytes(real6wa[i]);
        check("real 6WA answer is 41 bytes", f.size() == 41);
        check("real 6WA answer lists C01", cdetect::listsC01(&f[0], f.size()));
        // discussion 38: request at 198.97 s, ErrorAck "op=F 05" at 202.27 s
        const Result r = run(f, 100, 0, 3300);
        check("real 6WA with its 3.3 s ErrorAck -> 6WA", r.is6wa);
        // the same with nbt_cluster's old 2 s wait: 6WB, as every 6WA car was detected
        const Result old = run(f, 100, 0, 3300, 2000);
        check("old 2 s wait missed it (the bug this fixes)", !old.is6wa);
        check("a later ErrorAck (5 s) still counts", run(f, 100, 0, 5000).is6wa);
    }
    // the values the parser reads from the F31's answer
    {
        const std::vector<uint8_t> f = bytes(real6wa[0]);
        const unsigned want[] = { 0x003, 0x200, 0x202, 0x203, 0x206, 0x20E, 0x20F, 0x210, 0x212, 0x215, 0x216, 0x218, 0x21A,
                                  0x21B, 0x221, 0x226, 0x228, 0x229, 0x22A, 0x22B, 0x22C, 0x247, 0x248, 0x300, 0x301, 0xC01, 0xC0A };
        std::vector<unsigned> w(want, want + 27);
        check("packing the values read from the F31's answer gives its 41 bytes back", pack(w) == f);
        // without C01: 4355f6b's 6WA (C03..C0A) and a list that ends before C01
        std::vector<unsigned> c03 = w; c03[25] = 0xC03;
        const std::vector<uint8_t> p = pack(c03);
        check("C03..C0A does not list C01", !cdetect::listsC01(&p[0], p.size()));
        check("C03..C0A and no C04 answer -> 6WA", run(p, 100, -1, -1).is6wa);
        std::vector<unsigned> c00 = w; c00[25] = 0xC00; c00[26] = 0xC07;
        const std::vector<uint8_t> q = pack(c00);
        check("C00..C07 lists C01", cdetect::listsC01(&q[0], q.size()));
    check("C00..C07: the wide list", cdetect::listStart(&q[0], q.size()) == cdetect::kWideList);
    check("C01..C0A and C03..C0A: not the wide list", cdetect::listStart(&f[0], f.size()) == 0xC01 && cdetect::listStart(&p[0], p.size()) == 0xC03);
    // as in the logs: tofandao-stack's F10 (102), Tobias-vdp-mlm's F31 with a HUD (38), logisk's F31 without (104)
    static const uint8_t kLog[] = { 0x00, 0x32, 0x00, 0x20, 0x22, 0x03, 0x20, 0x62, 0x0E, 0x20, 0xF2, 0x10, 0x21, 0x22, 0x15, 0x21, 0x62, 0x18, 0x21, 0xA2, 0x1B,
        0x22, 0x12, 0x26, 0x22, 0x82, 0x29, 0x22, 0xA2, 0x2B, 0x22, 0xC2, 0x47, 0x24, 0x83, 0x00, 0x30, 0x1C, 0x00, 0xC0, 0x70 };
    std::vector<uint8_t> log(kLog, kLog + sizeof(kLog));
    check("the wide list of a log", cdetect::listStart(&log[0], log.size()) == cdetect::kWideList);
    log[38] = 0x01; log[40] = 0xA0;
    check("a HUD car's list of a log", cdetect::listStart(&log[0], log.size()) == 0xC01);
    log[38] = 0x03;
    check("a list without C01 of a log", cdetect::listStart(&log[0], log.size()) == 0xC03 && !cdetect::listsC01(&log[0], log.size()));
    check("no list", cdetect::listStart(&log[0], 0) == 0 && cdetect::listStart(&log[0], 1) == 0 && cdetect::listStart(&log[0], 2) == 0);
        std::vector<unsigned> c02 = w; c02[25] = 0xC02; c02[26] = 0xC0A;
        const std::vector<uint8_t> s = pack(c02);
        check("C02..C0A does not list C01", !cdetect::listsC01(&s[0], s.size()));
        std::vector<unsigned> end = w; end[26] = 0xC01; end[25] = 0xBF0;
        const std::vector<uint8_t> e = pack(end);
        check("a range ending at C01 lists it", cdetect::listsC01(&e[0], e.size()));
    }
    // a 6WB: lists C01, ResultAck soon; must stay 6WB and not wait the full limit
    {
        const std::vector<uint8_t> f = bytes(real6wa[0]);
        const Result r = run(f, 100, 1, 300);
        check("6WB with ResultAck -> 6WB", !r.is6wa);
        check("6WB is not held up (both answers in by 0.3 s)", r.waited <= 400);
        const Result late = run(f, 100, 1, 4000);
        check("6WB with a late ResultAck -> 6WB", !late.is6wa);
    }
    // nothing answers: 6WB (as before), after a bounded wait
    {
        const std::vector<uint8_t> f = bytes(real6wa[0]);
        const Result r = run(f, -1, -1, -1);
        check("no answers -> 6WB", !r.is6wa);
        check("no answers: waits kWaitMs, not forever", r.waited == cdetect::kWaitMs);
        const Result onlyFkt = run(f, 100, -1, -1);
        check("FktIDs with C01 and no C04 -> 6WB", !onlyFkt.is6wa);
        check("FktIDs with C01 and no C04: bounded", onlyFkt.waited == cdetect::kWaitMs);
    }
    // the C04 answer's op (discussion 38: an F10 6WA + HUD answered op 9, ErrorAck, and came out 6WB)
    {
        check("op D (ResultAck) -> 1", cdetect::c04Answer(0xD) == 1);
        check("op F (Error) -> 0", cdetect::c04Answer(0xF) == 0);
        check("op 9 (ErrorAck) -> 0", cdetect::c04Answer(0x9) == 0);
        check("op A (ProcessingAck) -> no answer yet", cdetect::c04Answer(0xA) == -1);
        check("op C (Result) / 6 (the request's own) -> no answer", cdetect::c04Answer(0xC) == -1 && cdetect::c04Answer(6) == -1);
        const std::vector<uint8_t> f = bytes(real6wa[1]);   // an F10 6WA's FktIDs (lists C01)
        const Result r = run(f, 100, cdetect::c04Answer(0x9), 300);
        check("F10 6WA answering op 9 -> 6WA", r.is6wa);
        check("F10 6WA answering op 9: not held up", r.waited <= 400);
        check("the same with op 9 not taken as an answer (before): 6WB", !run(f, 100, -1, -1).is6wa);
    }
    // short or empty answers do not read past the end
    {
        const uint8_t one[1] = { 0x00 }, two[2] = { 0x00, 0x32 };
        check("1 byte: no C01", !cdetect::listsC01(one, 1));
        check("2 bytes: no C01", !cdetect::listsC01(two, 2));
        check("0 bytes: no C01", !cdetect::listsC01(one, 0));
    }
    {   // the colour layout by area 0x15's size answer (Rainer's and dontpannic88's F11), a plain 6WA's refusal
        const std::vector<uint8_t> f11 = bytes("00 15 01 1E 00 96"), seven = bytes("00 15 01 01 1E 00 96"),
                                   zero = bytes("00 15 00 00 00 00"), other = bytes("00 17 01 35 01 4A"), err = bytes("05");
        check("0x15 answers 286 x 150: the colour layout", cdetect::colourLayout(0xD, &f11[0], f11.size()) == 1);
        check("the same in a 7-byte answer", cdetect::colourLayout(0xD, &seven[0], seven.size()) == 1);
        check("0x15 answers 0 x 0: plain", cdetect::colourLayout(0xD, &zero[0], zero.size()) == 0);
        check("refused (Error 05, a plain 6WA): plain", cdetect::colourLayout(0xF, &err[0], err.size()) == 0);
        check("refused with an ErrorAck: plain", cdetect::colourLayout(0x9, &err[0], err.size()) == 0);
    check("an ErrorAck: asked again later", cdetect::askAgain(0x9));
    check("an Error or an answer: not asked again", !cdetect::askAgain(0xF) && !cdetect::askAgain(0xD));
        check("another area's answer: not this question's", cdetect::colourLayout(0xD, &other[0], other.size()) == -1);
        check("a ProcessingAck: no answer yet", cdetect::colourLayout(0xA, &f11[0], f11.size()) == -1);
        check("too short: no answer", cdetect::colourLayout(0xD, &f11[0], 4) == -1);
    }
    {   // "no such block" (error 01): another device than the cluster (T3GGS' F26, 287), and no refusal of a layout's field
        const std::vector<uint8_t> gone = bytes("00 05 01"), field = bytes("00 05 06"), one = bytes("01"), five = bytes("05");
        check("ErrorAck with 01: not the cluster", cdetect::notHere(0x9, &gone[0], gone.size()) && !cdetect::notHere(0x9, &field[0], field.size()));
        check("Error 01: not the cluster, 05 is a plain 6WA's", cdetect::notHere(0xF, &one[0], one.size()) && !cdetect::notHere(0xF, &five[0], five.size()));
        check("a list or a result is an answer", !cdetect::notHere(0xC, &gone[0], gone.size()) && !cdetect::notHere(0xD, &gone[0], gone.size()));
        const std::vector<uint8_t> later = bytes("00 05 41"), two = bytes("00 05"), no = bytes("FF FF"), word = bytes("5C 78");
        check("41: not now, and no refused field", cdetect::notNow(0x9, &later[0], later.size()) && !cdetect::plainRefused(0x220, &later[0], later.size()));
        check("another code, none, or a result: not that", !cdetect::notNow(0x9, &field[0], field.size()) && !cdetect::notNow(0x9, &two[0], two.size()) &&
              !cdetect::notNow(0xD, &later[0], later.size()));
        const std::vector<uint8_t> street = bytes("00 02 00"), unit = bytes("00 04 00"), other = bytes("00 05 00"), high = bytes("01 02 00");
        check("a text in the street, the unit", cdetect::plainText(0x210, &street[0], street.size()) && cdetect::plainText(0x210, &unit[0], unit.size()));
        check("another field, another command, too short: not that", !cdetect::plainText(0x210, &other[0], other.size()) &&
              !cdetect::plainText(0x210, &high[0], high.size()) && !cdetect::plainText(0x220, &street[0], street.size()) && !cdetect::plainText(0x210, &street[0], 1));
        check("FFFF is no state word", cdetect::noStateWord(&no[0], no.size()) && !cdetect::noStateWord(&word[0], word.size()) && !cdetect::noStateWord(&no[0], 1));
        check("01 does not count as a refused field", !cdetect::plainRefused(0x220, &gone[0], gone.size()) && cdetect::plainRefused(0x220, &field[0], field.size()));
    }
    // where a 6WA's guidance shows (268): the state word when the HUD is on, else the size
    check("5C78, no size yet: on the HUD", cdetect::onHud(0x5C78 & 0x4004, 0, 0));
    check("5C78 and an old size of the cluster: on the HUD", cdetect::onHud(0x5C78 & 0x4004, 226, 160));
    check("5C7C, no size yet: in the cluster", !cdetect::onHud(0x5C7C & 0x4004, 0, 0));
    check("5C7C and an old size of the HUD: in the cluster", !cdetect::onHud(0x5C7C & 0x4004, 184, 94));
    check("the HUD off: in the cluster", !cdetect::onHud(0x1C78 & 0x4004, 0, 0) && !cdetect::onHud(0x1000 & 0x4004, 226, 160));
    check("the small pair at full size: 5C7C alone", cdetect::besideHud(0x5C7C & 0x4004) && !cdetect::besideHud(0x5C78 & 0x4004) &&
          !cdetect::besideHud(0x1C78 & 0x4004) && !cdetect::besideHud(-1));
    check("5478, then the size of the cluster: moved there", cdetect::placeWord(0x5478 & 0x4004, true, 226, 160) == 0x4004);
    check("... then the size of the HUD: back on it", cdetect::placeWord(0x5478 & 0x4004, true, 184, 94) == 0x4000);
    check("5C7C, then the size of the HUD: moved there", cdetect::placeWord(0x5C7C & 0x4004, true, 184, 94) == 0x4000);
    check("the word after the size: the word", cdetect::placeWord(0x4000, false, 226, 160) == 0x4000 && cdetect::placeWord(0x4004, false, 184, 94) == 0x4004);
    check("the HUD off or no word: as it is", cdetect::placeWord(0x1C78 & 0x4004, true, 184, 94) == 0 && cdetect::placeWord(-1, true, 184, 94) == -1);
    check("no word: by the size", cdetect::onHud(-1, 184, 94) && !cdetect::onHud(-1, 226, 160) && !cdetect::onHud(-1, 0, 0));
    // a forced 6WA asked for 0x17 again (383): until found, not for the colour layout, not when the list names a 6WA
    check("forced 6WA, list not known or a C01 one: asked for 0x17", cdetect::ask17(true, false, false, 0) && cdetect::ask17(true, false, false, 0xC01));
    check("not when found, colour, or not forced", !cdetect::ask17(true, true, false, 0) && !cdetect::ask17(true, false, true, 0) && !cdetect::ask17(false, false, false, 0));
    check("not when the list names a 6WA", !cdetect::ask17(true, false, false, 0xC00) && !cdetect::ask17(true, false, false, 0xC03));
    printf("%d/%d checks passed\n", g_n - g_fail, g_n);
    return g_fail ? 1 : 0;
}
