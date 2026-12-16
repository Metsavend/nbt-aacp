// nbt_cluster - Android Auto turn-by-turn in the 6WB instrument cluster (version 2, 2026-11-08).
//
// The cluster draws the navigation graphics itself: the NBT remote-controls a graphics terminal in it over MOST
// (device 0x0101, FBlock 0x82 "HUDTerminal", inst 00; see docs/CLUSTER-HUDTERMINAL.md). Car-verified commands
// (OpType 6 StartResultAck, tx 4, payload = instance u16 + parameters):
//   204 [inst][0|1]                  visibility (0x17 = whole guidance area)
//   210 [inst][01 ISO-8859-15 text 00]  text: 0x1A street (top line, right-aligned, ~15 chars), 0x1B distance (big,
//                                    ~5 chars), 0x1C unit (small, ~3 chars); a street outside ISO-8859-15 as
//                                    [00 UTF-16BE text 00 00] (cluster_text.hpp)
//   21D [inst][item][03 filled | 02 line][n][n x (x i16, y i16)]   polygon / polyline (0x1F: junction-view plane, in
//                                    perspective, about 233 x 206, visible from y ~70 down)
//   21B [inst][colour 0..19]         colour of the following items
//   220 [inst]                       remove all items
//   227 [0x35][i32 value][i8 2]      distance bar
// Display logic (user, 2026-11-08, revised): bottom = the CURRENT step (AA step 0) as the big arrow, its distance as the
// bar (full from 1 km on, empty at the maneuver; no number). Top line = the FOLLOWING step (AA step 1): its street in
// 0x1A (the phone sends no distance for it, so 0x1B/0x1C stay empty).
// The iDrive navigation has priority: a HUDTerminal result that matches none of our own recent commands means the NBT
// draws a route itself; then nothing is sent until 20 s after its last activity.
// Reads /fs/ram3/nbt-aa-native/nav.state (written by the AA session from the phone's navigation status).
// usage: nbt_cluster [--seconds N]      Needs LD_LIBRARY_PATH=/opt/sys/lib:/lib:/usr/lib (DSI library).
#include "most/client.hpp"
#include "cluster_text.hpp"
#include "cluster_detect.hpp"
#include "hud_rgb_renderer.hpp"
#include <algorithm>
#include <ctype.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <string>
#include <vector>

namespace {
volatile sig_atomic_t g_stop = 0;
void onSignal(int) { g_stop = 1; }
long long nowMs() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000; }

const uint16_t kKombi = 0x0101;
const uint8_t kFb = 0x82;
const unsigned kIconA = 0x18, kIconB = 0x19;         // RoadIcon bitmap areas, 305 x 44 (the top line)
const unsigned kLanes = 0x23, kLanesAlt = 0x24;     // flat strip at the bottom, 283 x 40: lane row
const unsigned kArea = 0x17, kStreet = 0x1a, kDist = 0x1b, kUnit = 0x1c, kDraw = 0x1f, kOther = 0x20, kBar = 0x35;
// 6WA (extended black-panel cluster, car 2026-12-09): flat 2D arrow double-buffer (0x05/0x06, ~48..124 x 37..107),
// big distance (0x03), small unit (0x04), overall container (0x01); no street, road shield, lanes or distance bar.
const unsigned k6waArea = 0x01, k6waDist = 0x03, k6waUnit = 0x04, k6waDrawA = 0x05, k6waDrawB = 0x06;
// 6WA + windscreen HUD (F10/F11/F31, discussion 38): factory navigation draws the HUD arrow into a second double-buffer
// 0x07/0x08 inside the same 82/00; the iDrive "HUD navigation" setting decides whether 0x07/0x08 (HUD) or 0x05/0x06
// (cluster) renders. Factory arrow box on 0x07/0x08: x 33..87, y 29..73, centre ~60,51 (0.63x of 6WA's ~86,72).
const unsigned k6waHudA = 0x07, k6waHudB = 0x08, kHudBmpProbe = 0x15;
bool g_6waHud = false, g_6waHudForced = false;
double g_hudScale = 0.63, g_hudCx = 60, g_hudCy = 51;
const double k6waCx = 86, k6waCy = 72;
bool g_xf = false;                                   // polyline(): map the 6WA cluster geometry onto the HUD surface
double g_6waLift = 0;                                // lift 6WA arrow up when lane guidance row is drawn below it
enum ClusterMode { kMode6wb = 0, kMode6wa = 1, kModeHud = 2 };
ClusterMode g_mode = kMode6wb;
struct HudLayout {
    const char* name;
    unsigned area, street, dist, unit, draw, other;
    uint8_t white, accent;
    bool bottomVectorDist, mirror6waText;
};
// F11 / F15 full-colour windscreen HUD (car-verified from windscreen photos:
// 0x0C = top street text, 0x10 = big native distance number, 0x0D = small native distance unit,
// 0x227 on HUD sub-container = vertical turn countdown bar, 0x05/0x04 = double-buffered vector plane
// with visible viewport x=25..144, y=0..114; palette 0x04 = bright white, 0x02 = BMW amber-orange).
const HudLayout kHudF15 = { "hud-f15", 0x01, 0x0C, 0x10, 0x0D, 0x05, 0x04, 0x04, 0x02, false, false };
const HudLayout kHudF11 = { "hud-f11", 0x01, 0x0C, 0x10, 0x0D, 0x05, 0x04, 0x04, 0x02, false, false };
HudLayout g_hud = kHudF11;
unsigned g_hudW = 126, g_hudH = 77;
double g_sc = 1, g_ox = 0, g_oy = 0;
bool g_filled = false;
volatile int g_sizeInst = -1, g_sizeAnswer = 0;      // 1 = size, 2 = error
volatile unsigned g_sizeW = 0, g_sizeH = 0;
volatile int g_probeFktDone = 0, g_probeFktHasC01 = 0, g_probeC04 = -1, g_probeC04Op = -1;
volatile long long g_probeC04T = -1;                 // when the C04 answer came (ms), for the log
uint8_t g_probeFktRaw[64]; size_t g_probeFktLen = 0;   // the FktIDs answer as it came, for the log
const int kNear = 300;                               // metres: distance bar counts down the last 300 m (upstream 133a56f9)
const uint8_t kColour = 0x02;                        // white in the palette test
const uint8_t kLaneGrey = 0x0e;                      // grey in the palette test (lanes not to take)
const uint8_t kLaneLine = 0x03;                      // lane outlines
const uint8_t kLine = 0x06;                          // outline width (219): 0x16 was far too thick (car 2026-11-08)
const char* const kNav = "/fs/ram3/nbt-aa-native/nav.state";
const char* const kAaState = "/fs/ram3/nbt-aa-state";
const char* const kSpeedFile = "/fs/ram3/nbt-aa-speedlimit";
const char* const kTripFile = "/fs/ram3/nbt-aa-trip";
const char* const kHud6waOff = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-6wa-off";
const char* const kHudLanesOff = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-lanes-off";
const char* const kHudSpeedOff = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-speed-off";
const char* const kHudStreetOff = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-street-off";
const char* const kHudTopModeFile = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-top-mode";

nbt::most::Client g_most;

// ---- own commands vs. the iDrive navigation's ----------------------------------------------------------------------
struct Pending { uint16_t fkt; uint8_t inst0, inst1; long long t; bool used; };
Pending g_pend[128];
unsigned g_pendNext = 0;
pthread_mutex_t g_mx = PTHREAD_MUTEX_INITIALIZER;
volatile long long g_bmwUntil = 0;
volatile unsigned g_bmwResults = 0;

bool g_probe = false;                                // --bmp: log every HUDTerminal answer
void put16(std::vector<uint8_t>& b, int v) { b.push_back((uint8_t)((v >> 8) & 0xff)); b.push_back((uint8_t)(v & 0xff)); }
void send(uint16_t fkt, const std::vector<uint8_t>& data, uint32_t tx = 4) {
    nbt::most::Msg m;
    // Use tx 0 for 6WA / HUD (avoids up to 3.3 s MOST control-channel batching lag on tx 4 -> ~230 ms); keep tx 1 for bitmaps
    m.txType = (g_mode != kMode6wb && tx == 4) ? 0 : tx; m.varTag = 1; m.varVal = 0;
    m.dst = kKombi; m.src = 0; m.fblock = kFb; m.inst = 0; m.fkt = fkt; m.opType = 6; m.hdrTag = 0xFFFFu;
    m.data = data;
    pthread_mutex_lock(&g_mx);
    Pending& p = g_pend[g_pendNext++ % 128];
    p.fkt = fkt; p.inst0 = data.size() > 0 ? data[0] : 0; p.inst1 = data.size() > 1 ? data[1] : 0; p.t = nowMs(); p.used = false;
    pthread_mutex_unlock(&g_mx);
    g_most.send(m);
    usleep(15000);                                   // a few ms between commands, like the NBT's own bursts
}
// results of the cluster go to the NBT's own client; we see them on the tap. One that matches none of our commands of
// the last 8 s = the iDrive navigation draws.
// --bench: time from sending an ImageAddBitmap to its answer
volatile unsigned g_benchInst = 0; volatile int g_benchOp = -1; volatile long long g_benchT = 0;
volatile int g_cmdFkt = -1, g_cmdOp = -1; volatile uint8_t g_cmdErr = 0;
void onMsg(const nbt::most::View& m, nbt::most::MsgClass cls, void*) {
    if (g_cmdFkt >= 0 && cls != nbt::most::kTxStatus && m.fblock == kFb && m.src == kKombi && (int)m.fkt == g_cmdFkt && g_cmdOp < 0) {
        g_cmdErr = m.len > 2 ? m.data[2] : (m.len > 0 ? m.data[0] : 0);
        g_cmdOp = m.op;
    }
    if (g_sizeInst >= 0 && cls != nbt::most::kTxStatus && m.fblock == kFb && m.src == kKombi && m.fkt == 0xC04) {
        const bool mine = m.len >= 2 && (int)((m.data[0] << 8) | m.data[1]) == g_sizeInst;
        if ((m.op == 0xC || m.op == 0xD) && mine && m.len >= 6) {     // [inst]([01])[w u16][h u16]
            g_sizeW = (unsigned)((m.data[m.len - 4] << 8) | m.data[m.len - 3]);
            g_sizeH = (unsigned)((m.data[m.len - 2] << 8) | m.data[m.len - 1]);
            g_sizeAnswer = 1;
        } else if (m.op == 0xF || m.op == 0x9) g_sizeAnswer = 2;
    }
    if (m.fblock == kFb && m.src == kKombi && m.fkt == 0x000 && m.op == 0xC && !g_probeFktDone) {
        g_probeFktHasC01 = cdetect::listsC01(m.data, m.len) ? 1 : 0;   // a 6WA lists C01 too (cluster_detect.hpp)
        g_probeFktLen = m.len < sizeof(g_probeFktRaw) ? m.len : sizeof(g_probeFktRaw);
        memcpy(g_probeFktRaw, m.data, g_probeFktLen);
        g_probeFktDone = 1;
    }
    if (m.fblock == kFb && m.src == kKombi && m.fkt == 0xC04 && g_probeC04 < 0) {
        const int a = cdetect::c04Answer(m.op);
        if (a >= 0) { g_probeC04 = a; g_probeC04T = nowMs(); }
    }
    if (m.fblock == kFb && m.src == kKombi && m.fkt == 0xC04 && g_probeC04Op < 0)   // any answer's op, for the log: two
        g_probeC04Op = m.op;   // 6WA cars (JayJay3071/nbt-android-auto #104, #108) were detected as 6WB with C04(17)=-1
    if (g_benchInst && m.fblock == kFb && m.fkt == 0xC05) {
        if (cls == nbt::most::kTxStatus) printf("[bench] transmit status %u\n", (unsigned)m.varVal);
        else if (m.src == kKombi && m.len >= 2 && (unsigned)((m.data[0] << 8) | m.data[1]) == g_benchInst && g_benchOp < 0) {
            g_benchT = nowMs(); g_benchOp = m.op;
        }
    }
    if (g_probe && m.fblock == kFb && m.src == kKombi && (m.fkt >= 0xC00 || m.fkt == 0x300 || m.op != 0xD)) {
        char hex[100] = ""; size_t o = 0;
        for (size_t i = 0; i < m.len && i < 24; ++i) o += snprintf(hex + o, sizeof(hex) - o, "%02X ", m.data[i]);
        printf("[bmp] answer fkt %03X op %X tx %u len %u: %s\n", m.fkt, m.op, m.txType, (unsigned)m.len, hex);
    }
    if (m.fblock != kFb || m.src != kKombi || m.op != 0xD) return;
    const long long t = nowMs();
    bool ours = false;
    pthread_mutex_lock(&g_mx);
    for (unsigned i = 0; i < 128 && !ours; ++i) {
        Pending& p = g_pend[i];
        if (!p.used && p.fkt == m.fkt && t - p.t < 8000 && (m.len < 2 || (m.data[0] == p.inst0 && m.data[1] == p.inst1))) {
            p.used = true; ours = true;
        }
    }
    pthread_mutex_unlock(&g_mx);
    if (!ours) {
        // the iDrive navigation draws in bursts (polygons 21D, buffer swaps 20E, cursor C06, bar 227): only several foreign
        // drawing results within 3 s count (car 2026-11-08: single stray results made v2 yield wrongly)
        static long long first = 0; static unsigned count = 0;
        const bool drawing = m.fkt == 0x21D || m.fkt == 0x20E || m.fkt == 0xC06 || m.fkt == 0x227 || m.fkt == 0xC09;
        if (t - first > 3000) { first = t; count = 0; }
        if (drawing) ++count;
        static long long lastLog = 0;
        if (t - lastLog > 1000) {
            lastLog = t;
            printf("[cluster] foreign result fkt %03X len %u: %02X %02X %02X %02X (count %u)\n", m.fkt, (unsigned)m.len,
                   m.len > 0 ? m.data[0] : 0, m.len > 1 ? m.data[1] : 0, m.len > 2 ? m.data[2] : 0, m.len > 3 ? m.data[3] : 0, count);
        }
        if (count >= 4) { g_bmwUntil = t + 20000; ++g_bmwResults; }
    }
}

void visible(unsigned inst, bool on) { if (!inst) return; std::vector<uint8_t> b; put16(b, inst); b.push_back(on ? 1 : 0); send(0x204, b); }
void swapInst(unsigned oldInst, unsigned newInst) { if (!oldInst || !newInst) return; std::vector<uint8_t> b; put16(b, oldInst); put16(b, newInst); send(0x20E, b); }
void clearInst(unsigned inst) { if (!inst) return; std::vector<uint8_t> b; put16(b, inst); send(0x220, b); }
void colour(unsigned inst, uint8_t c) { if (!inst) return; std::vector<uint8_t> b; put16(b, inst); b.push_back(c); send(0x21B, b); }
void lineWidth(unsigned inst, uint8_t w) { if (!inst) return; std::vector<uint8_t> b; put16(b, inst); b.push_back(w); send(0x219, b); }
void bar(int value) {
    std::vector<uint8_t> b; put16(b, kBar);
    b.push_back(0); b.push_back(0); b.push_back((uint8_t)(value >> 8)); b.push_back((uint8_t)value);   // i32 value
    b.push_back(2); send(0x227, b);
}
void text(unsigned inst, const std::string& iso) {
    if (!inst) return;
    std::vector<uint8_t> b; put16(b, inst); b.push_back(1);          // 01 = ISO-8859-15 (car-verified, umlauts ok)
    for (size_t i = 0; i < iso.size(); ++i) b.push_back((uint8_t)iso[i]);
    b.push_back(0); send(0x210, b);
}
// UTF-16BE text for HUD layouts (hud-f15 / hud-f11): [inst][00][UTF-16BE][00 00]
void textUtf16(unsigned inst, const std::vector<unsigned>& cps) {
    if (!inst) return;
    std::vector<uint8_t> b; put16(b, inst); b.push_back(0);
    for (size_t i = 0; i < cps.size(); ++i) put16(b, (int)cps[i]);
    b.push_back(0); b.push_back(0); send(0x210, b);
}
static const unsigned kHudSubInsts[] = { 0x09, 0x0A, 0x0B, 0x0F, 0x11, 0x13, 0x14 };
void hudSubVisible(bool on) {
    for (size_t i = 0; i < sizeof(kHudSubInsts) / sizeof(kHudSubInsts[0]); ++i)
        visible(kHudSubInsts[i], on);
}
void hudBarValue(int value) {
    if (value < 0) value = 0;
    if (value > 255) value = 255;
    for (size_t i = 0; i < sizeof(kHudSubInsts) / sizeof(kHudSubInsts[0]); ++i) {
        std::vector<uint8_t> b; put16(b, kHudSubInsts[i]);
        b.push_back(0); b.push_back(0); b.push_back((uint8_t)(value >> 8)); b.push_back((uint8_t)value);
        b.push_back(2); send(0x227, b);
    }
}
void hudDualText(unsigned inst, const std::string& ascii) {
    if (!inst) return;
    textUtf16(inst, ctext::codePoints(ascii));
    text(inst, ascii);
}
// the street: coding, text and end as ctext::street() made them. One in UTF-16 goes after an empty ISO text, so a
// cluster that refuses UTF-16 shows no street rather than the one before (not car-tested: cluster_text.hpp).
void streetText(unsigned inst, const std::string& coded) {
    static bool said = false;
    if (ctext::wide(coded)) {
        if (!said) { printf("[cluster] street outside ISO-8859-15: sent in UTF-16\n"); said = true; }
        text(inst, "");
    }
    std::vector<uint8_t> b; put16(b, inst); b.insert(b.end(), coded.begin(), coded.end()); send(0x210, b);
}

