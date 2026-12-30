// cluster_detect.hpp - 6WA or 6WB: what nbt_cluster asks the cluster at its start (MOST 0101 82/00) and how it decides.
//
// Two questions: FktIDs (fkt 000 Get) and ImageGetSize of the 6WB's navigation area (C04 [00 17][01]).
//   - FktIDs: packed 12-bit values; the first ends the range 000..x, then pairs [start, end]. 4355f6b took "no C01" as
//     6WA (a 6WA listing C03..C0A). The four 6WA answers seen since (valinet/nbt-aacp discussion 38: an F31, an F10, an
//     F15; JayJay3071/nbt-android-auto #104: an F10) all list C01, as C01-C0A or C00-C07, so on those only C04 tells.
//   - C04 on 0x17: ResultAck (op D) on a 6WB, ErrorAck (op F) on a 6WA. The 6WA's ErrorAck came 3.3 s after the
//     request (discussion 38: request at 198.97 s, "op=F 05" at 202.27 s), and every 6WA was detected as 6WB with
//     "C04(17)=-1" while nbt_cluster waited only 2 s. So it now waits up to kWaitMs for both answers; a 6WB answers
//     both sooner and is not held up.
//   - fskop123-lab's F10 2013 6WA + HUD (discussion 38, .38) answered C04 with op 9 (ErrorAck) instead, ignored until
//     then ("C04(17)=-1, its op 9"): 6WB. The request goes out as StartResultAck (opType 6), whose answers are ResultAck
//     (D) or ErrorAck (9); op F is Error. Both errors now count as "no area 0x17" = 6WA (c04Answer); ProcessingAck (A)
//     and anything else are no answer yet.
// No C04 answer at all still means 6WB (as before). $P/cluster-6wa or $P/cluster-6wb (nbt-aa-boot.sh) skip the
// question.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace cdetect {

enum { kStepMs = 100, kWaitMs = 6000 };   // 3.3 s seen on the 6WA, nearly twice that as the limit

// the FktIDs answer lists C01 (in one of its [start, end] pairs)
inline bool listsC01(const uint8_t* d, size_t len) {
    const size_t nvals = (len * 2) / 3;
    for (size_t k = 1; k + 1 < nvals; k += 2) {
        const size_t b0 = (3 * k) / 2, b1 = (3 * (k + 1)) / 2;
        const unsigned s = (k & 1) ? ((((unsigned)d[b0] & 0x0Fu) << 8) | d[b0 + 1]) : (((unsigned)d[b0] << 4) | (d[b0 + 1] >> 4));
        const unsigned e = ((k + 1) & 1) ? ((((unsigned)d[b1] & 0x0Fu) << 8) | d[b1 + 1])
                                         : (((unsigned)d[b1] << 4) | (d[b1 + 1] >> 4));
        if (0xC01u >= s && 0xC01u <= e) return true;
    }
    return false;
}

// Where the last range of the FktIDs answer that holds a C0x starts: C00, C01, C03; 0 none. It tells the 6WAs apart (ghreyy59,
// PR 304). In the 82 log files of the discussions, each cluster's the same at every start:
//   C00-C07  F10, F11, F15, F25: the display all the way across, the colour layout (area 0x15 = 286 x 150), also on
//            tofandao-stack's F10 at the starts where it refused 0x15
//   C01-C0A  F30, F31, F34, F36, F82: the display on the right half, a car with a head-up display (the 4 whose form says). A 6WB's too
//   C03-C0A  logisk's F31 and Shadow-Ulli's car: the same without a head-up display
inline unsigned listStart(const uint8_t* d, size_t len) {
    const size_t nvals = (len * 2) / 3;
    unsigned found = 0;
    for (size_t k = 1; k + 1 < nvals; k += 2) {
        const size_t b = (3 * k) / 2;   // k is odd: a range's start is a low nibble and a byte
        const unsigned s = (((unsigned)d[b] & 0x0Fu) << 8) | d[b + 1];
        if ((s & 0xFF0u) == 0xC00u) found = s;
    }
    return found;
}
enum { kWideList = 0xC00 };

// a C04 answer's op as c04 below: 1 ResultAck (D), 0 an error (9 ErrorAck, F Error), -1 not an answer (A ProcessingAck, ...)
inline int c04Answer(int op) { return op == 0xD ? 1 : (op == 0x9 || op == 0xF) ? 0 : -1; }

// c04: -1 no answer, 0 an error (ErrorAck / Error), 1 ResultAck
inline bool is6wa(bool fktDone, bool hasC01, int c04) { return (fktDone && !hasC01) || c04 == 0; }

// keep waiting: an answer still missing and time left
inline bool waiting(bool fktDone, int c04, long long waitedMs) { return (!fktDone || c04 < 0) && waitedMs < kWaitMs; }

// A 6WA whose navigation draws into the other areas (nbt_cluster's kF15Hud: F11 / F15 with the colour windscreen HUD, an
// F10 2012) answers ImageGetSize (C04 [00 15][01]) of area 0x15 with 286 x 150: Rainer's F11 (discussion 56) and
// dontpannic88's (nbt_cluster --sizes, 2026-12-21) sent 00 15 01 1E 00 96, and 0 x 0 for 0x01..0x14; a plain 6WA refuses
// every area (Error 05). The answer to that question: 1 that layout, 0 a refusal or another size, -1 no answer to it (another area's, a
// ProcessingAck). A 7-byte answer has one byte more before the size.
inline int colourLayout(int op, const uint8_t* d, size_t len) {
    if (op == 0x9 || op == 0xF) return 0;
    if (op != 0xD || len < 6 || d[0] != 0x00 || d[1] != 0x15) return -1;
    const size_t at = len >= 7 ? 3 : 2;
    return ((d[at] << 8) | d[at + 1]) == 286 && ((d[at + 2] << 8) | d[at + 3]) == 150 ? 1 : 0;
}

// A refusal to ask again after: an ErrorAck (9). A plain 6WA refuses with an Error (F, after 70 ms: 3 cars' logs) and
// keeps its answer; the clusters that have this layout refused with an ErrorAck [00 15 ..] after 225 ms at some starts and
// answered 286 x 150 at others (discussion 102: tofandao-stack, denisvmedia).
inline bool askAgain(int op) { return op == 0x9; }

// The cluster answered neither question: it was not awake yet (GeorJon4's F25, discussion 287: "FktIDs=0 C01=0
// C04(17)=-1" at one start, answers at the next), so it is asked again before it counts as a 6WB.
inline bool silent(bool fktDone, int c04) { return !fktDone && c04 < 0; }

// The 6WB's navigation area 0x17 answered with its size (ResultAck). On a cluster forced to 6WA that means a 6WB whose head
// unit's navigation draws a 6WA's areas, by its coding (znaximus' F30, a retrofit in an F11, discussion 156): it shows
// 0x05 / 0x06, not a 6WA's wide area. The cluster does not tell (CichyBobo's car, 42, answers like znaximus' to every
// question and works as a 6WB); the coding does: KOMBI_AUFLOESUNG, read by aa_entry_plugin. The cluster has its own
// (KOMBI 3000 NAVI_NBT_ENABLE, discussion 301): off, it shows 0x05 / 0x06 only and answers for its HUD's
// terminal 82/02 with the same sizes as for 82/00.
inline bool has17(int op, const uint8_t* d, size_t len) { return op == 0xD && len >= 6 && d[0] == 0x00 && d[1] == 0x17; }
// A cluster forced to 6WA is asked for 0x17 until it answers: r56jar's F11 (discussion 383) refused every area with an ErrorAck
// (05) at one start and answered 0x17 at another. Not one whose function list names a 6WA (listStart C00 or C03; C01 a 6WB's too)
inline bool ask17(bool forced6wa, bool found, bool colour, unsigned start) {
    return forced6wa && !found && !colour && (!start || start == 0xC01);
}