// ---- arrow geometry: outline of a thick path with an arrow head (plane 0x1F, y grows downwards) ----------------------
struct Pt { int x, y; };
unsigned g_item = 0x80;
unsigned g_inst = kDraw;                             // instance the polygons go to
void polyline(const std::vector<Pt>& p, int type) {
    std::vector<uint8_t> b; put16(b, g_inst); put16(b, g_item++); b.push_back((uint8_t)type); b.push_back((uint8_t)p.size());
    for (size_t i = 0; i < p.size(); ++i) {
        if (g_xf) {   // 6WA cluster geometry -> 0x07/0x08 HUD surface
            put16(b, (int)floor((p[i].x - k6waCx) * g_hudScale + g_hudCx + 0.5));
            put16(b, (int)floor((p[i].y - k6waCy) * g_hudScale + g_hudCy + 0.5));
            continue;
        }
        if (g_sc == 1 && g_ox == 0 && g_oy == 0) { put16(b, p[i].x); put16(b, p[i].y); continue; }
        put16(b, (int)floor(g_ox + p[i].x * g_sc + 0.5)); put16(b, (int)floor(g_oy + p[i].y * g_sc + 0.5));
    }
    send(0x21D, b);
}
const double kPi = 3.14159265358979;
const double kHalf = 10;                             // half shaft width
struct V { double x, y; };
V norm(V a) { double l = sqrt(a.x * a.x + a.y * a.y); V r = { l > 0 ? a.x / l : 0, l > 0 ? a.y / l : 0 }; return r; }
Pt P(double x, double y) { Pt p; p.x = (int)floor(x + 0.5); p.y = (int)floor(y + 0.5); return p; }
// path: centre line from the car to the arrow tip base; the head (length 26, half width 24) continues the last segment
void arrowOutline(const std::vector<V>& path, double half = kHalf, double headLen = 28, double headHalf = 25, int type = 2) {
    const size_t n = path.size();
    if (n < 2) return;
    // offset lines on both sides; at a joint the inner side meets in the miter point, the outer side is bevelled when
    // the turn is sharp (car 2026-11-08: a 135 degree miter shot far out and drew a big triangle)
    std::vector<V> sideA, sideB;                         // A = +normal side, B = -normal side
    for (size_t i = 0; i < n; ++i) {
        V d1 = i > 0 ? norm(V{path[i].x - path[i - 1].x, path[i].y - path[i - 1].y}) : norm(V{path[1].x - path[0].x, path[1].y - path[0].y});
        V d2 = i + 1 < n ? norm(V{path[i + 1].x - path[i].x, path[i + 1].y - path[i].y}) : d1;
        V n1 = { -d1.y, d1.x }, n2 = { -d2.y, d2.x };
        const double dot = d1.x * d2.x + d1.y * d2.y, cross = d1.x * d2.y - d1.y * d2.x;
        V m = norm(V{n1.x + n2.x, n1.y + n2.y});
        double c = m.x * n1.x + m.y * n1.y; if (c < 0.2) c = 0.2;
        const double k = half / c;
        V mA = { path[i].x + m.x * k, path[i].y + m.y * k }, mB = { path[i].x - m.x * k, path[i].y - m.y * k };
        if (i == 0 || i + 1 == n || dot > 0.5) { sideA.push_back(mA); sideB.push_back(mB); continue; }
        // sharp joint: cross > 0 = the path bends towards +normal... the outer side is the other one
        V a1 = { path[i].x + n1.x * half, path[i].y + n1.y * half }, a2 = { path[i].x + n2.x * half, path[i].y + n2.y * half };
        V b1 = { path[i].x - n1.x * half, path[i].y - n1.y * half }, b2 = { path[i].x - n2.x * half, path[i].y - n2.y * half };
        if (cross > 0) { sideA.push_back(mA); sideB.push_back(b1); sideB.push_back(b2); }     // B is outer
        else { sideA.push_back(a1); sideA.push_back(a2); sideB.push_back(mB); }                // A is outer
    }
    V d = norm(V{path[n - 1].x - path[n - 2].x, path[n - 1].y - path[n - 2].y}), nn = { -d.y, d.x };
    V tip = { path[n - 1].x + d.x * headLen, path[n - 1].y + d.y * headLen };
    std::vector<Pt> o;
    for (size_t i = 0; i < sideA.size(); ++i) o.push_back(P(sideA[i].x, sideA[i].y));
    o.push_back(P(path[n - 1].x + nn.x * headHalf, path[n - 1].y + nn.y * headHalf));
    o.push_back(P(tip.x, tip.y));
    o.push_back(P(path[n - 1].x - nn.x * headHalf, path[n - 1].y - nn.y * headHalf));
    for (size_t i = sideB.size(); i-- > 0;) o.push_back(P(sideB[i].x, sideB[i].y));
    if (type == 2) o.push_back(o[0]);                    // closed outline (filled polygons close themselves)
    polyline(o, type);
}V at(V o, double angDeg, double len) { double a = angDeg * kPi / 180; V p = { o.x + sin(a) * len, o.y - cos(a) * len }; return p; }
double g_dy = 0;                                     // big arrow moved up while a lane row is shown
double g_lift = 32;                                  // everything raised (car 2026-11-08: still too low); HUD: 0
double Y(double y) { return y - g_dy - g_lift; }
// the plane is drawn in perspective: vertical distances look about half as long as horizontal ones, so vertical
// components are stretched (car 2026-11-08: arrows looked squashed, the upper part vanished behind the horizon)
double kStretch = 1.5;                               // HUD: 1 (flat field)
V atS(V o, double angDeg, double len) { double a = angDeg * kPi / 180; V p = { o.x + sin(a) * len, o.y - cos(a) * len * kStretch }; return p; }
void bigArrow(const std::vector<V>& p) { arrowOutline(p, kHalf, 28, 25, g_filled ? 3 : 2); }
void shaft(double x, double y0, double y1, double half) {
    std::vector<Pt> q; q.push_back(P(x - half, y0)); q.push_back(P(x + half, y0)); q.push_back(P(x + half, y1)); q.push_back(P(x - half, y1));
    polyline(q, 3);
}
void discFill(V c, double r) {
    std::vector<Pt> q;
    for (int i = 0; i < 24; ++i) { V p = atS(c, i * 15.0, r); q.push_back(P(p.x, p.y)); }
    polyline(q, 3);
}
void turnArrow(double angDeg) {
    std::vector<V> p; p.push_back(V{116, Y(172)});
    if (angDeg == 0) { p.push_back(V{116, Y(78)}); bigArrow(p); return; }
    const double ky = (kStretch == 1.0 && fabs(angDeg) >= 75.0) ? 108.0 : 128.0;
    V knee = { 116, Y(ky) };
    p.push_back(knee);
    p.push_back(atS(knee, angDeg, 46));
    bigArrow(p);
}
void uTurn(bool left) {
    int s = left ? -1 : 1;
    std::vector<V> p; p.push_back(V{116.0 - s * 22, Y(172)}); p.push_back(V{116.0 - s * 22, Y(96)});
    p.push_back(V{116.0 + s * 22, Y(96)}); p.push_back(V{116.0 + s * 22, Y(132)});
    bigArrow(p);
}
void roundabout(double exitDeg, const std::string& others = "") {
    V c = { 116, Y(116) };
    if (g_filled) {
        discFill(c, 24 + kHalf / 2);
        colour(g_inst, 0); discFill(c, 24 - kHalf / 2);
        colour(g_inst, g_hud.white);
        shaft(116, Y(172), Y(116) + 24 * kStretch + kHalf / 2, kHalf);
        for (size_t i = 0; i < others.size();) {
            const double d = 180.0 - atof(others.c_str() + i);
            V a = atS(c, d, 24 + kHalf / 2), b = atS(c, d, 36), n = norm(V{b.y - a.y, a.x - b.x});
            std::vector<Pt> q; q.push_back(P(a.x + n.x * 3, a.y + n.y * 3)); q.push_back(P(b.x + n.x * 3, b.y + n.y * 3));
            q.push_back(P(b.x - n.x * 3, b.y - n.y * 3)); q.push_back(P(a.x - n.x * 3, a.y - n.y * 3));
            polyline(q, 3);
            const size_t e = others.find(',', i);
            if (e == std::string::npos) break;
            i = e + 1;
        }
        std::vector<V> ex; ex.push_back(atS(c, exitDeg, 24)); ex.push_back(atS(c, exitDeg, 44));
        bigArrow(ex);
        return;
    }
    std::vector<Pt> ring;
    for (int i = 0; i <= 16; ++i) { V p = atS(c, i * 22.5, 24); ring.push_back(P(p.x, p.y)); }
    polyline(ring, 2);
    std::vector<Pt> inl; inl.push_back(P(116 - kHalf, Y(172))); inl.push_back(P(116 - kHalf, Y(116) + 24 * kStretch));
    polyline(inl, 2);
    std::vector<Pt> inr; inr.push_back(P(116 + kHalf, Y(172))); inr.push_back(P(116 + kHalf, Y(116) + 24 * kStretch));
    polyline(inr, 2);
    // the roundabout's other exits (CarPlay, nav.state exits=): short stubs, so the arrow's exit can be counted
    for (size_t i = 0; i < others.size();) {
        const double d = 180.0 - atof(others.c_str() + i);
        V a = atS(c, d, 24), b = atS(c, d, 34);
        std::vector<Pt> stub; stub.push_back(P(a.x, a.y)); stub.push_back(P(b.x, b.y)); polyline(stub, 2);
        const size_t e = others.find(',', i);
        if (e == std::string::npos) break;
        i = e + 1;
    }
    std::vector<V> ex; ex.push_back(atS(c, exitDeg, 24)); ex.push_back(atS(c, exitDeg, 44));
    arrowOutline(ex);
}void destination() {
    if (g_filled) shaft(104, Y(172), Y(90), 2);
    else { std::vector<Pt> pole; pole.push_back(P(104, Y(172))); pole.push_back(P(104, Y(90))); polyline(pole, 2); }
    std::vector<Pt> flag; flag.push_back(P(104, Y(90))); flag.push_back(P(150, Y(102))); flag.push_back(P(104, Y(116)));
    flag.push_back(P(104, Y(90)));
    polyline(flag, 3);
}
// ---- 6WA flat 2D arrow geometry (instances 0x05/0x06, BMW arrows sit in x 48..124, y 37..107, center ~86,74) --------
double Y6(double y) { return y - g_6waLift; }
void turnArrow6wa(double angDeg) {
    std::vector<V> p; p.push_back(V{86, Y6(106)});
    if (angDeg == 0) { p.push_back(V{86, Y6(58)}); arrowOutline(p, 7, 22, 19, 3); return; }
    V knee = { 86, Y6(74) };
    p.push_back(knee);
    p.push_back(at(knee, angDeg, 18));
    arrowOutline(p, 7, 20, 18, 3);
}
void uTurn6wa(bool left) {
    const int s = left ? -1 : 1;
    std::vector<V> p;
    p.push_back(V{86.0 - s * 16, Y6(106)}); p.push_back(V{86.0 - s * 16, Y6(52)});
    p.push_back(V{86.0 + s * 16, Y6(52)}); p.push_back(V{86.0 + s * 16, Y6(80)});
    arrowOutline(p, 6, 18, 15, 3);
}
void roundabout6wa(double exitDeg, const std::string& others = "") {
    V c = { 86, Y6(70) };
    std::vector<Pt> ring;
    for (int i = 0; i <= 16; ++i) { V p = at(c, i * 22.5, 16); ring.push_back(P(p.x, p.y)); }
    polyline(ring, 2);
    std::vector<Pt> stem;
    stem.push_back(P(86 - 5, Y6(106))); stem.push_back(P(86 + 5, Y6(106)));
    stem.push_back(P(86 + 5, Y6(86))); stem.push_back(P(86 - 5, Y6(86)));
    polyline(stem, 3);
    for (size_t i = 0; i < others.size();) {
        const double d = 180.0 - atof(others.c_str() + i);
        V a = at(c, d, 16), b = at(c, d, 24);
        std::vector<Pt> stub; stub.push_back(P(a.x, a.y)); stub.push_back(P(b.x, b.y)); polyline(stub, 2);
        const size_t e = others.find(',', i);
        if (e == std::string::npos) break;
        i = e + 1;
    }
    std::vector<V> ex; ex.push_back(at(c, exitDeg, 16)); ex.push_back(at(c, exitDeg, 24));
    arrowOutline(ex, 5, 14, 12, 3);
}
void destination6wa() {
    std::vector<Pt> pole;
    pole.push_back(P(72, Y6(106))); pole.push_back(P(76, Y6(106))); pole.push_back(P(76, Y6(42))); pole.push_back(P(72, Y6(42)));
    polyline(pole, 3);
    std::vector<Pt> flag;
    flag.push_back(P(76, Y6(42))); flag.push_back(P(114, Y6(54))); flag.push_back(P(76, Y6(68)));
    polyline(flag, 3);
}
void drawManeuver6wa(int type, bool hasAngle, long long angle, const std::string& exits = "") {
    switch (type) {
        case 3: case 5: turnArrow6wa(-45); break;
        case 4: case 6: turnArrow6wa(45); break;
        case 7: turnArrow6wa(-90); break;
        case 8: turnArrow6wa(90); break;
        case 9: turnArrow6wa(-135); break;
        case 10: turnArrow6wa(135); break;
        case 11: uTurn6wa(true); break;
        case 12: uTurn6wa(false); break;
        case 13: case 15: case 17: case 19: case 21: case 23: case 25: case 27: turnArrow6wa(-35); break;
        case 14: case 16: case 18: case 20: case 22: case 24: case 26: case 28: turnArrow6wa(35); break;
        case 29: turnArrow6wa(0); break;                       // MERGE_SIDE_UNSPECIFIED (not a roundabout!)
        case 32: case 33: case 34: case 35: case 43: case 44: case 45: case 46: {
            double exitDeg = hasAngle ? 180.0 - (double)angle : 0.0;
            if (type == 32 || type == 33 || type == 43 || type == 44) exitDeg = hasAngle ? (double)angle - 180.0 : 0.0;
            roundabout6wa(exitDeg, exits);
            break;
        }
        case 39: case 40: case 41: case 42: destination6wa(); break;
        default: turnArrow6wa(0); break;
    }
}
int askSize(unsigned inst, bool threeBytes, uint32_t tx, int timeoutMs = 1500) {
    g_sizeAnswer = 0; g_sizeW = g_sizeH = 0; g_sizeInst = (int)inst;
    std::vector<uint8_t> b; put16(b, inst); if (threeBytes) b.push_back(1);
    send(0xC04, b, tx);
    const long long t0 = nowMs();
    while (!g_sizeAnswer && nowMs() - t0 < timeoutMs && !g_stop) usleep(20000);
    const int r = g_sizeAnswer;
    g_sizeInst = -1;
    return r;
}
void setupHudLayout(const std::string& want, bool swapText) {
    g_mode = kModeHud;
    g_hud = (want == "hud-f11") ? kHudF11 : kHudF15;
    if (swapText && g_hud.dist) { const unsigned s = g_hud.street; g_hud.street = g_hud.dist; g_hud.dist = s; }
    unsigned w = 0, h = 0;
    for (int round = 0; round < 3 && !g_stop && !w; ++round) {
        if (askSize(g_hud.draw, false, 0, 600) == 1 && g_sizeW && g_sizeH) { w = g_sizeW; h = g_sizeH; break; }
        usleep(400000);
    }
    if (!w || !h) { w = 126; h = 77; }
    g_hudW = w; g_hudH = h;
    g_filled = true;
    g_lift = 0; kStretch = 1;
    g_sc = std::min((w - 4) / 160.0, (h - 4) / 136.0);
    g_ox = w / 2.0 - 116 * g_sc; g_oy = h / 2.0 - 108 * g_sc;
    printf("[cluster] layout %s: picture field %X/%X is %ux%u, scale %.2f, street field %X, distance field %X\n",
           g_hud.name, g_hud.draw, g_hud.other, w, h, g_sc, g_hud.street, g_hud.dist);
}
void detectCluster(bool swapText) {
    nbt::most::Msg q;
    q.txType = 0; q.varTag = 1; q.varVal = 0;
    q.dst = kKombi; q.src = 0; q.fblock = kFb; q.inst = 0; q.fkt = 0x000; q.opType = 1; q.hdrTag = 0xFFFFu;
    g_most.send(q);
    std::vector<uint8_t> b; put16(b, kArea); b.push_back(1);
    const long long tq = nowMs();
    send(0xC04, b);
    // a 6WA answers this C04 with op=F or op=9; wait up to 6 s if delayed (cluster_detect.hpp)
    while (cdetect::waiting(g_probeFktDone != 0, g_probeC04, nowMs() - tq) && !g_stop) usleep(cdetect::kStepMs * 1000);
    if (cdetect::is6wa(g_probeFktDone != 0, g_probeFktHasC01 != 0, g_probeC04)) g_mode = kMode6wa;
    printf("[cluster] detected %s (FktIDs=%d C01=%d C04(17)=%d, its op %d, after %lld ms)\n",
           g_mode == kMode6wa ? "6WA" : "6WB", g_probeFktDone, g_probeFktHasC01, g_probeC04, g_probeC04Op,
           g_probeC04T < 0 ? -1LL : (long long)(g_probeC04T - tq));
    printf("[cluster] FktIDs answer, %u bytes:", (unsigned)g_probeFktLen);
    for (size_t i = 0; i < g_probeFktLen; ++i) printf(" %02X", g_probeFktRaw[i]);
    printf("\n");
    // On F10/F11/F3x with 6WA + full-colour windscreen HUD, 0x15 answers ImageGetSize (286x150) and 0x0C is HUD street text:
    if (g_mode == kMode6wa && !g_6waHudForced && askSize(kHudBmpProbe, false, 0, 350) == 1 && g_sizeW > 0) {
        printf("[cluster] windscreen HUD detected (0x15 is %ux%u) -> using hud-f11 layout\n", g_sizeW, g_sizeH);
        setupHudLayout("hud-f11", swapText);
    }
}
// ---- lane row at the bottom of the plane: one small filled arrow per lane, the lane(s) to take bright ----------------
struct Lane { int shape; bool take; };
std::vector<Lane> parseLanes(const std::string& s) {      // "4h,1o,1o"
    std::vector<Lane> v;
    size_t i = 0;
    while (i < s.size()) {
        size_t e = s.find(',', i); if (e == std::string::npos) e = s.size();
        if (e > i) { Lane l; l.shape = atoi(s.c_str() + i); l.take = s[e - 1] == 'h'; v.push_back(l); }
        i = e + 1;
    }
    return v;
}
// lane row in the flat strip 0x23 (283 x 40) right above the cluster's info line, where the iDrive navigation shows its
// lanes (car 2026-11-08, frame test). One lane: filled = a lane to take, outline only = the others (grey was invisible).
void smallArrow(double cx, double angDeg, bool uturnLeft, bool uturnRight, bool take) {
    const double base = 35, knee = 21;
    const int type = take ? 3 : 2;
    std::vector<V> p; p.push_back(V{cx, base});
    if (uturnLeft || uturnRight) {
        const double s = uturnLeft ? -1 : 1;
        p.push_back(V{cx, 14}); p.push_back(V{cx + s * 10, 14}); p.push_back(V{cx + s * 10, 20});
    } else if (angDeg == 0) p.push_back(V{cx, 14});
    else { V k = { cx, knee }; p.push_back(k); p.push_back(at(k, angDeg, 7)); }
    arrowOutline(p, 3, 8, 7, type);
}
void drawLanes(const std::vector<Lane>& lanes) {
    static const double ang[10] = { 0, 0, -45, 45, -90, 90, -135, 135, 0, 0 };
    const double step = 30, x0 = 141 - step * (lanes.size() - 1) / 2.0;
    g_inst = kLanes; g_item = 0x80;
    clearInst(kLanes); colour(kLanes, kColour); lineWidth(kLanes, kLaneLine);
    for (size_t i = 0; i < lanes.size() && i < 9; ++i) {
        int sh = lanes[i].shape; if (sh < 0 || sh > 9) sh = 1;
        smallArrow(x0 + i * step, ang[sh], sh == 8, sh == 9, lanes[i].take);
    }
    g_inst = kDraw;
}
const double* strokes(char c, int& n);
// Compact vector lane row drawn as solid filled polygons (type = 3) so lanes never depend on hardware lineWidth:
// recommended lanes = bold white arrows; other lanes = slim accent/dim arrows with divider ticks.
void drawHudLanes(const std::vector<Lane>& lanes, double cx, double yBase, double yTop, double maxSpan,
                  double shaftHalf, double headLen, double headHalf, uint8_t takeCol = 0, uint8_t otherCol = 0) {
    if (lanes.empty()) return;
    static const double ang[10] = { 0, 0, -45, 45, -90, 90, -135, 135, 0, 0 };
    const size_t cnt = lanes.size() < 6 ? lanes.size() : 6;
    const double idealStep = maxSpan / 4.0;
    const double step = cnt <= 1 ? 0 : std::min(idealStep, maxSpan / (double)(cnt - 1));
    const double x0 = cx - step * (cnt - 1) / 2.0;
    const double yKnee = yBase - (yBase - yTop) * 0.56;
    const double arm = (yBase - yTop) * 0.38;
    uint8_t curCol = 0;
    for (size_t i = 0; i < cnt; ++i) {
        int sh = lanes[i].shape; if (sh < 0 || sh > 9) sh = 1;
        const bool take = lanes[i].take;
        const uint8_t wantCol = take ? takeCol : otherCol;
        if (wantCol && wantCol != curCol) { colour(g_inst, wantCol); curCol = wantCol; }
        const double x = x0 + i * step;
        const double yT = take ? yTop : (yBase - (yBase - yTop) * 0.82);
        std::vector<V> p; p.push_back(V{x, yBase});
        if (sh == 8 || sh == 9) {
            const double s = (sh == 8) ? -1.0 : 1.0;
            p.push_back(V{x, yT}); p.push_back(V{x + s * arm, yT}); p.push_back(V{x + s * arm, yKnee});
        } else if (ang[sh] == 0) {
            p.push_back(V{x, yT});
        } else {
            V k = { x, yKnee }; p.push_back(k); p.push_back(at(k, ang[sh], take ? arm : arm * 0.8));
        }
        if (take) arrowOutline(p, shaftHalf, headLen, headHalf, 3);
        else arrowOutline(p, shaftHalf * 0.64, headLen * 0.76, headHalf * 0.72, 3);
    }
    if (takeCol && curCol != takeCol) colour(g_inst, takeCol);
}
struct RawCoords {
    bool xf; double sc, ox, oy;
    RawCoords() : xf(g_xf), sc(g_sc), ox(g_ox), oy(g_oy) { g_xf = false; g_sc = 1; g_ox = 0; g_oy = 0; }
    ~RawCoords() { g_xf = xf; g_sc = sc; g_ox = ox; g_oy = oy; }
};
// Closed filled polygon ribbon (type = 3) around an open path; renders brightly on HUDs where type=2 lines have 0 width.
void strokeRibbon(const std::vector<V>& path, double half) {
    std::vector<V> clean;
    for (size_t i = 0; i < path.size(); ++i) {
        if (clean.empty() || fabs(path[i].x - clean.back().x) > 0.05 || fabs(path[i].y - clean.back().y) > 0.05)
            clean.push_back(path[i]);
    }
    const size_t n = clean.size();
    if (n == 0) return;
    if (n == 1) {
        std::vector<Pt> q;
        q.push_back(P(clean[0].x - half, clean[0].y - half));
        q.push_back(P(clean[0].x + half, clean[0].y - half));
        q.push_back(P(clean[0].x + half, clean[0].y + half));
        q.push_back(P(clean[0].x - half, clean[0].y + half));
        polyline(q, 3);
        return;
    }
    std::vector<V> sideA, sideB;
    for (size_t i = 0; i < n; ++i) {
        V d1 = i > 0 ? norm(V{clean[i].x - clean[i - 1].x, clean[i].y - clean[i - 1].y})
                     : norm(V{clean[1].x - clean[0].x, clean[1].y - clean[0].y});
        V d2 = i + 1 < n ? norm(V{clean[i + 1].x - clean[i].x, clean[i + 1].y - clean[i].y}) : d1;
        V n1 = { -d1.y, d1.x }, n2 = { -d2.y, d2.x };
        const double dot = d1.x * d2.x + d1.y * d2.y, cross = d1.x * d2.y - d1.y * d2.x;
        V m = norm(V{n1.x + n2.x, n1.y + n2.y});
        double c = m.x * n1.x + m.y * n1.y;
        if (c < 0.35) c = 0.35;
        const double k = half / c;
        V mA = { clean[i].x + m.x * k, clean[i].y + m.y * k };
        V mB = { clean[i].x - m.x * k, clean[i].y - m.y * k };
        if (i == 0 || i + 1 == n || dot > 0.35) {
            sideA.push_back(mA);
            sideB.push_back(mB);
        } else if (cross > 0) {
            sideA.push_back(mA);
            sideB.push_back(V{clean[i].x - n1.x * half, clean[i].y - n1.y * half});
            sideB.push_back(V{clean[i].x - n2.x * half, clean[i].y - n2.y * half});
        } else {
            sideA.push_back(V{clean[i].x + n1.x * half, clean[i].y + n1.y * half});
            sideA.push_back(V{clean[i].x + n2.x * half, clean[i].y + n2.y * half});
            sideB.push_back(mB);
        }
    }
    std::vector<Pt> o;
    for (size_t i = 0; i < sideA.size(); ++i) o.push_back(P(sideA[i].x, sideA[i].y));
    for (size_t i = sideB.size(); i-- > 0;) o.push_back(P(sideB[i].x, sideB[i].y));
    if (o.size() >= 3) polyline(o, 3);
}
// Filled annular ring drawn as two non-self-intersecting C-polygons (type = 3).
void drawFilledRing(double cx, double cy, double rIn, double rOut) {
    for (int half = 0; half < 2; ++half) {
        std::vector<Pt> poly;
        for (int i = 0; i <= 9; ++i) {
            const double a = (half * 9 + i) * (kPi / 9.0);
            poly.push_back(P(cx + sin(a) * rOut, cy - cos(a) * rOut));
        }
        for (int i = 9; i >= 0; --i) {
            const double a = (half * 9 + i) * (kPi / 9.0);
            poly.push_back(P(cx + sin(a) * rIn, cy - cos(a) * rIn));
        }
        polyline(poly, 3);
    }
}
void drawFilledGlyph(char c, double x0, double y0, double sc, double halfW) {
    if (c == '.') {
        std::vector<Pt> q;
        q.push_back(P(x0 + 0.1 * sc, y0 + 6.4 * sc));
        q.push_back(P(x0 + 1.5 * sc, y0 + 6.4 * sc));
        q.push_back(P(x0 + 1.5 * sc, y0 + 8.0 * sc));
        q.push_back(P(x0 + 0.1 * sc, y0 + 8.0 * sc));
        polyline(q, 3);
        return;
    }
    int n = 0; const double* p = strokes(c, n);
    if (!p || n < 2) return;
    std::vector<V> seg;
    for (int i = 0; i < n; ++i) {
        if (p[2 * i] < 0) {
            if (seg.size() >= 2) strokeRibbon(seg, halfW);
            seg.clear();
            continue;
        }
        seg.push_back(V{x0 + p[2 * i] * sc, y0 + p[2 * i + 1] * sc});
    }
    if (seg.size() >= 2) strokeRibbon(seg, halfW);
}
// Vector European speed limit sign (filled coloured ring + filled white DIN digits) in direct pixel coordinates.
void drawVectorSpeedSign(double cx, double cy, double r, int limit, bool overspeed,
                         uint8_t ringCol = 0, uint8_t digitCol = 0) {
    if (limit <= 0) return;
    RawCoords raw;
    if (ringCol) colour(g_inst, ringCol);
    const double rim = std::max(2.2, r * 0.21);
    drawFilledRing(cx, cy, r - rim, r);
    if (overspeed) drawFilledRing(cx, cy, r + 1.1, r + 2.5);
    if (digitCol) colour(g_inst, digitCol);
    char num[8]; snprintf(num, sizeof(num), "%d", limit);
    const size_t len = strlen(num);
    const double h = (len >= 3) ? r * 0.72 : r * 0.92;
    const double sc = h / 8.0, dw = 4.0 * sc, gap = sc * (len >= 3 ? 1.1 : 1.4);
    const double halfW = std::max(0.75, h * 0.082);
    const double total = len * dw + (len > 1 ? (len - 1) * gap : 0);
    double x0 = cx - total / 2.0;
    for (size_t k = 0; k < len; ++k, x0 += dw + gap) {
        const double xShift = (num[k] == '1') ? -0.4 * sc : 0.0;
        drawFilledGlyph(num[k], x0 + xShift, cy - h / 2.0, sc, halfW);
    }
}
// Vector warning triangle /!\ for Waze camera/police/hazard alert or overspeed warning (100% filled type=3 polygons).
void drawVectorAlert(double cx, double cy, double r, uint8_t alertCol = 0, uint8_t restoreCol = 0) {
    RawCoords raw;
    if (alertCol) colour(g_inst, alertCol);
    const double hw = std::max(0.95, r * 0.10);
    std::vector<V> topLegs;
    topLegs.push_back(V{cx + r * 0.96, cy + r * 0.80});
    topLegs.push_back(V{cx, cy - r});
    topLegs.push_back(V{cx - r * 0.96, cy + r * 0.80});
    strokeRibbon(topLegs, hw);
    std::vector<V> baseLeg;
    baseLeg.push_back(V{cx - r * 0.96, cy + r * 0.80});
    baseLeg.push_back(V{cx + r * 0.96, cy + r * 0.80});
    strokeRibbon(baseLeg, hw);
    std::vector<V> barPts;
    barPts.push_back(V{cx, cy - r * 0.28});
    barPts.push_back(V{cx, cy + r * 0.20});
    strokeRibbon(barPts, hw * 0.95);
    std::vector<Pt> dot;
    dot.push_back(P(cx - hw, cy + r * 0.40)); dot.push_back(P(cx + hw, cy + r * 0.40));
    dot.push_back(P(cx + hw, cy + r * 0.58)); dot.push_back(P(cx - hw, cy + r * 0.58));
    polyline(dot, 3);
    if (restoreCol) colour(g_inst, restoreCol);
}
void drawModernDisc(double cx, double cy, double r) {
    std::vector<Pt> q;
    for (int i = 0; i < 18; ++i) {
        const double a = i * (2.0 * kPi / 18.0);
        q.push_back(P(cx + sin(a) * r, cy - cos(a) * r));
    }
    polyline(q, 3);
}
void drawModernRect(double x0, double y0, double x1, double y1) {
    std::vector<Pt> q;
    q.push_back(P(x0, y0)); q.push_back(P(x1, y0));
    q.push_back(P(x1, y1)); q.push_back(P(x0, y1));
    polyline(q, 3);
}
// Filled European speed-limit sign: sleek OEM-style red rim (0x05), large white disc (0x04), sharp jet-black digits (0x09).
void drawModernSpeedSign(double cx, double cy, double r, int limit, const hudvec::Theme& th) {
    if (limit <= 0) return;
    RawCoords raw;
    colour(g_inst, th.speedRing);
    drawModernDisc(cx, cy, r);
    colour(g_inst, th.speedDisc);
    drawModernDisc(cx, cy, r * 0.83);

    char num[8]; snprintf(num, sizeof(num), "%d", limit);
    const size_t len = strlen(num);
    const double h = (len >= 3) ? r * 0.74 : r * 0.94;
    const double sc = h / 8.0, dw = 4.0 * sc, gap = sc * (len >= 3 ? 1.25 : 1.65);
    const double hw = std::max(0.55, h * 0.056);
    const double total = len * dw + (len > 1 ? (len - 1) * gap : 0.0);

    colour(g_inst, th.speedInkCore);
    double x0 = cx - total * 0.5;
    for (size_t k = 0; k < len; ++k, x0 += dw + gap) {
        const double xShift = (num[k] == '1') ? -0.4 * sc : 0.0;
        drawFilledGlyph(num[k], x0 + xShift, cy - h * 0.5, sc, hw);
    }
}
// Filled red-border + white-interior warning triangle with crisp jet-black speed-camera icon inside.
void drawModernCameraAlert(double cx, double cy, double r, const hudvec::Theme& th) {
    RawCoords raw;
    colour(g_inst, th.alertRing);
    {
        std::vector<Pt> tri;
        tri.push_back(P(cx, cy - r * 0.96));
        tri.push_back(P(cx + r * 0.98, cy + r * 0.80));
        tri.push_back(P(cx - r * 0.98, cy + r * 0.80));
        polyline(tri, 3);
    }
    colour(g_inst, th.alertFill);
    {
        std::vector<Pt> inner;
        inner.push_back(P(cx, cy - r * 0.46));
        inner.push_back(P(cx + r * 0.62, cy + r * 0.58));
        inner.push_back(P(cx - r * 0.62, cy + r * 0.58));
        polyline(inner, 3);
    }
    colour(g_inst, th.alertInk);
    drawModernRect(cx - r * 0.25, cy + r * 0.06, cx + r * 0.20, cy + r * 0.37);
    drawModernRect(cx + r * 0.20, cy + r * 0.12, cx + r * 0.31, cy + r * 0.25);
    drawModernRect(cx - r * 0.05, cy + r * 0.37, cx + r * 0.05, cy + r * 0.54);
    colour(g_inst, th.alertFill);
    drawModernRect(cx - r * 0.09, cy + r * 0.15, cx + r * 0.06, cy + r * 0.28);
}
// Lane guidance row (scales cleanly from compact strip to giant full-height <=300m lane view):
// soft grey (0x0D) inactive lanes, dashed grey dividers, bold vivid BMW amber (0x02) active lanes.
void drawModernHudLanes(const std::vector<Lane>& lanes, double xLeft, double xRight,
                        double yBase, double yTop, const hudvec::Theme& th) {
    if (lanes.empty()) return;
    RawCoords raw;
    static const double ang[10] = { 0, 0, -45, 45, -90, 90, -135, 135, 0, 0 };
    const size_t cnt = lanes.size() < 5 ? lanes.size() : 5;
    const double hFull = yBase - yTop;
    const bool giant = (hFull > 50.0);
    const double span = xRight - xLeft;
    const double maxStep = giant ? 24.0 : 16.5;
    const double step = cnt <= 1 ? 0.0 : std::min(maxStep, span / (double)(cnt - 1));
    const double cx = (xLeft + xRight) * 0.5;
    const double x0 = cx - step * (cnt - 1) * 0.5;
    const double sc = std::min(1.75, std::max(1.0, hFull / 42.0));

    // Dashed vertical lane divider ticks between lanes
    if (cnt >= 2) {
        colour(g_inst, th.laneDivider);
        const double dw = giant ? 1.0 : 0.65;
        for (size_t i = 0; i + 1 < cnt; ++i) {
            const double dx = x0 + (i + 0.5) * step;
            if (giant) {
                drawModernRect(dx - dw, yBase - hFull * 0.88, dx + dw, yBase - hFull * 0.68);
                drawModernRect(dx - dw, yBase - hFull * 0.54, dx + dw, yBase - hFull * 0.34);
                drawModernRect(dx - dw, yBase - hFull * 0.20, dx + dw, yBase - hFull * 0.02);
            } else {
                drawModernRect(dx - dw, yBase - hFull * 0.80, dx + dw, yBase - hFull * 0.50);
                drawModernRect(dx - dw, yBase - hFull * 0.34, dx + dw, yBase - hFull * 0.04);
            }
        }
    }

    double shaftT = 2.35 * sc, headLenT = 6.6 * sc, headHalfT = 5.6 * sc;
    double shaftI = 1.85 * sc, headLenI = 5.5 * sc, headHalfI = 4.6 * sc;
    if (cnt >= 2 && step > 0.0) {
        if (headHalfT > step * 0.42) headHalfT = step * 0.42;
        if (headHalfI > step * 0.36) headHalfI = step * 0.36;
        if (shaftT > step * 0.20) shaftT = step * 0.20;
        if (shaftI > step * 0.16) shaftI = step * 0.16;
    }

    uint8_t curCol = 0xFF;
    for (size_t i = 0; i < cnt; ++i) {
        int sh = lanes[i].shape; if (sh < 0 || sh > 9) sh = 1;
        const bool take = lanes[i].take;
        const uint8_t wantCol = take ? th.laneActive : th.laneInactive;
        if (wantCol != curCol) { colour(g_inst, wantCol); curCol = wantCol; }

        const double x = x0 + i * step;
        const double yT = take ? yTop : (yBase - hFull * (giant ? 0.80 : 0.86));
        const double yBend = yBase - (yBase - yT) * 0.54;
        const double maxArm = (cnt >= 2 && step > 0.0) ? step * 0.52 : 20.0;
        const double arm = std::min(maxArm, (yBase - yT) * (take ? 0.36 : 0.30));

        std::vector<V> p;
        p.push_back(V{x, yBase});
        if (sh == 8 || sh == 9) {
            const double s = (sh == 8) ? -1.0 : 1.0;
            p.push_back(V{x, yT});
            p.push_back(V{x + s * arm, yT});
            p.push_back(V{x + s * arm, yBend});
        } else if (ang[sh] == 0) {
            p.push_back(V{x, yT});
        } else {
            // Smooth 2-step bend on lane turn arrow
            V k1 = { x, yBend + 2.2 * sc };
            V tipBase = at(V{x, yBend - 1.0 * sc}, ang[sh], arm);
            V kMid = { x + (tipBase.x - x) * 0.28, yBend - 0.6 * sc };
            p.push_back(k1);
            p.push_back(kMid);
            p.push_back(tipBase);
        }
        if (take) arrowOutline(p, shaftT, headLenT, headHalfT, 3);
        else      arrowOutline(p, shaftI, headLenI, headHalfI, 3);
    }
}
// ---- True 3D perspective road-plane projection & extruded 3D slab geometry for F11/F15 HUD --------------------------
// Ground plane: u = lateral road offset (-55..+55), v = forward distance along road (0.0 at bottom -> 1.0 at horizon).
V proj3d(double u, double v, double cx, double yTop, double yBot) {
    const double dCam = 0.72;
    const double p0 = 1.0;
    const double p1 = dCam / (dCam + 1.0); // ~0.418 at far horizon: strong, realistic 3D road foreshortening
    const double p  = dCam / (dCam + v);
    const double sx = cx + u * p;
    const double sy = yBot - (yBot - yTop) * ((p0 - p) / (p0 - p1));
    return V{ sx, sy };
}
void drawWorldQuad3d(double u0a, double u0b, double v0, double u1a, double u1b, double v1,
                     double cx, double yTop, double yBot) {
    V a = proj3d(u0a, v0, cx, yTop, yBot);
    V b = proj3d(u0b, v0, cx, yTop, yBot);
    V c = proj3d(u1b, v1, cx, yTop, yBot);
    V d = proj3d(u1a, v1, cx, yTop, yBot);
    std::vector<Pt> q;
    q.push_back(P(a.x, a.y)); q.push_back(P(b.x, b.y));
    q.push_back(P(c.x, c.y)); q.push_back(P(d.x, d.y));
    polyline(q, 3);
}
// Build a clockwise screen-space arrow polygon from a ground-plane (u, v) path, then extrude a real 3D vertical wall!
// Ground units: u in [-50..+50], v in [0..1] (1.0 depth = 72.0 lateral units on the road surface).
std::vector<V> buildArrowPoly3d(const std::vector<V>& wpath, double halfW, double headLenU, double headHalfU,
                                double cx, double yTop, double yBot) {
    const double vToU = 72.0;
    std::vector<V> clean;
    for (size_t i = 0; i < wpath.size(); ++i) {
        if (clean.empty() || fabs(wpath[i].x - clean.back().x) > 0.02 || fabs((wpath[i].y - clean.back().y) * vToU) > 0.05)
            clean.push_back(wpath[i]);
    }
    const size_t n = clean.size();
    std::vector<V> out;
    if (n < 2) return out;

    std::vector<V> sideL, sideR;
    for (size_t i = 0; i < n; ++i) {
        V d1 = i > 0 ? norm(V{clean[i].x - clean[i - 1].x, (clean[i].y - clean[i - 1].y) * vToU})
                     : norm(V{clean[1].x - clean[0].x, (clean[1].y - clean[0].y) * vToU});
        V d2 = i + 1 < n ? norm(V{clean[i + 1].x - clean[i].x, (clean[i + 1].y - clean[i].y) * vToU}) : d1;
        V l1 = { -d1.y, d1.x }, l2 = { -d2.y, d2.x };
        V ml = norm(V{l1.x + l2.x, l1.y + l2.y});
        double c = ml.x * l1.x + ml.y * l1.y;
        if (c < 0.45) c = 0.45;
        const double k = halfW / c;
        sideL.push_back(V{clean[i].x + ml.x * k, clean[i].y + (ml.y * k) / vToU});
        sideR.push_back(V{clean[i].x - ml.x * k, clean[i].y - (ml.y * k) / vToU});
    }
    V dEnd = norm(V{clean[n - 1].x - clean[n - 2].x, (clean[n - 1].y - clean[n - 2].y) * vToU});
    V lEnd = { -dEnd.y, dEnd.x };
    V tipW  = { clean[n - 1].x + dEnd.x * headLenU,  clean[n - 1].y + (dEnd.y * headLenU) / vToU };
    V wingL = { clean[n - 1].x + lEnd.x * headHalfU, clean[n - 1].y + (lEnd.y * headHalfU) / vToU };
    V wingR = { clean[n - 1].x - lEnd.x * headHalfU, clean[n - 1].y - (lEnd.y * headHalfU) / vToU };

    std::vector<V> wpoly;
    for (size_t i = 0; i < sideL.size(); ++i) wpoly.push_back(sideL[i]);
    wpoly.push_back(wingL);
    wpoly.push_back(tipW);
    wpoly.push_back(wingR);
    for (size_t i = sideR.size(); i-- > 0;) wpoly.push_back(sideR[i]);

    for (size_t i = 0; i < wpoly.size(); ++i)
        out.push_back(proj3d(wpoly[i].x, wpoly[i].y, cx, yTop, yBot));
    return out;
}
// Draw a 3D extruded floating polygon: underside + front/side 3D thickness walls in bevelCol, top face in topCol!
void drawExtrudedPoly3d(const std::vector<V>& top, double dxWall, double dzWall, uint8_t bevelCol, uint8_t topCol) {
    if (top.size() < 3) return;
    colour(g_inst, bevelCol);
    // 1. Underside shadow face
    std::vector<Pt> botPts;
    for (size_t i = 0; i < top.size(); ++i)
        botPts.push_back(P(top[i].x + dxWall, top[i].y + dzWall));
    polyline(botPts, 3);

    // 2. Visible 3D vertical side-skirt walls along every front/downward/right-facing edge of the clockwise screen polygon
    for (size_t i = 0; i < top.size(); ++i) {
        const V& a = top[i];
        const V& b = top[(i + 1) % top.size()];
        const double ex = b.x - a.x, ey = b.y - a.y;
        // Outward normal of clockwise screen polygon is (ey, -ex); check dot with extrusion vector (dxWall, dzWall)
        if (ey * dxWall - ex * dzWall > 1.5) {
            std::vector<Pt> wall;
            wall.push_back(P(a.x, a.y));
            wall.push_back(P(b.x, b.y));
            wall.push_back(P(b.x + dxWall, b.y + dzWall));
            wall.push_back(P(a.x + dxWall, a.y + dzWall));
            polyline(wall, 3);
        }
    }

    // 3. Crisp floating top surface
    colour(g_inst, topCol);
    std::vector<Pt> topPts;
    for (size_t i = 0; i < top.size(); ++i)
        topPts.push_back(P(top[i].x, top[i].y));
    polyline(topPts, 3);
}
// Draw 3D perspective converging road edges + optional intersecting cross-street on the ground plane
void drawPerspectiveRoad3d(double cx, double yTop, double yBot, bool showCross, double vCross, uint8_t roadCol) {
    colour(g_inst, roadCol);
    // Left and right road lane boundary stripes converging toward the horizon vanishing point
    drawWorldQuad3d(-19.5, -16.2, 0.02, -19.5, -16.2, 0.96, cx, yTop, yBot);
    drawWorldQuad3d( 16.2,  19.5, 0.02,  16.2,  19.5, 0.96, cx, yTop, yBot);
    if (showCross) {
        // Foreshortened 3D cross-street band at the intersection depth
        drawWorldQuad3d(-50.0, -19.5, vCross - 0.055, -50.0, -19.5, vCross + 0.055, cx, yTop, yBot);
        drawWorldQuad3d( 19.5,  50.0, vCross - 0.055,  19.5,  50.0, vCross + 0.055, cx, yTop, yBot);
    }
}
// True 3D perspective maneuver arrow & road scene (tilted ~60-deg road plane + 4 px extruded 3D thickness slab!)
void drawModernHudManeuver(int type, bool hasAngle, long long angle, const std::string& exits,
                           double cx, double yTop, double yBot, const hudvec::Theme& th) {
    RawCoords raw;
    const double dxW = 1.1, dzW = 4.0; // 4 px vertical 3D slab thickness!

    // 1. 3D Perspective Oval Roundabout lying flat on the tilted road plane (32..35, 43..46; 29 is MERGE_SIDE_UNSPECIFIED!)
    if ((type >= 32 && type <= 35) || (type >= 43 && type <= 46)) {
        double exitDeg = hasAngle ? 180.0 - (double)angle : 90.0;
        if (type == 32 || type == 33 || type == 43 || type == 44)
            exitDeg = hasAngle ? (double)angle - 180.0 : -90.0;
        const double vc = 0.50, rInW = 13.5, rOutW = 21.5;

        // Dimmed 3D perspective side-exit road stubs on the ground plane
        if (!exits.empty()) {
            colour(g_inst, th.crossRoad);
            for (size_t i = 0; i < exits.size();) {
                const double d = (180.0 - atof(exits.c_str() + i)) * kPi / 180.0;
                const double su = sin(d), cv = cos(d);
                V p0 = proj3d(su * (rOutW + 0.5), vc + cv * 0.24, cx, yTop, yBot);
                V p1 = proj3d(su * (rOutW + 14.0), vc + cv * 0.40, cx, yTop, yBot);
                std::vector<V> s2; s2.push_back(p0); s2.push_back(p1);
                strokeRibbon(s2, 2.2);
                const size_t e = exits.find(',', i);
                if (e == std::string::npos) break;
                i = e + 1;
            }
        }

        // Draw 3D foreshortened oval ring in two passes (extruded underside wall + bright top ring)
        for (int pass = 0; pass < 2; ++pass) {
            const double ox = pass == 0 ? dxW : 0.0, oy = pass == 0 ? dzW : 0.0;
            colour(g_inst, pass == 0 ? th.arrowBevel : th.arrowMain);
            for (int half = 0; half < 2; ++half) {
                std::vector<Pt> poly;
                for (int i = 0; i <= 9; ++i) {
                    const double a = (half * 9 + i) * (kPi / 9.0);
                    V p = proj3d(sin(a) * rOutW, vc + cos(a) * 0.27, cx, yTop, yBot);
                    poly.push_back(P(p.x + ox, p.y + oy));
                }
                for (int i = 9; i >= 0; --i) {
                    const double a = (half * 9 + i) * (kPi / 9.0);
                    V p = proj3d(sin(a) * rInW, vc + cos(a) * 0.17, cx, yTop, yBot);
                    poly.push_back(P(p.x + ox, p.y + oy));
                }
                polyline(poly, 3);
            }
        }
        // Perspective entry stem + 3D exit arrow
        std::vector<V> stemW;
        stemW.push_back(V{0.0, 0.0});
        stemW.push_back(V{0.0, vc - 0.22});
        std::vector<V> stemTop = buildArrowPoly3d(stemW, 5.2, 0.01, 5.2, cx, yTop, yBot);
        drawExtrudedPoly3d(stemTop, dxW, dzW, th.arrowBevel, th.arrowMain);

        const double er = exitDeg * kPi / 180.0;
        std::vector<V> exW;
        exW.push_back(V{sin(er) * (rOutW - 1.0), vc + cos(er) * 0.24});
        exW.push_back(V{sin(er) * (rOutW + 14.0), vc + cos(er) * 0.42});
        std::vector<V> exTop = buildArrowPoly3d(exW, 5.4, 15.0, 13.5, cx, yTop, yBot);
        drawExtrudedPoly3d(exTop, dxW, dzW, th.arrowBevel, th.arrowMain);
        return;
    }

    // 2. Destination flag (3D road corridor + extruded 3D flag)
    if (type >= 39 && type <= 42) {
        drawPerspectiveRoad3d(cx, yTop, yBot, false, 0.5, th.crossRoad);
        for (int pass = 0; pass < 2; ++pass) {
            const double ox = pass == 0 ? dxW : 0.0, oy = pass == 0 ? dzW : 0.0;
            colour(g_inst, pass == 0 ? th.arrowBevel : th.arrowMain);
            drawModernRect(cx - 10.0 + ox, yTop + 6.0 + oy, cx - 5.5 + ox, yBot - 4.0 + oy);
            std::vector<Pt> flag;
            flag.push_back(P(cx - 5.5 + ox, yTop + 6.0 + oy));
            flag.push_back(P(cx + 23.0 + ox, yTop + 16.5 + oy));
            flag.push_back(P(cx - 5.5 + ox, yTop + 27.0 + oy));
            polyline(flag, 3);
        }
        return;
    }

    // 3. 3D Perspective U-turn lying on the road plane
    if (type == 11 || type == 12) {
        const double s = (type == 11) ? -1.0 : 1.0;
        drawPerspectiveRoad3d(cx, yTop, yBot, false, 0.5, th.crossRoad);
        std::vector<V> wpath;
        const double rU = 17.5, vArch = 0.58;
        wpath.push_back(V{-s * rU, 0.0});
        wpath.push_back(V{-s * rU, vArch});
        for (int k = 1; k <= 5; ++k) {
            const double a = k * (kPi / 5.0);
            wpath.push_back(V{-s * cos(a) * rU, vArch + sin(a) * 0.24});
        }
        wpath.push_back(V{s * rU, 0.26});
        std::vector<V> topPoly = buildArrowPoly3d(wpath, 6.2, 16.0, 14.0, cx, yTop, yBot);
        drawExtrudedPoly3d(topPoly, dxW, dzW, th.arrowBevel, th.arrowMain);
        return;
    }

    // 4. 3D Perspective Turn & Straight Arrows floating above the 3D converging road
    double angDeg = 0.0;
    switch (type) {
        case 3: case 5: angDeg = -45.0; break;
        case 4: case 6: angDeg = 45.0; break;
        case 7: angDeg = -90.0; break;
        case 8: angDeg = 90.0; break;
        case 9: angDeg = -135.0; break;
        case 10: angDeg = 135.0; break;
        case 13: case 15: case 17: case 19: case 21: case 23: case 25: case 27: angDeg = -35.0; break;
        case 14: case 16: case 18: case 20: case 22: case 24: case 26: case 28: angDeg = 35.0; break;
        default: angDeg = 0.0; break;
    }

    const bool isCrossTurn = (fabs(angDeg) >= 75.0 && fabs(angDeg) <= 105.0);
    const double vTurn = 0.55;
    drawPerspectiveRoad3d(cx, yTop, yBot, isCrossTurn, vTurn, th.crossRoad);

    std::vector<V> wpath;
    if (fabs(angDeg) < 5.0) {
        // Straight 3D arrow receding toward the horizon (wide near driver, foreshortened 3D head ahead)
        wpath.push_back(V{0.0, 0.0});
        wpath.push_back(V{0.0, 0.62});
        std::vector<V> topPoly = buildArrowPoly3d(wpath, 8.4, 24.0, 22.0, cx, yTop, yBot);
        drawExtrudedPoly3d(topPoly, dxW, dzW, th.arrowBevel, th.arrowMain);
    } else {
        const double s = angDeg >= 0 ? 1.0 : -1.0;
        const double absA = fabs(angDeg);
        const double aRad = absA * kPi / 180.0;
        const double rU = (absA >= 75.0) ? 15.0 : 11.0;
        const double rV = (absA >= 75.0) ? 0.20 : 0.16;
        const double vStartCurve = vTurn - rV;

        wpath.push_back(V{0.0, 0.0});
        wpath.push_back(V{0.0, vStartCurve});
        for (int step = 1; step <= 4; ++step) {
            const double t = (aRad * step) / 4.0;
            const double u = s * rU * (1.0 - cos(t));
            const double v = vStartCurve + sin(t) * rV;
            wpath.push_back(V{u, v});
        }
        V last = wpath.back();
        const double du = sin(angDeg * kPi / 180.0);
        const double dv = cos(angDeg * kPi / 180.0);
        const double armU = (absA >= 75.0) ? 19.0 : 16.0;
        wpath.push_back(V{last.x + du * armU, last.y + dv * 0.22});

        const double headSpan = (absA >= 75.0) ? 21.0 : 19.0;
        std::vector<V> topPoly = buildArrowPoly3d(wpath, 8.4, 22.0, headSpan, cx, yTop, yBot);
        drawExtrudedPoly3d(topPoly, dxW, dzW, th.arrowBevel, th.arrowMain);
    }
}
void drawVectorText(double cx, double cy, double h, const std::string& str);
// Render the complete modern 3D multi-colour HUD frame onto the target vector buffer (0x04 or 0x05).
// When showBigLanes is true (<= 300 m with lane guidance), giant bold lane arrows replace the maneuver arrow!
void renderModernHudScene(unsigned target, bool wantNav, int big, bool hasAngle, long long angle,
                          const std::string& curExits, const std::vector<Lane>& lanes,
                          int speedLimit, int effAlert, const std::string& vecDist,
                          const hudvec::Theme& th, bool showBigLanes = false) {
    clearInst(target);
    g_inst = target; g_item = 0;
    lineWidth(target, 2);

    const bool hasSpeed = speedLimit > 0;
    const bool hasAlert = effAlert > 0;
    const bool hasBadges = hasSpeed || hasAlert;

    if (wantNav) {
        // Navigation (3D arrow or <=300m giant lanes) on the LEFT right next to distance/bar,
        // and dynamically sized speed sign + camera alert stacked on the RIGHT with clean breathing room!
        const bool manyLanes = showBigLanes && lanes.size() >= 4;
        const double arrowCx = hasBadges ? 62.0 : 84.0;

        if (showBigLanes && !lanes.empty()) {
            const double lLeft = 28.0;
            const double lRight = hasBadges ? (manyLanes ? 95.0 : 94.0) : 138.0;
            const double lBot = !vecDist.empty() ? 86.0 : 110.0;
            drawModernHudLanes(lanes, lLeft, lRight, lBot, 16.0, th);
        } else {
            const double yTop = 8.0;
            const double yBot = !vecDist.empty() ? 82.0 : 108.0;
            drawModernHudManeuver(big, hasAngle, angle, curExits, arrowCx, yTop, yBot, th);
        }

        if (hasSpeed && hasAlert) {
            // Both stacked vertically on right column with generous ~18 px breathing gap (x=104..141.5)
            drawModernSpeedSign(123.0, 28.0, 18.5, speedLimit, th);
            drawModernCameraAlert(123.0, 82.0, 18.0, th);
        } else if (hasSpeed) {
            // Single badge: dynamically enlarged (~1.6x, x=99.5..142.5)
            drawModernSpeedSign(121.0, 58.0, 21.5, speedLimit, th);
        } else if (hasAlert) {
            drawModernCameraAlert(121.0, 59.0, 21.0, th);
        }

        if (!vecDist.empty()) {
            colour(target, th.arrowMain);
            drawVectorText(arrowCx, 102.0, 18.5, vecDist);
        }
    } else if (hasBadges) {
        // Cruising without active navigation: full 120x120 canvas -> up to 2x OEM-sized signs!
        if (hasSpeed && hasAlert) {
            drawModernSpeedSign(84.0, 31.0, 23.5, speedLimit, th);
            drawModernCameraAlert(84.0, 88.0, 22.5, th);
        } else if (hasSpeed) {
            drawModernSpeedSign(84.0, 60.0, 27.0, speedLimit, th);
        } else {
            drawModernCameraAlert(84.0, 61.0, 26.0, th);
        }
    }
}
double glyphAdvance(char c) {
    if (c == ' ') return 2.4;
    if (c == '.') return 1.6;
    if (c == 'i') return 1.8;
    if (c == '1') return 2.8;
    if (c == 'm') return 5.2;
    if (c == 't' || c == 'f') return 3.1;
    return 4.1;
}
// Crisp filled-polygon DIN distance + unit text (e.g. "750 m", "2.4 km") centred at (cx, cy) inside the 126x77 HUD canvas.
void drawVectorText(double cx, double cy, double h, const std::string& str) {
    if (str.empty()) return;
    RawCoords raw;
    const double sc = h / 8.0, gap = sc * 1.35;
    const double halfW = std::max(0.80, h * 0.082);
    double total = 0;
    for (size_t k = 0; k < str.size(); ++k) {
        total += glyphAdvance(str[k]) * sc;
        if (k + 1 < str.size() && str[k] != ' ' && str[k + 1] != ' ') total += gap;
    }
    double x0 = cx - total / 2.0;
    for (size_t k = 0; k < str.size(); ++k) {
        const char c = str[k];
        const double adv = glyphAdvance(c) * sc;
        if (c != ' ') {
            const double xShift = (c == '1') ? -0.5 * sc : 0.0;
            drawFilledGlyph(c, x0 + xShift, cy - h / 2.0, sc, halfW);
        }
        x0 += adv + ((k + 1 < str.size() && c != ' ' && str[k + 1] != ' ') ? gap : 0.0);
    }
}
// AA Maneuver TYPE_* -> drawing (big arrow)
void drawManeuver(int type, bool hasAngle, long long angle, const std::string& exits = "") {
    switch (type) {
        case 3: case 5: turnArrow(-45); break;               // keep / slight left
        case 4: case 6: turnArrow(45); break;                // keep / slight right
        case 7: turnArrow(-90); break;                       // turn left
        case 8: turnArrow(90); break;                        // turn right
        case 9: turnArrow(-135); break;                      // sharp left
        case 10: turnArrow(135); break;                      // sharp right
        case 11: uTurn(true); break;
        case 12: uTurn(false); break;
        case 13: case 15: case 17: case 19: case 21: case 23: case 25: case 27: turnArrow(-35); break;   // ramps, fork, merge left
        case 14: case 16: case 18: case 20: case 22: case 24: case 26: case 28: turnArrow(35); break;    // ... right
        case 29: turnArrow(0); break;                          // MERGE_SIDE_UNSPECIFIED (not a roundabout!)
        case 32: case 33: case 34: case 35: case 43: case 44: case 45: case 46: {
            // counter-clockwise (right-hand traffic) roundabouts: exit angle counted counter-clockwise from the entry
            double exitDeg = hasAngle ? 180.0 - (double)angle : 0.0;
            if (type == 32 || type == 33 || type == 43 || type == 44) exitDeg = hasAngle ? (double)angle - 180.0 : 0.0;
            roundabout(exitDeg, exits);
            break;
        }
        case 39: case 40: case 41: case 42: destination(); break;
        default: turnArrow(0); break;                         // straight, depart, name change, unknown
    }
}