// The device has no such block (MOST error 01, "FBlock not available"): it is not the cluster. ErrorAck (9): our first two
// bytes, then the code; Error (F): the code first. T3GGS' F26 got it from 0101 for every command, the cluster was 0102
// (discussion 287)
inline bool notHere(int op, const uint8_t* d, size_t len) {
    return (op == 0x9 && len >= 3 && d[2] == 0x01) || (op == 0xF && len >= 1 && d[0] == 0x01);
}
// "Temporarily not available" (MOST error 41) to a drawing command: four cars' clusters (r56jar's F10, 383; the F25s of
// pienaarkoot, 336, wolfeeydebug and bforecast, 428) refuse every one of ours on transmission type 0 so, while BMW's
// navigation, on type 4, draws there. It says nothing about the layout
inline bool notNow(int op, const uint8_t* d, size_t len) { return op == 0x9 && len >= 3 && d[2] == 0x41; }
// A text that took (ResultAck of 210) in a plain 6WA's street, distance or unit. For BMW's navigation it means that ours is
// gone from there: on bforecast's F25 (428) it writes the street now and then with no route of its own, and our street
// stayed away until the next road
inline bool plainText(unsigned fkt, const uint8_t* d, size_t len) { return fkt == 0x210 && len >= 2 && d[0] == 0x00 && d[1] >= 0x02 && d[1] <= 0x04; }
// those four, and none of the others seen, give FFFF as their state word (82/00 C01)
inline bool noStateWord(const uint8_t* d, size_t len) { return len >= 2 && d[0] == 0xFF && d[1] == 0xFF; }

// A refused (ErrorAck) command to a field that every plain 6WA has: the street, distance, unit and arrow areas. In the
// 82 log files of the discussions only two cars refuse those, both of the kind with the colour layout, drawn with the plain one
// (tofandao-stack's F10, 102, and GeorJon4's F25, 287: that one at another address, see notHere); no plain 6WA does.
inline bool plainRefused(unsigned fkt, const uint8_t* d, size_t len) {
    if (len < 2 || d[0] != 0x00 || notHere(0x9, d, len) || notNow(0x9, d, len) || (fkt != 0x210 && fkt != 0x204 && fkt != 0x220 && fkt != 0x21D)) return false;
    return (d[1] >= 0x02 && d[1] <= 0x06) || d[1] == 0x09 || d[1] == 0x0A;
}
enum { kRefusals = 3 };   // so many in one guidance: the other layout

// The size of the drawing area the cluster tells the navigation (52/00 fkt CFF, [01][h][w][..]) whenever the guidance
// moves between the head-up display (184 x 94) and the cluster (226 x 160) (Deadlesszombie's F82, discussion 268). Only the
// cluster's own word counts (from 0101, a SetGet, op 2): what the navigation holds before that is not known, and a 6WA
// without a HUD must keep its size
inline bool navSize(const uint8_t* d, size_t len, int& w, int& h) {
    if (len < 5) return false;
    const int hh = (d[1] << 8) | d[2], ww = (d[3] << 8) | d[4];
    if (hh < 40 || hh > 400 || ww < 80 || ww > 600) return false;
    w = ww; h = hh;
    return true;
}
inline bool hudSized(int w, int h) { return w > 0 && w <= 200 && h > 0 && h <= 120; }
// Whether a 6WA's guidance shows on its head-up display. The size comes only when the guidance moves, so at the start it is
// not known, or an old one: the arrow came cut off until the HUD was switched off and on (mecombat's F33, discussion 268).
// The cluster's state word (82/00 C01) can be asked for at any time: 0x4000 the HUD is on, 0x0004 the guidance is in the
// cluster all the same (the F82: 5C78 on the HUD, 5C7C in the cluster). state: the word, -1 not known. Without the HUD
// bit the size decides, as before
inline bool onHud(int state, int w, int h) {
    return state > 0 && (state & 0x4000) ? !(state & 0x0004) : hudSized(w, h);
}
// The word as the last size corrects it. mecombat's F33 (268) named a new size at each move, but never sent the word: the old
// one won, and the arrow stayed drawn for the other place. sizeNewer: the size changed after the word last did
inline int placeWord(int state, bool sizeNewer, int w, int h) {
    if (!sizeNewer || state <= 0 || !(state & 0x4000)) return state;
    return hudSized(w, h) ? state & ~0x0004 : state | 0x0004;
}
// The HUD on, the guidance in the cluster: BMW's navigation draws its picture into the small pair 0x05 / 0x06 there, at its full
// size (F34, factory trace, discussion 69). The cluster takes the wide pair 0x09 / 0x0A too, but shows nothing of it (F82, 268)
inline bool besideHud(int state) { return state > 0 && (state & 0x4004) == 0x4004; }

}  // namespace cdetect