struct Nav { int status, type, unit, type2, speedLimit, destUnit; long long angle, dist, etaSec; bool hasAngle; long mtime; std::string distText, road, road2, lanes, exits, etaText, destDist; };
bool readNav(Nav& n) {
    struct stat st;
    if (stat(kNav, &st) != 0) return false;
    FILE* f = fopen(kNav, "r");
    if (!f) return false;
    n = Nav(); n.status = n.type = n.unit = n.speedLimit = n.destUnit = 0; n.type2 = -1; n.angle = 0; n.dist = -1; n.etaSec = -1; n.hasAngle = false; n.mtime = (long)st.st_mtime;
    char line[300];
    while (fgets(line, sizeof(line), f)) {
        size_t l = strlen(line);
        while (l && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = 0;
        if (!strncmp(line, "status=", 7)) n.status = atoi(line + 7);
        else if (!strncmp(line, "type=", 5)) n.type = atoi(line + 5);
        else if (!strncmp(line, "angle=", 6)) n.angle = atoll(line + 6);
        else if (!strncmp(line, "has_angle=", 10)) n.hasAngle = atoi(line + 10) != 0;
        else if (!strncmp(line, "dist_m=", 7)) n.dist = atoll(line + 7);
        else if (!strncmp(line, "dist_text=", 10)) n.distText = line + 10;
        else if (!strncmp(line, "unit=", 5)) n.unit = atoi(line + 5);
        else if (!strncmp(line, "road=", 5)) n.road = line + 5;
        else if (!strncmp(line, "type2=", 6)) n.type2 = atoi(line + 6);
        else if (!strncmp(line, "road2=", 6)) n.road2 = line + 6;
        else if (!strncmp(line, "lanes=", 6)) n.lanes = line + 6;
        else if (!strncmp(line, "exits=", 6)) n.exits = line + 6;
        else if (!strncmp(line, "eta_text=", 9)) n.etaText = line + 9;
        else if (!strncmp(line, "eta_sec=", 8)) n.etaSec = atoll(line + 8);
        else if (!strncmp(line, "dest_dist=", 10)) n.destDist = line + 10;
        else if (!strncmp(line, "dest_unit=", 10)) n.destUnit = atoi(line + 10);
    }
    fclose(f);
    return true;
}
bool aaRunning() {
    FILE* f = fopen(kAaState, "r");
    if (!f) return false;
    char buf[160]; size_t n = fread(buf, 1, sizeof(buf) - 1, f); fclose(f); buf[n] = 0;
    return strstr(buf, "state=running") != 0;
}
std::string unitText(int u) {
    switch (u) { case 1: return "m"; case 2: case 3: return "km"; case 4: case 5: return "mi"; case 6: return "ft"; case 7: return "yd"; default: return ""; }
}
// Read HUD top-line display mode from /var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-top-mode:
// 0 = Street name (default), 1 = ETA (min + arrival clock), 2 = ETA + remaining distance, 3 = Off
int readHudTopMode() {
    if (access(kHudStreetOff, F_OK) == 0) return 3;
    FILE* f = fopen(kHudTopModeFile, "r");
    if (!f) return 0;
    char buf[32] = {0};
    if (!fgets(buf, sizeof(buf), f)) buf[0] = 0;
    fclose(f);
    if (!strncmp(buf, "eta-dist", 8)) return 2;
    if (!strncmp(buf, "eta", 3)) return 1;
    if (!strncmp(buf, "off", 3)) return 3;
    return 0;
}
std::string formatEtaMin(long long sec) {
    if (sec < 0) return "";
    if (sec < 60) return "<1 min";
    const long long mins = (sec + 30) / 60;
    char b[24];
    if (mins >= 60) snprintf(b, sizeof(b), "%lldh %lldm", mins / 60, mins % 60);
    else snprintf(b, sizeof(b), "%lld min", mins);
    return b;
}
std::string formatHudTopLine(const Nav& n, int mode) {
    if (mode == 3) return "";
    if (mode == 1 || mode == 2) {
        const std::string minStr = formatEtaMin(n.etaSec);
        if (mode == 1) {
            if (!minStr.empty() && !n.etaText.empty()) return minStr + "  " + n.etaText;
            if (!minStr.empty()) return minStr;
            if (!n.etaText.empty()) return n.etaText;
        } else {
            std::string dd = n.destDist;
            for (size_t i = 0; i < dd.size(); ++i) if (dd[i] == ',') dd[i] = '.';
            const std::string du = unitText(n.destUnit);
            const std::string distStr = (!dd.empty() && !du.empty()) ? (dd + " " + du) : dd;
            if (!minStr.empty() && !distStr.empty()) return minStr + "  " + distStr;
            if (!minStr.empty()) return minStr;
            if (!distStr.empty()) return distStr;
            if (!n.etaText.empty()) return n.etaText;
        }
    }
    return "";
}
struct SpeedInfo { int limit, alert; bool overspeed; };
SpeedInfo readSpeedInfo() {
    SpeedInfo s = { 0, 0, false };
    if (access(kHudSpeedOff, F_OK) == 0) return s;
    struct stat st;
    if (stat(kSpeedFile, &st) != 0 || time(0) - (long)st.st_mtime > 12) return s;
    FILE* f = fopen(kSpeedFile, "r");
    if (!f) return s;
    char line[128];
    while (fgets(line, sizeof(line), f)) {
        if (!strncmp(line, "limit=", 6)) s.limit = atoi(line + 6);
        else if (!strncmp(line, "alert=", 6)) s.alert = atoi(line + 6);
    }
    fclose(f);
    if (s.limit < 5 || s.limit > 160) s.limit = 0;
    s.overspeed = false;   // user preference: only warn for cameras / police / hazards, never for overspeeding
    return s;
}

// ---- road shields as bitmaps ------------------------------------------------------------------------------------------
// ImageAddBitmap C05 into the RoadIcon areas 0x18/0x19 = the whole top line, 305 x 44 (ImageGetSize result [inst]
// [01][w u16][h u16]; car 2026-11-08: a 49 x 44 picture came out as a striped band; the size must match exactly). Format NBT_RLE32 ("Bosch", file type 1),
// from the guidance viewer's CGVRLE32Compressor (NavigationGuidanceViewer_NV 0x80f0972): packets
//   [0x80 | n][A R G B]          n (2..127) times this pixel
//   [n][n x (A R G B)]           n (1..127) single pixels
// row after row without breaks, the stream zero-padded to a multiple of 8 bytes (always at least 1 byte of padding).
const int kIconW = 305, kIconH = 44;
const uint32_t kClear = 0x00000000, kBlue = 0xFF00579C, kYellow = 0xFFFFC000, kWhite = 0xFFFFFFFF, kBlack = 0xFF000000;
// byte order on the wire A B G R (car 2026-11-08: A R G B turned the blue shield brown)
void putArgb(std::vector<uint8_t>& o, uint32_t c) { o.push_back(c >> 24); o.push_back(c); o.push_back(c >> 8); o.push_back(c >> 16); }
void flushLit(std::vector<uint8_t>& o, std::vector<uint32_t>& lit) {
    if (lit.empty()) return;
    o.push_back((uint8_t)lit.size());
    for (size_t i = 0; i < lit.size(); ++i) putArgb(o, lit[i]);
    lit.clear();
}
std::vector<uint8_t> rle32(const std::vector<uint32_t>& px) {
    std::vector<uint8_t> o;
    std::vector<uint32_t> lit;
    size_t i = 0;
    while (i < px.size()) {
        size_t n = 1;
        while (i + n < px.size() && px[i + n] == px[i] && n < 127) ++n;
        if (n >= 2) { flushLit(o, lit); o.push_back((uint8_t)(0x80 | n)); putArgb(o, px[i]); }
        else { lit.push_back(px[i]); if (lit.size() == 127) flushLit(o, lit); }
        i += n;
    }
    flushLit(o, lit);
    const size_t pad = 8 - o.size() % 8;
    o.insert(o.end(), pad, 0);
    return o;
}
// ---- smooth drawing for the top-line picture (user 2026-11-10: the 5x7 pixel digits looked coarse) -------------------
// Everything is anti-aliased by coverage = distance to the shape edge. Edge pixels are blended over black and kept
// opaque (the cluster background behind the top line is black; partial alpha is not proven on the cluster).
uint32_t mixArgb(uint32_t a, uint32_t b, double t) {             // t = 0 -> a, 1 -> b
    if (t <= 0) return a; if (t >= 1) return b;
    uint32_t r = 0xFF000000;
    for (int sh = 0; sh < 24; sh += 8) {
        const double ca = (a >> sh) & 0xff, cb = (b >> sh) & 0xff;
        r |= (uint32_t)(ca + (cb - ca) * t + 0.5) << sh;
    }
    return r;
}
void blendPx(std::vector<uint32_t>& px, int x, int y, uint32_t c, double cover) {
    if (x < 0 || x >= kIconW || y < 0 || y >= kIconH || cover <= 0) return;
    uint32_t& d = px[y * kIconW + x];
    const uint32_t under = (d >> 24) ? d : 0xFF000000;              // transparent counts as the black background
    d = mixArgb(under, c, cover > 1 ? 1 : cover);
}
double lineDist(double px, double py, double ax, double ay, double bx, double by) {
    const double dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
    double t = l2 > 0 ? ((px - ax) * dx + (py - ay) * dy) / l2 : 0; if (t < 0) t = 0; if (t > 1) t = 1;
    const double qx = ax + t * dx - px, qy = ay + t * dy - py;
    return sqrt(qx * qx + qy * qy);
}
// stroke digits & distance-unit letters in a 4 x 8 box (polylines, -1 separates strokes), modelled on DIN figures
const double* strokes(char c, int& n) {
    static const double d0[] = { 3,0, 1,0, 0,1.2, 0,6.8, 1,8, 3,8, -1,-1, 3,0, 4,1.2, 4,6.8, 3,8 };
    static const double d1[] = { 0.8,1.8, 2.6,0, 2.6,8 };
    static const double d2[] = { 0,1.6, 1,0, 3,0, 4,1.2, 4,2.9, 0,8, 4.2,8 };
    static const double d3[] = { 0,1.2, 1,0, 3,0, 4,1.1, 4,2.9, 3,3.9, 1.6,3.9, -1,-1, 3,3.9, 4,5, 4,6.9, 3,8, 1,8, 0,6.8 };
    static const double d4[] = { 3.2,0, 0,5.6, 4.3,5.6, -1,-1, 3.2,0, 3.2,8 };
    static const double d5[] = { 4,0, 0.6,0, 0.2,3.7, 1.4,3.3, 3,3.3, 4,4.4, 4,6.9, 3,8, 1,8, 0,6.9 };
    static const double d6[] = { 3.6,0.2, 2.6,0, 1.4,0, 0,1.8, 0,6.8, 1,8, 3,8, 4,6.8, 4,5, 3,3.9, 0.4,3.9 };
    static const double d7[] = { 0,0, 4.1,0, 1.4,8 };
    static const double d8[] = { 3,0, 1,0, 0,1.1, 0,2.9, 1,3.9, 3,3.9, -1,-1, 3,0, 4,1.1, 4,2.9, 3,3.9, 4,5, 4,6.9, 3,8, 1,8, 0,6.9, 0,5, 1,3.9 };
    static const double d9[] = { 0.4,7.8, 1.4,8, 2.6,8, 4,6.2, 4,1.2, 3,0, 1,0, 0,1.2, 0,3, 1,4.1, 3.6,4.1 };
    static const double dDot[] = { 0.3,7.0, 1.2,7.0, 1.2,8.0, 0.3,8.0, 0.3,7.0 };
    static const double dM[] = { 0,8, 0,2.6, 0.6,2.2, 2.0,2.2, 2.6,2.8, 2.6,8, -1,-1, 2.6,2.8, 3.2,2.2, 4.6,2.2, 5.2,2.8, 5.2,8 };
    static const double dK[] = { 0.3,0, 0.3,8, -1,-1, 3.7,2.4, 0.7,5.3, 3.9,8 };
    static const double dI[] = { 0.9,2.6, 0.9,8, -1,-1, 0.9,0.4, 0.9,1.3 };
    static const double dF[] = { 3.0,0.2, 2.0,0, 1.3,0.7, 1.3,8, -1,-1, 0.2,3.1, 2.8,3.1 };
    static const double dT[] = { 1.4,0.8, 1.4,7.3, 2.1,8, 2.9,8, -1,-1, 0.3,3.0, 2.7,3.0 };
    static const double dY[] = { 0.2,2.4, 2.0,5.8, -1,-1, 3.8,2.4, 1.0,8 };
    static const double dD[] = { 3.8,0, 3.8,8, -1,-1, 3.6,3.0, 1.2,3.0, 0.2,4.2, 0.2,6.8, 1.2,8, 3.6,8 };
    static const double* t[10] = { d0, d1, d2, d3, d4, d5, d6, d7, d8, d9 };
    static const int s[10] = { sizeof(d0), sizeof(d1), sizeof(d2), sizeof(d3), sizeof(d4), sizeof(d5), sizeof(d6), sizeof(d7),
                               sizeof(d8), sizeof(d9) };
    if (c >= '0' && c <= '9') { n = s[c - '0'] / (int)sizeof(double) / 2; return t[c - '0']; }
    switch (c) {
        case '.': n = sizeof(dDot) / (int)sizeof(double) / 2; return dDot;
        case 'm': case 'M': n = sizeof(dM) / (int)sizeof(double) / 2; return dM;
        case 'k': case 'K': n = sizeof(dK) / (int)sizeof(double) / 2; return dK;
        case 'i': case 'I': n = sizeof(dI) / (int)sizeof(double) / 2; return dI;
        case 'f': case 'F': n = sizeof(dF) / (int)sizeof(double) / 2; return dF;
        case 't': case 'T': n = sizeof(dT) / (int)sizeof(double) / 2; return dT;
        case 'y': case 'Y': n = sizeof(dY) / (int)sizeof(double) / 2; return dY;
        case 'd': case 'D': n = sizeof(dD) / (int)sizeof(double) / 2; return dD;
        default: n = 0; return 0;
    }
}
// a number centred at (cx, cy), digit height h px, stroke width sw px
void drawNumber(std::vector<uint32_t>& px, const std::string& num, double cx, double cy, double h, double sw, uint32_t ink) {
    const double sc = h / 8.0, dw = 4 * sc, gap = sc * 1.6;
    const double total = num.size() * dw + (num.size() > 1 ? (num.size() - 1) * gap : 0);
    double x0 = cx - total / 2;
    for (size_t k = 0; k < num.size(); ++k, x0 += dw + gap) {
        int n = 0; const double* p = strokes(num[k], n);
        if (!p) continue;
        const int bx0 = (int)floor(x0 - sw), bx1 = (int)ceil(x0 + dw + sw), by0 = (int)floor(cy - h / 2 - sw), by1 = (int)ceil(cy + h / 2 + sw);
        for (int y = by0; y <= by1; ++y)
            for (int x = bx0; x <= bx1; ++x) {
                double best = 1e9;
                for (int i = 0; i + 1 < n; ++i) {
                    if (p[2 * i] < 0 || p[2 * i + 2] < 0) continue;
                    const double dd = lineDist(x + 0.5, y + 0.5, x0 + p[2 * i] * sc, cy - h / 2 + p[2 * i + 1] * sc,
                                               x0 + p[2 * i + 2] * sc, cy - h / 2 + p[2 * i + 3] * sc);
                    if (dd < best) best = dd;
                }
                blendPx(px, x, y, ink, sw / 2 + 0.5 - best);
            }
    }
}
// signed distance to a rounded rectangle (negative inside)
double roundRectDist(double x, double y, double x0, double y0, double x1, double y1, double r) {
    const double cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, hx = (x1 - x0) / 2 - r, hy = (y1 - y0) / 2 - r;
    const double qx = fabs(x - cx) - hx, qy = fabs(y - cy) - hy;
    const double ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
    return sqrt(ox * ox + oy * oy) + (qx > qy ? (qx < 0 ? qx : 0) : (qy < 0 ? qy : 0)) - r;
}
// autobahn: white number on blue with a white rim; bundesstraße: black number on yellow with a black rim
std::vector<uint32_t> shield(bool autobahn, const std::string& number) {
    std::vector<uint32_t> px(kIconW * kIconH, kClear);
    const double x0 = 1.5, x1 = 53.5, y0 = 5.5, y1 = 38.5, r = 6;  // 52 x 33 sign at the left end of the line
    const uint32_t fill = autobahn ? kBlue : kYellow, ink = autobahn ? kWhite : kBlack;
    for (int y = 0; y < kIconH; ++y)
        for (int x = 0; x < 60; ++x) {
            const double d = roundRectDist(x + 0.5, y + 0.5, x0, y0, x1, y1, r);
            if (d > 0.5) continue;
            blendPx(px, x, y, ink, 0.5 - d);                         // outer edge of the rim
            const double di = roundRectDist(x + 0.5, y + 0.5, x0 + 2.2, y0 + 2.2, x1 - 2.2, y1 - 2.2, r - 2.2);
            if (di < 0.5) blendPx(px, x, y, fill, 0.5 - di);         // inside the rim
        }
    const double h = number.size() > 2 ? 17 : 19;
    drawNumber(px, number, (x0 + x1) / 2, (y0 + y1) / 2, h, number.size() > 2 ? 2.6 : 3.0, ink);
    return px;
}
// speed limit sign (red ring, white disc, black number) into an existing top-line picture, centre x = cx
const uint32_t kRed = 0xFFE01010;
void speedSign(std::vector<uint32_t>& px, int cx, int limit) {
    const double cy = 22, ro = 20.5, ri = 15.2;
    for (int y = 0; y < kIconH; ++y)
        for (int x = cx - 22; x <= cx + 22; ++x) {
            const double d = sqrt((x + 0.5 - cx) * (x + 0.5 - cx) + (y + 0.5 - cy) * (y + 0.5 - cy));
            if (d > ro + 0.5) continue;
            blendPx(px, x, y, kRed, ro + 0.5 - d);
            if (d < ri + 0.5) blendPx(px, x, y, kWhite, ri + 0.5 - d);
        }
    char num[8]; snprintf(num, sizeof(num), "%d", limit);
    drawNumber(px, num, cx, cy, strlen(num) > 2 ? 13 : 15, strlen(num) > 2 ? 2.4 : 2.8, kBlack);
}
// the whole top-line picture: road shield at the left, speed limit sign next to it, optional alert triangle
void alertBitmap(std::vector<uint32_t>& px, int cx) {
    const double cy = 23, r = 17;
    const double ax = cx, ay = cy - r, bx = cx + r * 0.98, by = cy + r * 0.78, dx = cx - r * 0.98, dy = cy + r * 0.78;
    for (int y = 2; y < kIconH - 2; ++y)
        for (int x = cx - 20; x <= cx + 20; ++x) {
            const double px0 = x + 0.5, py0 = y + 0.5;
            const double c1 = (bx - ax) * (py0 - ay) - (by - ay) * (px0 - ax);
            const double c2 = (dx - bx) * (py0 - by) - (dy - by) * (px0 - bx);
            const double c3 = (ax - dx) * (py0 - dy) - (ay - dy) * (px0 - dx);
            if (c1 >= 0 && c2 >= 0 && c3 >= 0) {
                const double d1 = lineDist(px0, py0, ax, ay, bx, by);
                const double d2 = lineDist(px0, py0, bx, by, dx, dy);
                const double d3 = lineDist(px0, py0, dx, dy, ax, ay);
                const double dm = std::min(d1, std::min(d2, d3));
                blendPx(px, x, y, dm < 3.0 ? kRed : kYellow, 1.0);
            }
        }
    for (int y = (int)(cy - 7); y <= (int)(cy + 4); ++y)
        for (int x = cx - 1; x <= cx + 1; ++x) blendPx(px, x, y, kBlack, 1.0);
    for (int y = (int)(cy + 8); y <= (int)(cy + 10); ++y)
        for (int x = cx - 1; x <= cx + 1; ++x) blendPx(px, x, y, kBlack, 1.0);
}
std::vector<uint32_t> topLine(const std::string& sh, int limit, bool alert = false) {
    std::vector<uint32_t> px = sh.empty() ? std::vector<uint32_t>(kIconW * kIconH, kClear) : shield(sh[0] == 'A', sh.substr(1));
    int nextX = sh.empty() ? 23 : 80;
    if (limit > 0) { speedSign(px, nextX, limit); nextX += 46; }
    if (alert) alertBitmap(px, nextX);
    return px;
}// ImageAddBitmap, layout found on the car 2026-11-08 (ResultAck [inst][bitmapId][p5]; a wrong 4th byte = ErrorAck 06 04):
//   [inst u16][x u16][y u16][file type 1][1][0][bitmap id][RLE32 data]   on transmission type 0 (tx 4 gets no answer)
uint8_t g_bmpId = 0;
void addBitmap(unsigned inst, const std::vector<uint8_t>& rle) {
    std::vector<uint8_t> b; put16(b, inst); put16(b, 0); put16(b, 0);
    g_bmpId = (uint8_t)(g_bmpId % 200 + 1);
    b.push_back(1); b.push_back(1); b.push_back(0); b.push_back(g_bmpId);
    b.insert(b.end(), rle.begin(), rle.end());
    send(0xC05, b, 1);                                // tx 1 = asynchronous channel: tx 0 fails above ~6 KB (ErrorAck 0C)
}
// "A 66", "A66 Frankfurt", "Richtung B 40" -> "A66" / "B40"; "" if the road carries no motorway/federal road number
std::string roadShield(const std::string& s) {
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != 'A' && s[i] != 'B') continue;
        if (i > 0 && (isalnum((unsigned char)s[i - 1]) || (unsigned char)s[i - 1] >= 0x80)) continue;
        size_t j = i + 1;
        if (j < s.size() && s[j] == ' ') ++j;
        size_t k = j;
        while (k < s.size() && k - j < 4 && isdigit((unsigned char)s[k])) ++k;
        if (k == j || k - j > 3) continue;
        if (k < s.size() && (isalnum((unsigned char)s[k]) || (unsigned char)s[k] >= 0x80)) continue;
        return std::string(1, s[i]) + s.substr(j, k - j);
    }
    return "";
}
// "A 66 Frankfurt" -> "Frankfurt" when the shield shows the number
std::string withoutShield(const std::string& road, const std::string& sh) {
    std::string spaced = sh.substr(0, 1) + " " + sh.substr(1);
    std::string r = road; size_t p = r.find(spaced); size_t l = spaced.size();
    if (p == std::string::npos) { p = r.find(sh); l = sh.size(); }
    if (p == std::string::npos) return road;
    r.erase(p, l);
    while (!r.empty() && (r[0] == ' ' || r[0] == '-' || r[0] == ',' || r[0] == '/')) r.erase(0, 1);
    while (!r.empty() && (r[r.size() - 1] == ' ' || r[r.size() - 1] == '-')) r.erase(r.size() - 1);
    return r;
}
std::string trimPart(std::string s) {
    while (!s.empty() && (s[0] == ' ' || s[0] == '\t' || s[0] == '(' || s[0] == ')' || s[0] == '-')) s.erase(0, 1);
    while (!s.empty() && (s[s.size() - 1] == ' ' || s[s.size() - 1] == '\t' || s[s.size() - 1] == '(' || s[s.size() - 1] == ')' || s[s.size() - 1] == '-'))
        s.erase(s.size() - 1);
    return s;
}
bool startsI(const std::string& s, const char* pre) {
    size_t i = 0;
    for (; pre[i]; ++i) {
        if (i >= s.size() || tolower((unsigned char)s[i]) != tolower((unsigned char)pre[i])) return false;
    }
    return true;
}
// True when a segment is just a road/route number (e.g. "45", "E263", "Road 45", "Tee 15", "Route 2", "A 66")
bool isRouteNumberOnly(const std::string& raw) {
    std::string s = trimPart(raw);
    if (s.empty()) return true;
    bool hasDigit = false;
    for (size_t i = 0; i < s.size(); ++i) if (isdigit((unsigned char)s[i])) hasDigit = true;
    if (!hasDigit) return false;
    static const char* const prefixes[] = { "road ", "route ", "tee ", "maantee ", "mnt ", "highway ", "hwy ", "nr ", "strada ", "droga " };
    for (size_t p = 0; p < sizeof(prefixes) / sizeof(prefixes[0]); ++p) {
        if (startsI(s, prefixes[p])) { s = trimPart(s.substr(strlen(prefixes[p]))); break; }
    }
    size_t i = 0;
    if (s.size() >= 2 && isalpha((unsigned char)s[0])) {
        if (isdigit((unsigned char)s[1]) || s[1] == ' ' || s[1] == '-') i = 1;
        else if (s.size() >= 3 && isalpha((unsigned char)s[1]) && (isdigit((unsigned char)s[2]) || s[2] == ' ' || s[2] == '-')) i = 2;
    }
    while (i < s.size() && (s[i] == ' ' || s[i] == '-')) ++i;
    if (i >= s.size() || !isdigit((unsigned char)s[i])) return false;
    while (i < s.size() && (isdigit((unsigned char)s[i]) || s[i] == '-')) ++i;
    if (i < s.size() && isalpha((unsigned char)s[i]) && i + 1 == s.size()) ++i;
    return i == s.size();
}
// Prefer an actual street name over "Road 45" / "Tee 45" / "E263" when Google Maps sends both (e.g. "Road 45 / Pärnu mnt");
// keep "Road 45" when no street name exists.
std::string preferStreetName(const std::string& road) {
    std::vector<std::string> parts;
    size_t start = 0;
    for (size_t i = 0; i < road.size(); ++i) {
        bool sep = (road[i] == '/' || road[i] == ';' || road[i] == '(' || road[i] == ')');
        size_t slen = 1;
        if (!sep && i + 3 <= road.size() && road[i] == ' ' && road[i + 1] == '-' && road[i + 2] == ' ') { sep = true; slen = 3; }
        if (sep) {
            std::string p = trimPart(road.substr(start, i - start));
            if (!p.empty()) parts.push_back(p);
            start = i + slen;
            if (slen > 1) i += slen - 1;
        }
    }
    std::string tail = trimPart(road.substr(start));
    if (!tail.empty()) parts.push_back(tail);
    for (size_t i = 0; i < parts.size(); ++i) {
        if (!isRouteNumberOnly(parts[i])) return parts[i];
    }
    return parts.empty() ? road : parts[0];
}
std::vector<unsigned> fitHudStreet(std::vector<unsigned> s, int maxCols = 22) {
    if (ctext::width(s, s.size()) <= maxCols) return s;
    if (ctext::find(s, "Richtung ") == 0) s.erase(s.begin(), s.begin() + 9);
    if (ctext::width(s, s.size()) <= maxCols) return s;
    size_t cut = std::string::npos;
    for (size_t i = 0; i < s.size() && ctext::width(s, i) <= maxCols; ++i)
        if (s[i] == ' ') cut = i;
    if (cut == std::string::npos || ctext::width(s, cut) < 8)
        for (cut = 0; cut < s.size() && ctext::width(s, cut + 1) <= maxCols - 1; ++cut) {}
    s.resize(cut);
    while (!s.empty() && (s[s.size() - 1] == ' ' || s[s.size() - 1] == '-')) s.erase(s.end() - 1);
    return s;
}
// probe variants for the C05 parameter layout (the controller's records: u16 u16 u16 u8 u8 u8 u8 Stream)
void bmpProbe(int variant, unsigned inst, bool autobahn, const std::string& number, uint8_t id) {
    std::vector<uint8_t> rle = rle32(shield(autobahn, number));
    printf("[bmp] variant %d inst %02X %s %s: %u bytes RLE\n", variant, inst, autobahn ? "A" : "B", number.c_str(), (unsigned)rle.size());
    if (variant == 0) {                                 // ImageGetSize: u16 inst, u8 file type
        std::vector<uint8_t> b; put16(b, inst); b.push_back(1); send(0xC04, b); return;
    }
    std::vector<uint8_t> b; put16(b, inst);
    switch (variant) {
        case 1: case 2: put16(b, 0); put16(b, 0); b.push_back(id); b.push_back(1); b.push_back(kIconW); b.push_back(kIconH); break;
        case 3: case 4: put16(b, kIconW); put16(b, kIconH); b.push_back(id); b.push_back(1); b.push_back(0); b.push_back(0); break;
        case 5: case 6: put16(b, 0); put16(b, 0); b.push_back(id); b.push_back(1); b.push_back(kIconW); b.push_back(kIconH);
                put16(b, (int)rle.size()); break;
        // car 2026-11-08: variant 2 -> ErrorAck 06 (parameter out of range) 04 (4th parameter); tx 4 gets no answer
        case 8: put16(b, 0); put16(b, 0); b.push_back(1); b.push_back(id); b.push_back(kIconW); b.push_back(kIconH); break;
        case 10: put16(b, 0); put16(b, 0); b.push_back(1); b.push_back(1); b.push_back(kIconW); b.push_back(kIconH); break;
        case 12: put16(b, 0); put16(b, 0); b.push_back(0); b.push_back(1); b.push_back(kIconW); b.push_back(kIconH); break;
        case 14: put16(b, kIconW); put16(b, kIconH); b.push_back(1); b.push_back(1); b.push_back(0); b.push_back(0); break;
    }
    b.insert(b.end(), rle.begin(), rle.end());
    visible(kArea, true); visible(inst, true);
    send(0xC05, b, variant % 2 ? 4 : 0);                // odd: control channel (tx 4), even: tx 0 like the NBT's results
}
// ---- bitmap throughput benchmark (2026-11-09: could a map picture reach the cluster fast enough?) --------------------
// map-like test picture on a transparent background: detail 0 = route line + position mark, 1 = + six roads,
// 2 = + two filled areas; shift moves everything (a new frame)
double segDist(double px, double py, double ax, double ay, double bx, double by) {
    const double dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
    double t = l2 > 0 ? ((px - ax) * dx + (py - ay) * dy) / l2 : 0; if (t < 0) t = 0; if (t > 1) t = 1;
    const double qx = ax + t * dx - px, qy = ay + t * dy - py;
    return sqrt(qx * qx + qy * qy);
}
std::vector<uint32_t> mapPicture(int w, int h, int detail, int shift) {
    std::vector<uint32_t> px(w * h, kClear);
    const uint32_t road = 0xFFB0B0B0, route = 0xFF2A7FFF, park = 0xFF2E6B3A, water = 0xFF1E4F8F;
    const double s = shift;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint32_t c = kClear;
            if (detail >= 2) {
                if ((x - 40 - s) * (x - 40 - s) + (y - 35) * (y - 35) < 28 * 28) c = park;
                if (x > w - 60 + s && y > h - 45) c = water;
            }
            if (detail >= 1) {
                static const double r[6][4] = { { 0, 30, 1, 60 }, { 0, 110, 1, 95 }, { 0.2, 0, 0.3, 1 }, { 0.75, 0, 0.6, 1 }, { 0, 150, 0.9, 0 }, { 0.5, 0, 1, 120 } };
                for (int i = 0; i < 6; ++i) {
                    const double ax = r[i][0] <= 1 ? r[i][0] * w : r[i][0], ay = r[i][1] <= 1 ? r[i][1] * h : r[i][1];
                    const double bx = r[i][2] <= 1 ? r[i][2] * w : r[i][2], by = r[i][3] <= 1 ? r[i][3] * h : r[i][3];
                    if (segDist(x, y, ax + s, ay, bx + s, by) < 1.5) c = road;
                }
            }
            if (segDist(x, y, w * 0.5 + s, h - 1, w * 0.5 + s, h * 0.55) < 3 || segDist(x, y, w * 0.5 + s, h * 0.55, w * 0.8 + s, h * 0.15) < 3) c = route;
            if (segDist(x, y, w * 0.5 + s, h - 14, w * 0.5 + s, h - 14) < 6) c = kWhite;
            px[y * w + x] = c;
        }
    return px;
}
// coarse vertical bars over the whole picture: a picture with many runs (size test)
std::vector<uint32_t> barsPicture(int w, int h, int period) {
    std::vector<uint32_t> px(w * h, kClear);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) if ((x / period) % 2) px[y * w + x] = (y / 8) % 2 ? kYellow : kBlue;
    return px;
}
// sends one bitmap and waits for the cluster's answer; returns the time in ms, -1 = no answer
long benchSend(const char* label, unsigned inst, const std::vector<uint32_t>& px, uint32_t tx, long timeoutMs) {
    std::vector<uint8_t> rle = rle32(px);
    std::vector<uint8_t> b; put16(b, inst); put16(b, 0); put16(b, 0);
    g_bmpId = (uint8_t)(g_bmpId % 200 + 1);
    b.push_back(1); b.push_back(1); b.push_back(0); b.push_back(g_bmpId);
    b.insert(b.end(), rle.begin(), rle.end());
    if (b.size() > 60000) { printf("[bench] %s: %u bytes, too big, skipped\n", label, (unsigned)b.size()); return -1; }
    g_benchOp = -1; g_benchInst = inst;
    const long long t0 = nowMs();
    send(0xC05, b, tx);
    while (g_benchOp < 0 && nowMs() - t0 < timeoutMs && !g_stop) usleep(5000);
    const long ms = g_benchOp < 0 ? -1 : (long)(g_benchT - t0);
    if (ms < 0) printf("[bench] %s: inst %02X tx %u, %u bytes -> NO ANSWER in %ld ms\n", label, inst, (unsigned)tx, (unsigned)b.size(), timeoutMs);
    else printf("[bench] %s: inst %02X tx %u, %u bytes -> op %X after %ld ms (%ld bytes/s)\n", label, inst, (unsigned)tx,
                (unsigned)b.size(), g_benchOp, ms, ms > 0 ? (long)(b.size() * 1000 / ms) : 0);
    g_benchInst = 0;
    return g_benchOp == 0xD ? ms : -1;
}
void bench() {
    g_probe = true;
    visible(kArea, true); visible(kIconA, true);
    // 1) the known-good area 0x18 (305 x 44): small, medium and larger pictures on the control channel
    benchSend("top line, shield", kIconA, topLine("A66", 0), 0, 8000);
    benchSend("top line, shield + sign", kIconA, topLine("A66", 50), 0, 8000);
    benchSend("top line, bars 32", kIconA, barsPicture(kIconW, kIconH, 32), 0, 12000);
    benchSend("top line, bars 12", kIconA, barsPicture(kIconW, kIconH, 12), 0, 20000);
    // 2) the same small picture on the asynchronous (packet) channel
    benchSend("top line, shield, async", kIconA, topLine("A66", 0), 1, 4000);
    usleep(500000);
    benchSend("top line, shield again", kIconA, topLine("A66", 0), 0, 8000);
    // 3) does a drawing area (221 x 158) take a bitmap at all?
    const unsigned areas[2] = { 0x21, 0x1F };
    for (int a = 0; a < 2 && !g_stop; ++a) {
        clearInst(areas[a]); visible(areas[a], true);
        if (benchSend("map area, route only", areas[a], mapPicture(221, 158, 0, 0), 0, 15000) < 0) { visible(areas[a], false); continue; }
        usleep(1500000);
        benchSend("map area, route + roads", areas[a], mapPicture(221, 158, 1, 0), 0, 25000);
        usleep(1500000);
        // 4) three frames in a row = the frame rate a moving map would get
        const long long t0 = nowMs(); int ok = 0;
        for (int i = 1; i <= 3 && !g_stop; ++i) if (benchSend("map frame", areas[a], mapPicture(221, 158, 1, i * 6), 0, 25000) >= 0) ++ok;
        const long long dt = nowMs() - t0;
        printf("[bench] area %02X: %d of 3 frames in %lld ms = %.2f frames/s\n", areas[a], ok, dt, dt > 0 ? ok * 1000.0 / dt : 0.0);
        usleep(3000000);
        clearInst(areas[a]); visible(areas[a], false);
    }
    visible(kIconA, false); visible(kIconB, false); visible(kArea, false);
    printf("[bench] done\n");
}
// second run (car 2026-11-10): on tx 0 bitmaps above ~6 KB end with ErrorAck 0C (segmentation error) - same on the
// asynchronous channel (tx 1)? Map-area pictures of growing size, then three frames, all on tx 1.
void bench2() {
    g_probe = false;
    const unsigned a = 0x21;
    visible(kArea, true); clearInst(a); visible(a, true);
    benchSend("async, route only", a, mapPicture(221, 158, 0, 0), 1, 8000);
    usleep(800000);
    benchSend("async, route + roads", a, mapPicture(221, 158, 1, 0), 1, 15000);
    usleep(800000);
    benchSend("async, route + roads + areas", a, mapPicture(221, 158, 2, 0), 1, 15000);
    usleep(800000);
    benchSend("async, bars 16", a, barsPicture(221, 158, 16), 1, 20000);
    usleep(800000);
    const long long t0 = nowMs(); int ok = 0;
    for (int i = 1; i <= 3 && !g_stop; ++i) if (benchSend("async map frame", a, mapPicture(221, 158, 1, i * 6), 1, 15000) >= 0) ++ok;
    const long long dt = nowMs() - t0;
    printf("[bench] async: %d of 3 frames in %lld ms = %.2f frames/s\n", ok, dt, dt > 0 ? ok * 1000.0 / dt : 0.0);
    usleep(2000000);
    clearInst(a); visible(a, false); visible(kArea, false);
    printf("[bench] done\n");
}
// --mapdemo N (user request 2026-11-10: see what a map in the cluster looks like): the simple test map in the middle
// area 0x21, moving, as fast as the cluster takes it (asynchronous channel), for N seconds
void mapDemo(long seconds, unsigned a) {
    // exact area sizes (ImageGetSize): a bitmap must match them
    const int w = a == 0x1D || a == 0x1E ? 145 : a == 0x23 || a == 0x24 ? 283 : 221;
    const int h = a == 0x1D || a == 0x1E ? 44 : a == 0x23 || a == 0x24 ? 40 : 158;
    if (a == 0x1F) visible(0x20, false);
    if (a == 0x21) visible(0x22, false);
    visible(kArea, true); clearInst(a); visible(a, true);
    printf("[mapdemo] area %02X %dx%d\n", a, w, h);
    const long long t0 = nowMs(); int frames = 0, shift = 0;
    while (!g_stop && nowMs() - t0 < seconds * 1000LL) {
        if (benchSend("map demo", a, mapPicture(w, h, 2, shift), 1, 5000) >= 0) ++frames;
        shift = (shift + 4) % 60;
    }
    const long long dt = nowMs() - t0;
    printf("[mapdemo] %d frames in %lld ms = %.2f frames/s\n", frames, dt, dt > 0 ? frames * 1000.0 / dt : 0.0);
    clearInst(a); visible(a, false); visible(kArea, false);
}
int callSync(uint16_t fkt, const std::vector<uint8_t>& data, uint32_t tx = 4, int waitMs = 240) {
    g_cmdOp = -1; g_cmdErr = 0; g_cmdFkt = (int)fkt;
    send(fkt, data, tx);
    const long long t0 = nowMs();
    while (g_cmdOp < 0 && nowMs() - t0 < waitMs && !g_stop) usleep(10000);
    const int op = g_cmdOp;
    g_cmdFkt = -1;
    return op;
}
void fmtOp(char* out, size_t cap, int op) {
    if (op < 0) snprintf(out, cap, "-");
    else snprintf(out, cap, "%X", (unsigned)op);
}
void probeF11Hud() {
    printf("[probe-f11] Phase 1: mapping HUDTerminal 82/00 instances 0x01..0x16 (204 vis, 227 bar, 220 draw, 210 text)...\n");
    std::vector<unsigned> bars, texts, utf16Ok, isoOk, containers;
    for (unsigned id = 0x01; id <= 0x16 && !g_stop; ++id) {
        std::vector<uint8_t> bVis; put16(bVis, id); bVis.push_back(1);
        const int opVis = callSync(0x204, bVis, 4);

        std::vector<uint8_t> bBar; put16(bBar, id); bBar.push_back(0); bBar.push_back(0); bBar.push_back(0); bBar.push_back(185); bBar.push_back(2);
        const int opBar = callSync(0x227, bBar, 4);
        if (opBar == 0xD) bars.push_back(id);

        int opDraw = -1;
        if (id != 0x01) {
            std::vector<uint8_t> bClr; put16(bClr, id);
            opDraw = callSync(0x220, bClr, 4);
        }

        int opU16 = -1, opIso = -1;
        if (opBar != 0xD && opDraw != 0xD && id != 0x04 && id != 0x05) {
            char lbl[12]; snprintf(lbl, sizeof(lbl), "ID%02X", id);
            std::vector<uint8_t> bU; put16(bU, id); bU.push_back(0);
            for (int k = 0; lbl[k]; ++k) put16(bU, (unsigned char)lbl[k]);
            bU.push_back(0); bU.push_back(0);
            opU16 = callSync(0x210, bU, 4);
            if (opU16 == 0xD) utf16Ok.push_back(id);

            std::vector<uint8_t> bI; put16(bI, id); bI.push_back(1);
            for (int k = 0; lbl[k]; ++k) bI.push_back((uint8_t)lbl[k]);
            bI.push_back(0);
            opIso = callSync(0x210, bI, 4);
            if (opIso == 0xD) isoOk.push_back(id);
            if (opU16 == 0xD || opIso == 0xD) texts.push_back(id);
            else if (opVis == 0xD && id != 0x01) containers.push_back(id);
            // If UTF-16 succeeded, restore UTF-16 label on screen in case ISO overwrote or failed
            if (opU16 == 0xD && opIso != 0xD) callSync(0x210, bU, 4);
        }
        char sVis[8], sBar[8], sDrw[8], sU16[8], sIso[8];
        fmtOp(sVis, sizeof(sVis), opVis); fmtOp(sBar, sizeof(sBar), opBar); fmtOp(sDrw, sizeof(sDrw), opDraw);
        fmtOp(sU16, sizeof(sU16), opU16); fmtOp(sIso, sizeof(sIso), opIso);
        printf("[probe-f11] 0x%02X : vis(204)=%s  bar(227)=%s  draw(220)=%s  utf16(210)=%s  iso(210)=%s\n",
               id, sVis, sBar, sDrw, sU16, sIso);
    }
    printf("[probe-f11] holding ALL ON for 5 s — check windscreen now (bar + ID0C + ID12 + any other IDs)!\n");
    for (int w = 0; w < 50 && !g_stop; ++w) usleep(100000);

    // Put both UTF-16 and ISO test string on 0x12 as needed
    bool id12IsoOnly = false;
    for (size_t i = 0; i < isoOk.size(); ++i) if (isoOk[i] == 0x12) id12IsoOnly = true;
    for (size_t i = 0; i < utf16Ok.size(); ++i) if (utf16Ok[i] == 0x12) id12IsoOnly = false;
    printf("[probe-f11] 0x12 text mode: %s\n", id12IsoOnly ? "ISO-8859-15 (01)" : "UTF-16BE (00)");

    // Phase 2: find which container controls 0x12 and the bar
    for (unsigned id = 0x02; id <= 0x16; ++id) {
        if (id == 0x0C || id == 0x12) continue;
        bool isBar = false;
        for (size_t b = 0; b < bars.size(); ++b) if (bars[b] == id) isBar = true;
        if (!isBar) visible(id, false);
    }
    visible(0x01, true); visible(0x0C, true); visible(0x12, true);
    for (size_t b = 0; b < bars.size(); ++b) visible(bars[b], true);
    if (id12IsoOnly) text(0x12, "800 m");
    else textUtf16(0x12, ctext::codePoints("800 m"));
    textUtf16(0x0C, ctext::codePoints("CNT 01 ONLY"));
    printf("[probe-f11] testing CNT 01 ONLY (2.5 s) -> watch if '800 m' & bar stay visible!\n");
    for (int w = 0; w < 25 && !g_stop; ++w) usleep(100000);

    for (size_t c = 0; c < containers.size() && !g_stop; ++c) {
        const unsigned cid = containers[c];
        char msg[24]; snprintf(msg, sizeof(msg), "CNT %02X", cid);
        visible(cid, true);
        visible(0x12, true);
        for (size_t b = 0; b < bars.size(); ++b) visible(bars[b], true);
        if (id12IsoOnly) text(0x12, "800 m");
        else textUtf16(0x12, ctext::codePoints("800 m"));
        textUtf16(0x0C, ctext::codePoints(msg));
        printf("[probe-f11] testing container 0x%02X (%s, 1.8 s)...\n", cid, msg);
        for (int w = 0; w < 18 && !g_stop; ++w) usleep(100000);
        visible(cid, false);
    }

    printf("[probe-f11] cleaning up...\n");
    for (size_t i = 0; i < texts.size(); ++i) { text(texts[i], ""); textUtf16(texts[i], std::vector<unsigned>()); }
    for (unsigned id = 0x16; id >= 0x01; --id) { visible(id, false); if (id == 0x01) break; }
    usleep(250000);
    printf("[probe-f11] done!\n");
}
// --demo-rgb: Showcase the Modern 3D Multi-Colour F11/F15 Vector HUD (Day + BMW Amber Night themes)
void demoRgbHud(long seconds) {
    if (seconds <= 0) seconds = 24;
    printf("[modern-hud] running 24 s Modern 3D Multi-Colour HUD showcase (Day + Night themes)...\n");
    clearInst(0x04); clearInst(0x05);
    unsigned curBuf = 0x04;
    visible(0x01, true);
    visible(0x0C, true);
    hudSubVisible(true);
    visible(0x10, true); visible(0x0D, true);

    static const int types[4]   = { 8, 8, 34, 7 }; // >300m Giant 3D Right, <=300m Giant 4-Lanes, Roundabout, Night Giant 3-Lanes
    static const int speeds[4]  = { 50, 50, 70, 90 };
    static const int alerts[4]  = { 1, 1, 1, 0 };
    static const int bars[4]    = { 255, 140, 110, 160 };
    static const bool bigLanesDemo[4] = { false, true, false, true };
    static const char* const streets[4] = { "P\xC3\xA4rnu mnt", "P\xC3\xA4rnu mnt", "Ringtee", "Tartu mnt" };
    static const char* const dists[4]   = { "500", "200", "150", "180" };
    static const char* const laneStr[4] = { "1o,1o,3h,3h", "1o,1o,3h,3h", "", "4h,1o,1o" };
    static const char* const exitStr[4] = { "", "", "90,180,270", "" };

    const long long t0 = nowMs();
    int lastStep = -1;
    while (!g_stop && nowMs() - t0 < seconds * 1000LL) {
        const int step = (int)(((nowMs() - t0) / 6000) % 4);
        if (step != lastStep) {
            const hudvec::Theme th = (step == 3) ? hudvec::amberNight() : hudvec::modernDay();
            const unsigned target = (curBuf == 0x05) ? 0x04 : 0x05;
            std::vector<Lane> lanes = parseLanes(laneStr[step]);
            renderModernHudScene(target, true, types[step], types[step] == 34, 90,
                                 exitStr[step], lanes, speeds[step], alerts[step], "", th, bigLanesDemo[step]);
            swapInst(curBuf, target);
            clearInst(curBuf);
            curBuf = target;

            textUtf16(0x0C, ctext::codePoints(streets[step]));
            hudDualText(0x10, dists[step]);
            hudDualText(0x0D, "m");
            hudBarValue(bars[step]);

            printf("[modern-hud] step %d: %s (%s m, speed=%d, alert=%d, theme=%s)\n",
                   step, streets[step], dists[step], speeds[step], alerts[step], th.name);
            lastStep = step;
        }
        usleep(100000);
    }

    clearInst(0x04); clearInst(0x05);
    textUtf16(0x0C, std::vector<unsigned>());
    hudDualText(0x10, ""); hudDualText(0x0D, "");
    visible(0x10, false); visible(0x0D, false);
    hudSubVisible(false);
    visible(0x0C, false); visible(0x01, false);
    usleep(250000);
    printf("[modern-hud] done!\n");
}
// Draw a pixel coordinate ruler & nested boxes on 0x04/0x05 so we can see exact F11 HUD clipping edges on the windscreen
void demoBoundsHud(long seconds) {
    setupHudLayout("hud-f15", false);
    printf("[bounds-hud] drawing coordinate grid on 0x04 (X: 0..240, Y: 0..200) for %ld s...\n", seconds);
    printf("  Amber box = 144x120 (current), White box = 180x150, Red box = 220x180\n");

    visible(0x01, true);
    hudSubVisible(true);
    visible(0x0C, true);
    visible(0x10, true);
    visible(0x0D, true);
    textUtf16(0x0C, ctext::codePoints("BOUNDS TEST"));
    hudDualText(0x10, "144");
    hudDualText(0x0D, "120");
    hudBarValue(0);

    const unsigned target = 0x04;
    clearInst(0x04); clearInst(0x05);
    g_inst = target; g_item = 0; g_xf = false;
    RawCoords raw;

    // 1. Nested bounding boxes: 144x120 (amber), 180x150 (white), 220x180 (red)
    struct Box { double w, h; uint8_t col; } boxes[3] = {
        { 144.0, 120.0, 0x02 },
        { 180.0, 150.0, 0x04 },
        { 220.0, 180.0, 0x05 }
    };
    for (int b = 0; b < 3; ++b) {
        colour(target, boxes[b].col);
        std::vector<V> r;
        r.push_back(V{2.0, 2.0}); r.push_back(V{boxes[b].w, 2.0});
        r.push_back(V{boxes[b].w, boxes[b].h}); r.push_back(V{2.0, boxes[b].h});
        r.push_back(V{2.0, 2.0});
        strokeRibbon(r, 1.4);
    }

    // 2. Horizontal X ruler at y = 22 (ticks every 20 px from 0..240)
    colour(target, 0x04);
    for (int x = 20; x <= 240; x += 20) {
        std::vector<V> tick;
        tick.push_back(V{(double)x, 10.0});
        tick.push_back(V{(double)x, 26.0});
        strokeRibbon(tick, 1.4);
        if (x % 40 == 0) {
            char num[8]; snprintf(num, sizeof(num), "%d", x);
            drawVectorText((double)x, 36.0, 10.0, num);
        }
    }

    // 3. Vertical Y ruler at x = 62 (ticks every 20 px from 20..200)
    colour(target, 0x02);
    for (int y = 40; y <= 200; y += 20) {
        std::vector<V> tick;
        tick.push_back(V{50.0, (double)y});
        tick.push_back(V{66.0, (double)y});
        strokeRibbon(tick, 1.4);
        char num[8]; snprintf(num, sizeof(num), "%d", y);
        drawVectorText(84.0, (double)y, 10.0, num);
    }

    swapInst(0x05, 0x04);
    clearInst(0x05);

    const long long t0 = nowMs();
    while (!g_stop && nowMs() - t0 < seconds * 1000LL)
        usleep(100000);

    clearInst(0x04); clearInst(0x05);
    textUtf16(0x0C, std::vector<unsigned>());
    hudDualText(0x10, ""); hudDualText(0x0D, "");
    visible(0x10, false); visible(0x0D, false);
    hudSubVisible(false);
    visible(0x0C, false); visible(0x01, false);
    usleep(250000);
    printf("[bounds-hud] done!\n");
}
// Probe secondary 82/00 vector slots (0x06..0x14) while keeping 0x0C/0x10/0x0D/0x04 visible,
// to see if any other HUD container renders inside the empty area directly below "300m".
void demoScanSlotsHud() {
    setupHudLayout("hud-f15", false);
    printf("[slot-scan] probing 82/00 vector slots 0x06..0x14 (2.5 s each)...\n");

    visible(0x01, true);
    hudSubVisible(true);
    visible(0x0C, true);
    visible(0x10, true);
    visible(0x0D, true);
    hudDualText(0x10, "300");
    hudDualText(0x0D, "m");
    hudBarValue(160);

    // Draw a subtle reference frame on 0x04 so we can see where 0x04 sits vs any newly-lit slot
    clearInst(0x04); clearInst(0x05);
    g_inst = 0x04; g_item = 0; g_xf = false;
    {
        RawCoords raw;
        colour(0x04, 0x0D);
        std::vector<V> r;
        r.push_back(V{26.0, 4.0}); r.push_back(V{142.0, 4.0});
        r.push_back(V{142.0, 118.0}); r.push_back(V{26.0, 118.0});
        r.push_back(V{26.0, 4.0});
        strokeRibbon(r, 1.5);
    }
    swapInst(0x05, 0x04);
    clearInst(0x05);

    static const unsigned ids[] = { 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0E, 0x11, 0x12, 0x13, 0x14 };
    for (size_t i = 0; i < sizeof(ids) / sizeof(ids[0]) && !g_stop; ++i) {
        const unsigned id = ids[i];
        char label[24];
        snprintf(label, sizeof(label), "TEST ID %02X", id);
        textUtf16(0x0C, ctext::codePoints(label));
        printf("[slot-scan] testing 0x%02X ...\n", id);

        clearInst(id);
        visible(id, true);
        g_inst = id; g_item = 0; g_xf = false;
        {
            RawCoords raw;
            colour(id, 0x02);
            std::vector<Pt> sq;
            sq.push_back(P(20, 20)); sq.push_back(P(75, 20));
            sq.push_back(P(75, 75)); sq.push_back(P(20, 75));
            polyline(sq, 3);
            colour(id, 0x04);
            std::vector<Pt> sq2;
            sq2.push_back(P(34, 34)); sq2.push_back(P(61, 34));
            sq2.push_back(P(61, 61)); sq2.push_back(P(34, 61));
            polyline(sq2, 3);
        }
        for (int w = 0; w < 25 && !g_stop; ++w) usleep(100000);
        clearInst(id);
        visible(id, false);
    }

    clearInst(0x04); clearInst(0x05);
    textUtf16(0x0C, std::vector<unsigned>());
    hudDualText(0x10, ""); hudDualText(0x0D, "");
    visible(0x10, false); visible(0x0D, false);
    hudSubVisible(false);
    visible(0x0C, false); visible(0x01, false);
    usleep(250000);
    printf("[slot-scan] done!\n");
}
}

int main(int argc, char** argv) {
    long seconds = 0;
    std::string layout = "auto";
    bool swapText = false;
    bool demo = false, frames = false, doBench = false, doBench2 = false, doMapDemo = false, doScan = false, doProbeF11 = false, doDemoRgb = false, doBounds = false, doScanSlots = false; unsigned mapInst = 0x21;
    int bmpVariant = -1; unsigned bmpInst = 0x18; std::string bmpRoad = "A66";
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--seconds") && i + 1 < argc) seconds = atol(argv[++i]);
        else if (!strcmp(argv[i], "--6wa")) layout = "6wa";
        else if (!strcmp(argv[i], "--6wb")) layout = "6wb";
        else if (!strcmp(argv[i], "--6wa-hud")) { g_6waHud = true; g_6waHudForced = true; }
        else if (!strcmp(argv[i], "--no-6wa-hud")) { g_6waHud = false; g_6waHudForced = true; }
        else if (!strcmp(argv[i], "--hud") && i + 1 < argc) {    // --hud S,CX,CY  e.g. --hud 0.63,60,51 (tuning on the car)
            double s = 0, cx = 0, cy = 0;
            if (sscanf(argv[++i], "%lf,%lf,%lf", &s, &cx, &cy) == 3 && s > 0) { g_hudScale = s; g_hudCx = cx; g_hudCy = cy; }
            else printf("[cluster] --hud wants S,CX,CY (e.g. 0.63,60,51), kept %.2f,%.0f,%.0f\n", g_hudScale, g_hudCx, g_hudCy);
            g_6waHud = true; g_6waHudForced = true;
        }
        else if (!strcmp(argv[i], "--layout") && i + 1 < argc) {
            ++i;
            if (!strcmp(argv[i], "auto") || !strcmp(argv[i], "6wa") || !strcmp(argv[i], "6wb") ||
                !strcmp(argv[i], "hud-f15") || !strcmp(argv[i], "hud-f11")) layout = argv[i];
            else printf("[cluster] unknown layout '%s', using auto\n", argv[i]);
        }
        else if (!strcmp(argv[i], "--swap-text")) swapText = true;
        else if (!strcmp(argv[i], "--scan")) doScan = true;
        else if (!strcmp(argv[i], "--probe-f11")) doProbeF11 = true;
        else if (!strcmp(argv[i], "--demo-rgb")) doDemoRgb = true;
        else if (!strcmp(argv[i], "--bounds")) doBounds = true;
        else if (!strcmp(argv[i], "--scan-slots")) doScanSlots = true;
        else if (!strcmp(argv[i], "--frames")) frames = true;   // test frames in the drawing areas 0x1D, 0x21, 0x23
        else if (!strcmp(argv[i], "--bench")) doBench = true;
        else if (!strcmp(argv[i], "--bench2")) doBench2 = true;
        else if (!strcmp(argv[i], "--mapdemo")) doMapDemo = true;   // with --seconds
        else if (!strcmp(argv[i], "--mapinst") && i + 1 < argc) mapInst = (unsigned)strtoul(argv[++i], 0, 16);   // bitmap throughput test (car parked, no route)
        else if (!strcmp(argv[i], "--demo")) demo = true;   // fixed test data instead of the phone (with --seconds)
        else if (!strcmp(argv[i], "--bmp") && i + 3 < argc) {   // --bmp VARIANT INST(hex) ROAD   e.g. --bmp 1 18 A66
            bmpVariant = atoi(argv[++i]); bmpInst = (unsigned)strtoul(argv[++i], 0, 16); bmpRoad = argv[++i];
        }
        else { fprintf(stderr, "usage: %s [--seconds N] [--layout auto|6wa|6wb|hud-f15|hud-f11] [--swap-text] [--demo] [--scan] | --bmp VARIANT INST ROAD\n", argv[0]); return 2; }
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    signal(SIGTERM, onSignal); signal(SIGINT, onSignal); signal(SIGPIPE, SIG_IGN);
    if (!g_most.setTap(&onMsg, NULL) || !g_most.start("NBTPROJ_CLUSTER")) return 3;
    for (int w = 0; w < 50 && g_most.state() != nbt::most::kUp && !g_stop; ++w) usleep(100000);
    if (g_most.state() != nbt::most::kUp) { printf("[cluster] MOST link not up\n"); return 3; }
    printf("[cluster] v2 up, own device 0x%04X\n", g_most.deviceId());
    if (doBench) { bench(); fflush(stdout); _exit(0); }
    if (doBench2) { bench2(); fflush(stdout); _exit(0); }
    if (doMapDemo) { mapDemo(seconds ? seconds : 40, mapInst); fflush(stdout); _exit(0); }
    if (doProbeF11) { probeF11Hud(); fflush(stdout); _exit(0); }
    if (doDemoRgb) { demoRgbHud(seconds ? seconds : 24); fflush(stdout); _exit(0); }
    if (doBounds) { demoBoundsHud(seconds ? seconds : 20); fflush(stdout); _exit(0); }
    if (doScanSlots) { demoScanSlotsHud(); fflush(stdout); _exit(0); }
    if (doScan) {
        printf("[scan] probing HUDTerminal 82/00 instances 0x01..0x40...\n");
        for (unsigned id = 0x01; id <= 0x40 && !g_stop; ++id) {
            int r = askSize(id, false, 0, 350);
            if (r == 1) printf("[scan] 0x%02X : %u x %u (2-byte tx=0)\n", id, g_sizeW, g_sizeH);
            else if (askSize(id, true, 4, 350) == 1) printf("[scan] 0x%02X : %u x %u (3-byte tx=4)\n", id, g_sizeW, g_sizeH);
        }
        printf("[scan] done\n"); fflush(stdout); _exit(0);
    }
    if (layout == "6wa") { g_mode = kMode6wa; printf("[cluster] forced 6WA\n"); }
    else if (layout == "hud-f11" || layout == "hud-f15") setupHudLayout(layout, swapText);
    else if (layout == "6wb") { g_mode = kMode6wb; printf("[cluster] forced 6WB\n"); }
    else detectCluster(swapText);
    if (g_mode == kMode6wa) {
        if (!g_6waHudForced && access(kHud6waOff, F_OK) == 0) g_6waHud = false;
        printf("[cluster] 6WA HUD mirror %s (0x07/0x08, scale %.2f, centre %.0f,%.0f)\n",
               g_6waHud ? "on" : "off", g_hudScale, g_hudCx, g_hudCy);
    }
    if (frames) {
        // frame around each area (sizes from ImageGetSize) + a mark: 0x21 an X, 0x23 a middle line, 0x1D nothing inside
        g_probe = true;
        struct F { unsigned inst, w, h; int mark; } fs[3] = { { 0x21, 221, 158, 1 }, { 0x23, 283, 40, 2 }, { 0x1D, 145, 44, 0 } };
        visible(kArea, true);
        for (int i = 0; i < 3; ++i) {
            const F& f = fs[i];
            g_inst = f.inst; g_item = 0x80;
            clearInst(f.inst); colour(f.inst, kColour); lineWidth(f.inst, kLine);
            // frame 5 px inside (car 2026-11-08: lines on the very edge are cut off) + 1/2/3 filled squares in the middle
            const int m = 5;
            std::vector<Pt> r; r.push_back(P(m, m)); r.push_back(P(f.w - 1 - m, m)); r.push_back(P(f.w - 1 - m, f.h - 1 - m));
            r.push_back(P(m, f.h - 1 - m)); r.push_back(P(m, m));
            polyline(r, 2);
            const int count = f.mark == 1 ? 1 : f.mark == 2 ? 2 : 3, sz = 12;
            for (int q = 0; q < count; ++q) {
                const int cx = (int)f.w / 2 + (q - (count - 1) / 2.0) * (sz + 8), cy = (int)f.h / 2;
                std::vector<Pt> s; s.push_back(P(cx - sz / 2, cy - sz / 2)); s.push_back(P(cx + sz / 2, cy - sz / 2));
                s.push_back(P(cx + sz / 2, cy + sz / 2)); s.push_back(P(cx - sz / 2, cy + sz / 2));
                polyline(s, 3);
            }
            visible(f.inst, true);
        }
        printf("[frames] drawn, holding %ld s\n", seconds ? seconds : 60);
        for (long i = 0; i < (seconds ? seconds : 60) * 10 && !g_stop; ++i) usleep(100000);
        for (int i = 0; i < 3; ++i) { clearInst(fs[i].inst); visible(fs[i].inst, false); }
        visible(kArea, false);
        printf("[frames] done\n"); fflush(stdout); _exit(0);
    }
    if (bmpVariant >= 0) {
        g_probe = true;
        const bool autobahn = bmpRoad.size() > 1 && bmpRoad[0] == 'A';
        bmpProbe(bmpVariant, bmpInst, autobahn, bmpRoad.substr(1), (uint8_t)(0x40 + bmpVariant));
        for (int i = 0; i < 40 && !g_stop; ++i) usleep(100000);
        printf("[bmp] done\n"); fflush(stdout); _exit(0);
    }

    const long long t0 = nowMs();
    bool shown = false, barShown = false;
    unsigned cur6waBuf = k6waDrawB;   // 6WA: next draw goes into the other buffer, then 20E swaps to it
    unsigned cur6waHudBuf = k6waHudB; // 6WA windscreen HUD: 0x07 / 0x08 double-buffer
    unsigned curHudBuf = g_hud.other; // F15 HUD: double-buffered picture in 0x05 / 0x04
    int drawn = -1000; long long drawnAngle = -999; std::string drawnExits, drawnLanes, drawnHudDist;
    int drawnSpeed = -1, drawnAlert = -1; bool drawnNav = false;
    std::string shownStreet = "\x01", shownDist = "\x01", shownUnit = "\x01", shown6waDist = "\x01", shown6waUnit = "\x01", shownShield;
    int lastBar = -1, drawnThemeKey = -1; unsigned lastBmw = 0;
    while (!g_stop && (!seconds || nowMs() - t0 < seconds * 1000LL)) {
        const long long t = nowMs();
        Nav n;
        bool haveNav;
        SpeedInfo sp = { 0, 0, false };
        if (demo) {                                       // keep right onto the motorway, 2 of 4 lanes, counting down
            n = Nav(); haveNav = true; n.mtime = (long)time(0);
            n.status = 1; n.type = 4; n.hasAngle = false; n.angle = 0; n.unit = 1; n.type2 = -1;
            n.dist = 800 - ((t - t0) / 1000 * 25) % 800;
            char d[16]; snprintf(d, sizeof(d), "%lld", n.dist); n.distText = d;
            n.road = ((t - t0) / 20000) % 2 ? "B 40 Fulda" : "A 66 Frankfurt";   // shield changes every 20 s
            n.lanes = "1o,1o,3h,3h";
            sp.limit = ((t - t0) / 10000) % 2 ? 90 : 50;
            sp.alert = (((t - t0) / 10000) % 3 == 1) ? 1 : 0;
            n.speedLimit = sp.limit;
            if (g_mode != kMode6wb) {                     // 6WA / HUD: a different maneuver every 10 s, Estonian names + lanes + speed
                static const int types[6] = { 8, 7, 1, 34, 4, 39 };   // right, left, straight, roundabout, keep right, goal
                static const char* const roads[3] = { "P\xC3\xA4rnu mnt", "\xC5\xA0veitsi t\xC3\xA4nav", "\xC5\xBDukovski tn" };
                const int k = (int)(((t - t0) / 10000) % 6);
                n.type = types[k]; n.hasAngle = n.type == 34; n.angle = 90;
                n.road = roads[k % 3];
                n.lanes = (k % 2 == 0) ? "1o,1o,3h,3h" : "";
            }
        } else {
            haveNav = readNav(n);
            sp = readSpeedInfo();
            if (sp.limit > 0) n.speedLimit = sp.limit;
        }
        const bool lanesEnabled = access(kHudLanesOff, F_OK) != 0;
        const std::string effLanes = lanesEnabled ? n.lanes : std::string();
        const int effAlert = (sp.alert > 0) ? 1 : 0;
        const bool fresh = haveNav && time(0) - n.mtime < 15;   // the phone updates the position about every second while it guides
        const bool bmw = t < g_bmwUntil;
        if (g_bmwResults != lastBmw) { if (!bmw || shown) printf("[cluster] iDrive navigation draws: yielding\n"); lastBmw = g_bmwResults; }
        const bool wantNav = fresh && (n.status == 1 || n.status == 3);
        const bool haveBadges = (sp.limit > 0 || effAlert > 0);
        const bool want = !bmw && (demo || aaRunning()) && (wantNav || haveBadges);
        if (want && !shown) {
            printf("[cluster] show (%s active, nav=%d speed=%d alert=%d)\n",
                   g_mode == kModeHud ? g_hud.name : g_mode == kMode6wa ? "6WA" : "6WB",
                   wantNav ? 1 : 0, sp.limit, effAlert);
            if (g_mode == kModeHud) {
                clearInst(g_hud.draw); clearInst(g_hud.other);
                if (g_hud.mirror6waText) { clearInst(k6waHudA); clearInst(k6waHudB); }
                curHudBuf = g_hud.other;
                visible(g_hud.area, true);
                visible(g_hud.street, true);
                if (wantNav) {
                    hudSubVisible(true);
                    visible(g_hud.dist, true); visible(g_hud.unit, true);
                    barShown = true;
                }
                if (g_hud.mirror6waText) { visible(k6waDist, true); visible(k6waUnit, true); }
            } else if (g_mode == kMode6wa) {
                clearInst(k6waDrawA); clearInst(k6waDrawB);
                if (g_6waHud) { clearInst(k6waHudA); clearInst(k6waHudB); }
                visible(k6waArea, true); visible(k6waDist, true); visible(k6waUnit, true);
                cur6waBuf = k6waDrawB; cur6waHudBuf = k6waHudB;
            } else {
                visible(kOther, false); clearInst(kDraw);
                visible(kLanesAlt, false); clearInst(kLanes);
                visible(kArea, true); visible(kDraw, true); visible(kLanes, true);
                visible(kStreet, true); visible(kDist, true); visible(kUnit, true);
            }
            shown = true; drawn = -1000; drawnSpeed = -1; drawnAlert = -1; drawnNav = false; drawnThemeKey = -1;
            lastBar = -1; barShown = false; drawnLanes = "\x01"; drawnHudDist = "\x01";
            shownStreet = shownDist = shownUnit = shown6waDist = shown6waUnit = "\x01"; shownShield.clear();
        }
        if (want && shown) {
            const int big = wantNav ? n.type : -1;
            const long long ang = (wantNav && n.hasAngle) ? n.angle : -999;
            const std::string curExits = wantNav ? n.exits : std::string();
            const std::string curLanes = wantNav ? effLanes : std::string();
            if (g_mode == kModeHud) {
                std::string distNum = wantNav ? n.distText : "";
                for (size_t i = 0; i < distNum.size(); ++i) if (distNum[i] == ',') distNum[i] = '.';
                if (distNum.size() > 5) distNum = distNum.substr(0, 5);
                std::string unit = wantNav ? unitText(n.unit) : "";
                std::string distFull = distNum;
                if (!unit.empty() && !distFull.empty()) distFull += " " + unit;
                const std::string vecDist = g_hud.bottomVectorDist ? distFull : std::string();

                const hudvec::Theme curTheme = hudvec::loadTheme();
                const int curThemeKey = hudvec::themeKey(curTheme);
                const bool showBigLanes = wantNav && !curLanes.empty() && (n.dist >= 0 && n.dist <= kNear);
                static bool drawnBigLanes = false;

                if (wantNav != drawnNav || big != drawn || ang != drawnAngle || curExits != drawnExits ||
                    curLanes != drawnLanes || sp.limit != drawnSpeed || effAlert != drawnAlert ||
                    vecDist != drawnHudDist || curThemeKey != drawnThemeKey || showBigLanes != drawnBigLanes) {
                    const unsigned target = (curHudBuf == g_hud.draw) ? g_hud.other : g_hud.draw;
                    printf("[cluster] HUD draw: nav=%d type=%d dist='%s' lanes='%s' bigLanes=%d speed=%d alert=%d theme=%s (buf %02X)\n",
                           wantNav ? 1 : 0, big, distFull.c_str(), curLanes.c_str(), showBigLanes ? 1 : 0,
                           sp.limit, effAlert, curTheme.name, target);
                    std::vector<Lane> lanes = wantNav ? parseLanes(curLanes) : std::vector<Lane>();
                    renderModernHudScene(target, wantNav, big, n.hasAngle, n.angle, curExits, lanes,
                                         sp.limit, effAlert, vecDist, curTheme, showBigLanes);
                    swapInst(curHudBuf, target);
                    clearInst(curHudBuf);
                    curHudBuf = target;
                    g_inst = kDraw;
                    drawnNav = wantNav; drawn = big; drawnAngle = ang; drawnExits = curExits;
                    drawnLanes = curLanes; drawnSpeed = sp.limit; drawnAlert = effAlert;
                    drawnHudDist = vecDist; drawnThemeKey = curThemeKey; drawnBigLanes = showBigLanes;
                }
                if (wantNav && !barShown) {
                    hudSubVisible(true);
                    visible(g_hud.dist, true); visible(g_hud.unit, true);
                    barShown = true; lastBar = -1;
                } else if (!wantNav && barShown) {
                    hudDualText(g_hud.dist, ""); hudDualText(g_hud.unit, "");
                    visible(g_hud.dist, false); visible(g_hud.unit, false);
                    hudSubVisible(false);
                    barShown = false; lastBar = -1;
                }
                const int topMode = readHudTopMode();
                std::string roadRaw;
                if (wantNav) {
                    if (topMode == 3) {
                        roadRaw.clear();
                    } else if (topMode == 1 || topMode == 2) {
                        roadRaw = formatHudTopLine(n, topMode);
                        if (roadRaw.empty()) roadRaw = preferStreetName(n.road);
                    } else {
                        roadRaw = preferStreetName(n.road);
                        std::string sh = roadShield(roadRaw);
                        if (!sh.empty()) {
                            std::string stripped = withoutShield(roadRaw, sh);
                            if (!stripped.empty()) roadRaw = stripped;
                        }
                    }
                }
                std::vector<unsigned> streetCps = fitHudStreet(ctext::codePoints(roadRaw), 22);
                std::string streetKey = ctext::coded(streetCps);
                if (streetKey != shownStreet) { textUtf16(g_hud.street, streetCps); shownStreet = streetKey; }
                if (g_hud.dist && wantNav) {
                    const std::string& dSend = g_hud.unit ? distNum : distFull;
                    if (dSend != shownDist) { hudDualText(g_hud.dist, dSend); shownDist = dSend; }
                    if (g_hud.unit && unit != shownUnit) { hudDualText(g_hud.unit, unit); shownUnit = unit; }
                }
                if (wantNav && n.dist >= 0) {
                    const int v = n.dist >= kNear ? 255 : (int)(n.dist * 255 / kNear);
                    if (lastBar < 0 || abs(v - lastBar) >= 5) { hudBarValue(v); lastBar = v; }
                }
                if (g_hud.mirror6waText) {
                    std::string d6 = distNum.size() > 4 ? distNum.substr(0, 4) : distNum;
                    if (d6 != shown6waDist) { text(k6waDist, d6); shown6waDist = d6; }
                    if (unit != shown6waUnit) { text(k6waUnit, unit); shown6waUnit = unit; }
                }
            } else if (g_mode == kMode6wa) {
                if (wantNav != drawnNav || big != drawn || ang != drawnAngle || curExits != drawnExits ||
                    curLanes != drawnLanes || sp.limit != drawnSpeed || effAlert != drawnAlert) {
                    std::vector<Lane> lanes = parseLanes(curLanes);
                    const unsigned nextBuf = (cur6waBuf == k6waDrawA) ? k6waDrawB : k6waDrawA;
                    printf("[cluster] 6WA draw: nav=%d type=%d lanes='%s' speed=%d alert=%d (buf %02X)\n",
                           wantNav ? 1 : 0, big, curLanes.c_str(), sp.limit, effAlert, nextBuf);
                    g_inst = nextBuf; g_item = 0;
                    clearInst(nextBuf);
                    if (wantNav) {
                        g_6waLift = lanes.empty() ? 0 : 13;
                        drawManeuver6wa(big, n.hasAngle, n.angle, curExits);
                        if (!lanes.empty()) drawHudLanes(lanes, 86, 112, 98, 70, 1.8, 5.2, 4.6);
                        g_6waLift = 0;
                        if (sp.limit > 0) drawVectorSpeedSign(115, 34, 11, sp.limit, sp.overspeed);
                        if (effAlert > 0) drawVectorAlert(115, 56, 9);
                    } else {
                        const double cx = (sp.limit > 0 && effAlert > 0) ? 72 : 86;
                        if (sp.limit > 0) drawVectorSpeedSign(cx, 72, 19, sp.limit, sp.overspeed);
                        if (effAlert > 0) drawVectorAlert(sp.limit > 0 ? 108 : 86, 72, 14);
                    }
                    swapInst(cur6waBuf, nextBuf);
                    clearInst(cur6waBuf);
                    cur6waBuf = nextBuf;
                    if (g_6waHud) {   // mirror onto 0x07/0x08 windscreen HUD double-buffer
                        const unsigned nextHud = (cur6waHudBuf == k6waHudA) ? k6waHudB : k6waHudA;
                        g_inst = nextHud; g_item = 0;
                        clearInst(nextHud);
                        colour(nextHud, kColour);   // set colour 02 first on 0x07/0x08
                        if (wantNav) {
                            g_xf = true;
                            g_6waLift = lanes.empty() ? 0 : 13;
                            drawManeuver6wa(big, n.hasAngle, n.angle, curExits);
                            if (!lanes.empty()) drawHudLanes(lanes, 86, 112, 98, 70, 1.8, 5.2, 4.6);
                            g_6waLift = 0;
                            g_xf = false;
                            if (sp.limit > 0) drawVectorSpeedSign(16, 49, 12, sp.limit, sp.overspeed);
                            if (effAlert > 0) drawVectorAlert(103, 49, 10);
                        } else {
                            const double cx = (sp.limit > 0 && effAlert > 0) ? 46 : 60;
                            if (sp.limit > 0) drawVectorSpeedSign(cx, 51, 15, sp.limit, sp.overspeed);
                            if (effAlert > 0) drawVectorAlert(sp.limit > 0 ? 78 : 60, 51, 12);
                        }
                        swapInst(cur6waHudBuf, nextHud);
                        clearInst(cur6waHudBuf);
                        cur6waHudBuf = nextHud;
                    }
                    g_inst = kDraw;
                    drawnNav = wantNav; drawn = big; drawnAngle = ang; drawnExits = curExits;
                    drawnLanes = curLanes; drawnSpeed = sp.limit; drawnAlert = effAlert;
                }
                std::string dist = wantNav ? n.distText : "";
                for (size_t i = 0; i < dist.size(); ++i) if (dist[i] == ',') dist[i] = '.';
                if (dist.size() > 4) dist = dist.substr(0, 4);
                std::string unit = wantNav ? unitText(n.unit) : "";
                if (dist != shownDist) { text(k6waDist, dist); shownDist = dist; }
                if (unit != shownUnit) { text(k6waUnit, unit); shownUnit = unit; }
            } else {
                if (wantNav != drawnNav || big != drawn || ang != drawnAngle || curLanes != drawnLanes || curExits != drawnExits) {
                    clearInst(kDraw); g_item = 0x80;
                    if (wantNav) {
                        printf("[cluster] big arrow: type %d (%lld m), next: type %d '%s'\n", big, n.dist, n.type2, n.road2.c_str());
                        colour(kDraw, kColour); lineWidth(kDraw, kLine);
                        g_dy = 0;
                        drawManeuver(big, n.hasAngle, n.angle, curExits);
                    }
                    if (curLanes != drawnLanes) {
                        std::vector<Lane> lanes = parseLanes(curLanes);
                        if (!lanes.empty()) { printf("[cluster] lanes %s\n", curLanes.c_str()); drawLanes(lanes); }
                        else clearInst(kLanes);
                    }
                    drawnNav = wantNav; drawn = big; drawnAngle = ang; drawnLanes = curLanes; drawnExits = curExits;
                }
                std::string cleanRoad = wantNav ? preferStreetName(n.road) : "";
                std::string street = ctext::street(cleanRoad);
                std::string dist = wantNav ? n.distText : "";
                for (size_t i = 0; i < dist.size(); ++i) if (dist[i] == ',') dist[i] = '.';
                if (dist.size() > 5) dist = dist.substr(0, 5);
                std::string unit = wantNav ? unitText(n.unit) : "";
                std::string sh = wantNav ? roadShield(n.road) : "";
                if (wantNav && sh.empty()) sh = roadShield(n.road2);
                char key[40]; snprintf(key, sizeof(key), "%s|%d|%d", sh.c_str(), n.speedLimit, effAlert);
                if (key != shownShield) {
                    if (!sh.empty() || n.speedLimit > 0 || effAlert > 0) {
                        std::vector<uint8_t> rle = rle32(topLine(sh, n.speedLimit, effAlert > 0));
                        printf("[cluster] top-line picture %s (%u bytes)\n", key, (unsigned)rle.size());
                        addBitmap(kIconA, rle); addBitmap(kIconB, rle);
                        visible(kIconA, true); visible(kIconB, true);
                    } else { visible(kIconA, false); visible(kIconB, false); }
                    shownShield = key;
                }
                if (!sh.empty() && wantNav) {
                    std::string st2 = withoutShield(cleanRoad, sh);
                    if (!st2.empty()) street = ctext::street(st2);
                }
                if (street != shownStreet) { streetText(kStreet, street); shownStreet = street; }
                if (dist != shownDist) { text(kDist, dist); shownDist = dist; }
                if (unit != shownUnit) { text(kUnit, unit); shownUnit = unit; }
                if (wantNav && n.dist >= 0 && n.dist < kNear) {
                    const int v = (int)(n.dist * 255 / kNear);
                    if (lastBar < 0 || abs(v - lastBar) >= 4) { bar(v); lastBar = v; }
                    if (!barShown) { visible(kBar, true); barShown = true; }
                } else if (barShown) { visible(kBar, false); barShown = false; lastBar = -1; }
            }
        }
        if (!want && shown) {
            if (!bmw) {
                printf("[cluster] hide\n");
                if (g_mode == kModeHud) {
                    clearInst(g_hud.draw); clearInst(g_hud.other);
                    textUtf16(g_hud.street, std::vector<unsigned>());
                    hudDualText(g_hud.dist, ""); hudDualText(g_hud.unit, "");
                    if (g_hud.mirror6waText) {
                        text(k6waDist, ""); text(k6waUnit, "");
                        visible(k6waDist, false); visible(k6waUnit, false);
                    }
                    hudSubVisible(false);
                    visible(g_hud.street, false); visible(g_hud.dist, false); visible(g_hud.unit, false);
                    visible(g_hud.area, false);
                } else if (g_mode == kMode6wa) {
                    visible(k6waDist, false); visible(k6waUnit, false);
                    clearInst(k6waDrawA); clearInst(k6waDrawB);
                    if (g_6waHud) { clearInst(k6waHudA); clearInst(k6waHudB); }
                    visible(k6waArea, false);
                } else {
                    clearInst(kDraw); text(kStreet, ""); text(kDist, ""); text(kUnit, "");
                    visible(kIconA, false); visible(kIconB, false); clearInst(kLanes); visible(kLanes, false);
                    visible(kBar, false); visible(kArea, false);
                }
            } else printf("[cluster] handing the cluster to the iDrive navigation\n");
            shown = false;
        }
        usleep(100000);
    }
    if (shown && !(nowMs() < g_bmwUntil)) {
        if (g_mode == kModeHud) {
            clearInst(g_hud.draw); clearInst(g_hud.other);
            textUtf16(g_hud.street, std::vector<unsigned>());
            hudDualText(g_hud.dist, ""); hudDualText(g_hud.unit, "");
            if (g_hud.mirror6waText) {
                text(k6waDist, ""); text(k6waUnit, "");
                visible(k6waDist, false); visible(k6waUnit, false);
            }
            hudSubVisible(false);
            visible(g_hud.street, false); visible(g_hud.dist, false); visible(g_hud.unit, false);
            visible(g_hud.area, false);
        } else if (g_mode == kMode6wa) {
            visible(k6waDist, false); visible(k6waUnit, false);
            clearInst(k6waDrawA); clearInst(k6waDrawB);
            if (g_6waHud) { clearInst(k6waHudA); clearInst(k6waHudB); }
            visible(k6waArea, false);
        } else {
            clearInst(kDraw); text(kStreet, ""); text(kDist, ""); text(kUnit, ""); visible(kIconA, false); visible(kIconB, false);
            clearInst(kLanes); visible(kLanes, false); visible(kBar, false); visible(kArea, false);
        }
        usleep(300000);
    }
    printf("[cluster] end\n");
    fflush(stdout);
    _exit(0);
}
