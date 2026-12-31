// Host test of pad_cursor.hpp: the controller's pad as a laptop's touchpad, what the phone gets for it.
//   g++ -Wall -Wextra -Isrc/android_auto/knob src/android_auto/knob/test_pad_cursor_host.cpp -o /tmp/tpc && /tmp/tpc
// SPDX-License-Identifier: GPL-3.0-only
#include "pad_cursor.hpp"
#include "../cursor_shm.h"
#include <string.h>
#include <vector>

using nbt::PadCursor;
static int bad = 0, count = 0;
static void check(const char* what, bool ok) { ++count; if (!ok) { ++bad; printf("FAIL %s\n", what); } }

static bool g_both = false;   // a zoom moves too, for the cars made from now on
struct Ev { int surface, action, index, n, x[2], y[2]; long long at; };
struct Car {
    PadCursor c;
    long long t;
    uint8_t seq;
    std::string all;
    std::vector<Ev> ev;
    Car() : t(100000), seq(0) { if (g_both) c.setup(100, false, false, PadCursor::kBar, true); }
    void take(const std::string& s) {
        all += s;
        for (size_t at = 0; at < s.size();) {
            const size_t e = s.find('\n', at);
            Ev v; memset(&v, 0, sizeof(v));
            const int k = sscanf(s.substr(at, e - at).c_str(), "T %d %d %d %d %d %d %d %d", &v.surface, &v.action, &v.index, &v.n, &v.x[0], &v.y[0], &v.x[1], &v.y[1]);
            check("a whole line", k == 4 + 2 * v.n);
            v.at = t;
            ev.push_back(v);
            at = e + 1;
        }
    }
    void away(int ms) {     // our page goes, nothing arrives meanwhile, and it is back (nbt_knob, cursorPage)
        std::string o; c.hide(o); take(o); t += ms;
        std::string p; c.hide(p); take(p); c.setup(100, false, false, PadCursor::kBar, g_both);
    }
    void wait(int ms) { for (int i = 0; i < ms; i += 20) { t += 20; std::string o; c.tick(t, o); take(o); } }
    static void put(uint8_t* p, int x, int y, int up, int first) { p[0] = (uint8_t)(x >> 8); p[1] = (uint8_t)x; p[2] = (uint8_t)(y >> 8); p[3] = (uint8_t)y; p[4] = (uint8_t)up; p[5] = (uint8_t)first; }
    void msg(int x0, int y0, int x1, int y1, bool first) {
        uint8_t d[13];
        d[0] = ++seq;
        put(d + 1, x0, y0, 0, first); put(d + 7, x1, y1, 0, 0);
        wait(80);
        std::string o; c.feed(d, 13, t, o); take(o);
    }
    void stroke(int xa, int ya, int xb, int yb, int msgs) {   // a finger down, a line; it stays on the pad
        for (int i = 0; i < msgs; ++i) {
            const int n = 2 * msgs - 1, a = 2 * i, b = a + 1;
            msg(xa + (xb - xa) * a / n, ya + (yb - ya) * a / n, xa + (xb - xa) * b / n, ya + (yb - ya) * b / n, i == 0);
        }
    }
    // C43: fingers, phase (1 start, 2 move, 4 end), the pinch's scale
    void gest(int fingers, int phase, int scale) {
        const uint8_t d[11] = { (uint8_t)(fingers < 2 ? 3 : scale > 100 ? 5 : 6), 0, 0, 0, 0, (uint8_t)phase, 0, (uint8_t)(fingers < 2 ? 0 : scale), 0, 0, (uint8_t)fingers };
        std::string o; c.gesture(d, 11, t, o); take(o);
    }
    void zoom(int steps) {   // two fingers apart (> 0) / together
        gest(2, 1, 100);
        double v = 100;
        for (int i = 0; i < abs(steps); ++i) { v = steps > 0 ? v * 1.3 : v / 1.35; gest(2, 2, (int)v); }
        gest(2, 4, (int)v);
    }
    void bytes(const char* hex) {   // a recorded message, 80 ms after the last pair
        uint8_t d[13]; size_t n = 0; unsigned v; int k;
        for (; n < 13 && sscanf(hex, "%x%n", &v, &k) == 1; hex += k) d[n++] = (uint8_t)v;
        wait(40);
        std::string o; if (n == 13) c.feed(d, n, t, o); else c.gesture(d, n, t, o);
        take(o);
    }
    bool push(bool down) { std::string o; const bool r = c.push(down, t, o); take(o); return r; }
    bool turn(int d) { std::string o; const bool r = c.turn(d, t, o); take(o); return r; }
    void key() { std::string o; c.otherKey(t, o); take(o); }
    // every finger put down is lifted, moves only in between, all on the screen
    bool clean() const {
        int fingers = 0, pad = 0;
        for (size_t i = 0; i < ev.size(); ++i) {
            const Ev& e = ev[i];
            for (int k = 0; k < e.n; ++k) if (e.x[k] < 0 || e.y[k] < 0 || e.x[k] >= 1280 || e.y[k] >= 480) return false;
            if (e.surface == 7) {
                if (e.x[0] > 239 || e.y[0] > 239 || fingers) return false;
                if (e.action == 0) { if (pad++) return false; } else if (!pad) return false;
                if (e.action == 1) pad = 0;
                continue;
            }
            if (pad) return false;
            if (e.action == 0) { if (fingers || e.n != 1) return false; fingers = 1; }
            else if (e.action == 5) { if (fingers != 1 || e.n != 2 || e.index != 1) return false; fingers = 2; }
            else if (e.action == 6) { if (fingers != 2 || e.n != 2) return false; fingers = 1; }
            else if (e.action == 1) { if (fingers != 1 || e.n != 1) return false; fingers = 0; }
            else if (e.n != fingers) return false;
        }
        return !fingers && !pad;
    }
};

static double span(const Ev& e) { return sqrt((double)(e.x[1] - e.x[0]) * (e.x[1] - e.x[0]) + (double)(e.y[1] - e.y[0]) * (e.y[1] - e.y[0])); }
// what the phone's two fingers did in all
static double zoomed(const Car& k) {
    double by = 1;
    for (size_t i = 0, a = 0; i < k.ev.size(); ++i) { if (k.ev[i].action == 5) a = i; if (k.ev[i].action == 6) by *= span(k.ev[i]) / span(k.ev[a]); }
    return by;
}
// one step of the zoom, the cursor anywhere: always 27 mm at 200 dpi or more apart, 1.2 times or more, the first finger
// more than a tap's way up or down
static bool oneStep(int dir) {
    for (int at = 0; at < 9; ++at) {
        Car k; k.stroke(1900, 2000, 2100, 2000, 3); k.wait(300);
        for (int i = 0; i < 4 && at != 4; ++i) { k.stroke(2000, 2000, 2000 + (at % 3 - 1) * 1300, 2000 + (at / 3 - 1) * 1300, 3); k.wait(300); }
        k.ev.clear(); k.zoom(dir); k.wait(1000);
        if (k.ev.size() < 5 || !k.clean() || k.ev[1].action != 5) return false;
        double lo = 1e9, hi = 0;
        for (size_t i = 1; i + 1 < k.ev.size(); ++i) { const double v = span(k.ev[i]); if (v < lo) lo = v; if (v > hi) hi = v; }
        const Ev &a = k.ev[1], &z = k.ev[k.ev.size() - 2];
        if (lo < 212 || hi / lo < 1.2 || (dir > 0) != (span(z) > span(a)) || abs(z.y[0] - a.y[0]) < 20) return false;
        if (at == 4 && (abs((z.x[0] + z.x[1]) / 2 - k.c.x()) > 1 || abs((z.y[0] + z.y[1]) / 2 - k.c.y()) > 1)) return false;
    }
    return true;
}

// one gesture of the driver's, from the first finger on the pad to the last one lifted. The end as cars send it: lift() in
// the next message, or never (then the pad is silent)
enum { kGMove, kGTap, kGDrag, kGSlide, kGPinch, kGLate, kGPush, kGTurn, kGestures };
static void lifted(Car& k, bool told) {
    if (told) { uint8_t d[13]; d[0] = ++k.seq; Car::put(d + 1, 0, 0, 1, 1); Car::put(d + 7, 0x0fff, 0x0fff, 0x0f, 3); k.wait(40); std::string o; k.c.feed(d, 13, k.t, o); k.take(o); }
}
static void one(Car& k, int what, bool told, int way) {
    const int dx = way == 0 ? 1 : way == 1 ? -1 : 0, dy = way == 2 ? 1 : way == 3 ? -1 : 0;
    switch (what) {
    case kGMove: k.gest(1, 1, 0); k.stroke(2000, 2000, 2000 + 900 * dx, 2000 + 900 * dy, 4); k.gest(1, 4, 0); lifted(k, told); break;
    case kGDrag: k.gest(1, 1, 0); k.stroke(2000, 2000, 2010, 2010, 1); k.gest(1, 4, 0); lifted(k, told); k.wait(100);
        k.gest(1, 1, 0); k.stroke(2000, 2000, 2000 + 900 * dx, 2000 + 900 * dy, 5); k.gest(1, 4, 0); lifted(k, told); break;
    case kGTap: k.gest(1, 1, 0); k.stroke(2000, 2000, 2010, 2010, 1); k.gest(1, 4, 0); lifted(k, told); break;
    case kGSlide: case kGLate:
        if (what == kGLate) { k.gest(1, 1, 0); k.msg(2000, 2000, 2000 + 30 * dx, 2000 + 30 * dy, true); }   // the second finger later
        k.gest(2, what == kGLate ? 2 : 1, 104);
        for (int i = 0; i < 8; ++i) { k.msg(2000 + 200 * i * dx, 2000 + 200 * i * dy, 2000 + (200 * i + 100) * dx, 2000 + (200 * i + 100) * dy, i == 0 && what != kGLate); if (what == kGLate && i == 1) k.gest(1, 4, 0); k.gest(2, 2, 104 + i); }
        k.gest(2, 4, 110); k.gest(1, 1, 0); k.msg(2000, 2000, 2005, 2000, true); k.gest(1, 4, 0); lifted(k, told); break;   // one finger a moment longer
    case kGPinch: k.gest(2, 1, 100);
        for (int i = 0; i < 8; ++i) { k.msg(2000 + 30 * i, 2000, 2015 + 30 * i, 2000, i == 0); k.gest(2, 2, way % 2 ? 100 - 7 * i : 100 + 18 * i); }
        k.gest(2, 4, 100); lifted(k, told); break;
    case kGPush: k.push(true); k.wait(80); k.push(false); break;
    case kGTurn: k.turn(way % 2 ? -1 : 1); break;
    }
}
// what the phone got: a tap, a drag, a pinch or nothing
struct Got { int taps, drags, pinches, dx, dy; };
static Got got(const Car& k) {
    Got g = { 0, 0, 0, 0, 0 };
    bool two = false; int x = 0, y = 0;
    for (size_t i = 0; i < k.ev.size(); ++i) {
        const Ev& e = k.ev[i];
        if (e.action == 0) { x = e.x[0]; y = e.y[0]; two = false; }
        if (e.action == 5) two = true;
        if (e.action != 1) continue;
        const int far = abs(e.x[0] - x) + abs(e.y[0] - y);
        if (two) ++g.pinches; else if (far < 30) ++g.taps; else { ++g.drags; g.dx += e.x[0] - x; g.dy += e.y[0] - y; }
    }
    return g;
}
static bool as(int what, int way, const Got& g) {
    const bool dir = way == 0 ? g.dx > 40 : way == 1 ? g.dx < -40 : way == 2 ? g.dy < -40 : g.dy > 40;
    switch (what) {
    case kGMove: case kGTurn: return !g.taps && !g.drags && !g.pinches;
    case kGTap: case kGPush: return g.taps == 1 && !g.drags && !g.pinches;
    case kGDrag: return !g.taps && g.drags == 1 && !g.pinches && dir;
    case kGSlide: case kGLate: return !g.taps && g.drags == 1 && !g.pinches && dir;
    default: return !g.taps && !g.drags && g.pinches > 0;
    }
}

// the strokes that an app could take for a click: one finger less than 85 px from where it came down (a drag of one finger on
// the pad: 44), two fingers less than 20 px up or down. taps: those that are meant to be one
static int ghosts(const Car& k, int taps, int least) {
    int n = 0; double far = 0; int x = 0, y = 0, up = 0; bool two = false;
    for (size_t i = 0; i < k.ev.size(); ++i) {
        const Ev& e = k.ev[i];
        if (e.surface != 3) continue;
        if (e.action == 0) { x = e.x[0]; y = e.y[0]; far = 0; up = 0; two = false; }
        if (e.action == 5) two = true;
        const double d = sqrt((double)(e.x[0] - x) * (e.x[0] - x) + (double)(e.y[0] - y) * (e.y[0] - y));
        if (d > far) far = d;
        if (abs(e.y[0] - y) > up) up = abs(e.y[0] - y);
        if (e.action == 1 && (two ? up < 20 : far < least)) ++n;
    }
    return n > taps ? n - taps : 0;
}
// each of two fingers for itself: less than 85 px from where it came down and still on the same tile is a click (the app
// menu, car 2026-12-30)
static int near85(const Car& k) {
    int n = 0, x[2] = { 0, 0 }, y[2] = { 0, 0 }, lx[2] = { 0, 0 }, ly[2] = { 0, 0 }; double far[2] = { 0, 0 }; bool two = false;
    for (size_t i = 0; i < k.ev.size(); ++i) {
        const Ev& e = k.ev[i];
        if (e.action == 0) { x[0] = lx[0] = e.x[0]; y[0] = ly[0] = e.y[0]; far[0] = 0; two = false; continue; }
        if (e.action == 5) { x[1] = lx[1] = e.x[1]; y[1] = ly[1] = e.y[1]; far[1] = 0; two = true; continue; }
        for (int f = 0; f < e.n; ++f) { const double d = sqrt((double)(e.x[f] - x[f]) * (e.x[f] - x[f]) + (double)(e.y[f] - y[f]) * (e.y[f] - y[f])); if (d > far[f]) far[f] = d; lx[f] = e.x[f]; ly[f] = e.y[f]; }
        if (e.action == 1 && two) { bool c = false; for (int f = 0; f < 2; ++f) c = c || (far[f] < 85 && lx[f] / 210 == x[f] / 210 && ly[f] / 210 == y[f] / 210); n += c; }
    }
    return n;
}
// the way the phone's finger went while it was down, all its touches added up, and its longest step in 20 ms
struct Way { double x, y, step; int downs, moves; };
static Way wayOf(const Car& k) {
    Way w = { 0, 0, 0, 0, 0 };
    for (size_t i = 0; i < k.ev.size(); ++i) {
        if (k.ev[i].action == 0) { ++w.downs; continue; }
        const double dx = k.ev[i].x[0] - k.ev[i - 1].x[0], dy = k.ev[i].y[0] - k.ev[i - 1].y[0], n = sqrt(dx * dx + dy * dy);
        w.x += dx; w.y += dy; w.moves += k.ev[i].action == 2;
        if (n > w.step) w.step = n;
    }
    return w;
}

// what an app makes of one finger's strokes: a map with buttons along all four edges (Waze), a list or a grid that scrolls
// up and down, a row of tiles that goes sideways. As Android does it: a finger that comes down on something presses it; more
// than the slop the way the view scrolls and it is the view's; leaving the thing lets go of it; lifted on it is a click.
// Lifted while it moves, a list runs on (a fling)
enum { kMap, kList, kGrid, kRow, kViews };
struct App { double x, y, fling; int clicks, dead; };      // how far it went; the strokes that did nothing as they began on a button
static App app(const Car& k, int view) {
    App a = { 0, 0, 0, 0, 0 };
    int x0 = 0, y0 = 0; bool taken = false, pressed = false, button = false;
    size_t down = 0;
    for (size_t i = 0; i < k.ev.size(); ++i) {
        const Ev& e = k.ev[i]; const int x = e.x[0], y = e.y[0];
        if (e.action == 0) {
            x0 = x; y0 = y; down = i; taken = false; pressed = true;
            button = view == kMap && (x < 215 || x >= 1180 || y < 90 || y >= 400);
            if (view == kMap && i + 1 < k.ev.size() && k.ev[i + 1].action == 5) { const int u = k.ev[i + 1].x[1], w = k.ev[i + 1].y[1]; button = button || u < 215 || u >= 1180 || w < 90 || w >= 400; }
            a.dead += button; if (view == kMap && !button) pressed = false;
            continue;
        }
        const int px = k.ev[i - 1].x[0], py = k.ev[i - 1].y[0], w = view == kList ? 1280 : 210, h = view == kList ? 90 : 210;
        if (e.action == 2) {
            if (pressed && view != kMap && (x / w != x0 / w || y / h != y0 / h)) pressed = false;
            if (button) continue;
            const bool was = taken;
            if (abs(y - y0) > 16 && view != kRow) taken = true;
            if (abs(x - x0) > 16 && (view == kRow || view == kMap)) taken = true;
            if (taken) { pressed = false; if (view == kRow || view == kMap) a.x += x - (was ? px : x0); if (view != kRow) a.y += y - (was ? py : y0); }
        }
        if (e.action == 1) {
            a.clicks += pressed;
            size_t l = i - 1; while (l > down && k.ev[l].action != 2) --l;   // the last move: with two, the other one is lifted before
            size_t m = l; while (m > down && k.ev[m].at > e.at - 100) --m;
            if (taken && view != kMap && e.at - k.ev[l].at < 40 && l > down) {
                const double ms = (double)(e.at - k.ev[m].at) < 20 ? 20 : (double)(e.at - k.ev[m].at);
                const double v = (view == kRow ? k.ev[l].x[0] - k.ev[m].x[0] : k.ev[l].y[0] - k.ev[m].y[0]) / ms;
                if (fabs(v) > 0.05) a.fling += fabs(v) * 300;
            }
        }
    }
    return a;
}

// anything at any time: gestures with messages lost, odd or late, taps, the knob, the page gone meanwhile, late ticks.
// Every finger is lifted again, in order and on the picture, and two fingers never tap
static unsigned g_rnd = 1;
static int any(int a, int b) { g_rnd ^= g_rnd << 13; g_rnd ^= g_rnd >> 17; g_rnd ^= g_rnd << 5; return a + (int)(g_rnd % (unsigned)(b - a + 1)); }
static bool anything(unsigned seed) {
    g_rnd = seed * 2654435761u + 1; for (int i = 0; i < 5; ++i) any(0, 1);
    Car k; int x = any(0, 4000), y = any(0, 4000);
    for (int ep = 0; ep < 14; ++ep) {
        const int kind = any(0, 9), fingers = kind < 6 ? 2 : 1, msgs = any(1, 16), vs = any(0, 2) ? 0 : any(-20, 30);
        int vx = any(-300, 300), vy = any(-300, 300), s = 100;
        if (!any(0, 3)) vx = vy = 0;
        if (kind == 9) { if (any(0, 1)) { k.push(true); k.wait(20 * any(0, 30)); k.push(false); } else if (any(0, 1)) k.turn(any(-2, 2)); else k.wait(20 * any(0, 400)); continue; }
        for (int m = 0; m < msgs; ++m) {
            k.wait(80);
            if (!any(0, 9)) { x = any(0, 4000); y = any(0, 4000); }
            const int x0 = x, y0 = y; x += vx; y += vy;
            if (x < 0 || x > 4000) { vx = -vx; x = x < 0 ? 0 : 4000; } if (y < 0 || y > 4000) { vy = -vy; y = y < 0 ? 0 : 4000; }
            s += vs; if (s < 1) s = 1; if (s > 254) s = 254;
            if (any(0, 14)) { k.t -= 80; k.msg(x0, y0, x, y, m == 0); }
            const int odd = any(0, 19), phase = odd == 3 ? 4 : odd == 4 || !m ? 1 : 2;
            if (odd == 2 || fingers == 1) k.gest(1, fingers == 1 ? phase : any(1, 4), 0); else if (odd != 5) k.gest(2, phase, odd == 1 ? any(0, 255) : s);
            if (!any(0, 60)) k.away(any(0, 1) ? any(0, 3000) : 0);
            if (!any(0, 50)) for (int i = any(5, 120); i--;) { k.msg(x, y, x, y, false); if (fingers == 2) k.gest(2, 2, s); }
            if (!any(0, 30)) k.t += any(0, 400);
            if (!any(0, 40)) { k.push(true); k.wait(20); k.push(false); }
        }
        if (any(0, 5)) { if (any(0, 3)) k.gest(fingers, 4, fingers == 2 ? s : 0); if (any(0, 9)) lifted(k, true); }
        k.wait(20 * any(0, 60));
    }
    k.wait(12000);
    return k.clean() && !k.c.pressed() && !k.c.visible();
}
int main() {
    for (int both = 0; both < 2; ++both) {   // two fingers in every direction, the cursor anywhere, slow to fast, short to the whole pad, over each of the views
        static const char* const view[] = { "map", "list", "grid", "row" };
        static const char* const dir[] = { "right", "left", "up", "down" };
        g_both = both != 0;
        for (int v = 0; v < kViews; ++v) for (int way = 0; way < 4; ++way) {
            int all = 0, clicks = 0, dead = 0, little = 0, far = 0, across = 0; double fling = 0;
            for (int at = 0; at < 25; ++at) for (int units = 600; units <= 3000; units += 600) for (int msgs = 3; msgs <= 12; msgs += 3) {
                Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(300);
                for (int i = 0; i < 4 && at != 12; ++i) { k.stroke(2000, 2000, 2000 + (at % 5 - 2) * (i < 2 ? 700 : 300), 2000 + (at / 5 - 2) * (i < 2 ? 350 : 150), 3); k.wait(300); }
                k.wait(500); k.ev.clear(); k.gest(2, 1, 100);
                const int dx = way == 0 ? 1 : way == 1 ? -1 : 0, dy = way == 2 ? 1 : way == 3 ? -1 : 0, n = 2 * msgs - 1;
                for (int i = 0; i < msgs; ++i) { const int a = units * 2 * i / n - units / 2, b = units * (2 * i + 1) / n - units / 2; k.msg(2000 + a * dx, 2000 + a * dy, 2000 + b * dx, 2000 + b * dy, i == 0); k.gest(2, 2, 101); }
                k.gest(2, 4, 101); lifted(k, true); k.wait(1500);
                const App g = app(k, v);
                const double speed = units / (double)n, px = units * (0.12 + 0.20 * (speed < 60 ? 0 : speed > 360 ? 1 : (speed - 60) / 300)), want = px < 90 ? 90 : px;
                const bool goes = v == kMap || (v == kRow ? way < 2 : way >= 2);
                const double along = way < 2 ? g.x * dx : -g.y * dy, side = way < 2 ? g.y : g.x;
                ++all; clicks += g.clicks > 0; dead += g.dead > 0; fling += g.fling;
                if (goes) { little += along < want * 0.8 - 30; far += along > want * 1.1 + 45; }
                across += fabs(side) > 20 || (!goes && fabs(along) > 20);
            }
            char t[200]; snprintf(t, sizeof(t), "%s%s, two fingers %s: %d slides, clicked %d, on a button %d, too little %d, too far %d, sideways %d, runs on by %.0f px", both ? "undecided: " : "", view[v], dir[way], all, clicks, dead, little, far, across, fling / all);
            check(t, !clicks && !dead && !little && !far && !across);
            printf("%s\n", t);
        }
    }
    for (int both = 0; both < 2; ++both) {   // two fingers never click: the cursor in the middle, at the edges and in the corners, slides and pinches of all lengths
        int bad1 = 0, bad2 = 0, bad3 = 0, all = 0;
        g_both = both != 0;
        for (int at = 0; at < 9; ++at) for (int way = 0; way < 4; ++way) for (int msgs = 2; msgs <= 9; ++msgs) for (int size = 1; size <= 8; ++size) for (int kind = 0; kind < 3; ++kind) {
            Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(300);
            for (int i = 0; i < 4 && at != 4; ++i) { k.stroke(2000, 2000, 2000 + (at % 3 - 1) * 1300, 2000 + (at / 3 - 1) * 1300, 3); k.wait(300); }
            k.wait(500); k.ev.clear(); k.gest(2, 1, 100);
            const int dx = way == 0 ? 1 : way == 1 ? -1 : 0, dy = way == 2 ? 1 : way == 3 ? -1 : 0, n = 2 * msgs - 1, units = kind == 1 ? 100 : 350 * size;
            for (int i = 0; i < msgs; ++i) {
                const int a = units * 2 * i / n - units / 2, b = units * (2 * i + 1) / n - units / 2;
                k.msg(2000 + a * dx, 2000 + a * dy, 2000 + b * dx, 2000 + b * dy, i == 0);
                k.gest(2, 2, kind == 0 ? 101 : way % 2 ? 100 - 9 * size * (i + 1) / msgs : 100 + 20 * size * (i + 1) / msgs);   // kind 2: both at once
            }
            k.gest(2, 4, 101); lifted(k, true); k.wait(3000);
            ++all; const int g = ghosts(k, 0, 85); (kind == 0 ? bad1 : kind == 1 ? bad2 : bad3) += g > 0;
            if (!k.clean()) ++bad3;
        }
        printf("two fingers, %d gestures with a click of their own: slides %d, pinches %d, both at once %d\n", all, bad1, bad2, bad3);
        check("two fingers slide: never a click", !bad1); check("two fingers pinch: never a click", !bad2); check("both at once: never a click", !bad3);
    }
    g_both = true;
    for (int s = 40; s <= 250; s += s < 100 ? 5 : 10) for (int late = 0; late < 2; ++late) {      // undecided: the zoom the fingers asked for
        if (s > 70 && s < 145) continue;
        Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear(); k.gest(2, 1, 100);
        for (int i = 1; i <= 6; ++i) { const int w = late ? 80 * i : 0; k.msg(2000 + w - 40 * late, 2000, 2000 + w, 2000, i == 1); k.gest(2, 2, 100 + (s - 100) * i / 6); }
        k.wait(200); k.gest(2, 4, s); lifted(k, true); k.wait(1500);
        const double f = s / 100.0, want = pow(f > 1 ? f / 1.1 : f * 1.1, 1.62), got = zoomed(k);
        char t[120]; snprintf(t, sizeof(t), "undecided: fingers %.2f, zoom %.2f of %.2f", f, got, want);
        check(t, k.clean() && fabs(log(got / want)) < 0.30);
        if (!late && s % 50 == 0) printf("%s\n", t);
    }
    for (int a = 0; a < kGestures; ++a) for (int b = 0; b < kGestures; ++b) for (int way = 0; way < 4; ++way) for (int gap = 0; gap <= 1200; gap += 300) {
        Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000);
        one(k, a, true, (way + 1) % 4); k.wait(gap); one(k, b, true, way); k.wait(7000);
        check("undecided: every finger is lifted, whatever comes after what", k.clean() && !k.c.pressed() && !k.c.visible());
    }
    {   // slides whose fingers drift apart or together meanwhile: one finger on the phone; so far apart that it is a zoom: each of the two up or down more than a tap
        static const int len[] = { 300, 500, 800, 1400, 2400 }; int n = 0, all = 0, sl = 0, few = 0;
        for (int way = 0; way < 4; ++way) for (int u = 0; u < 5; ++u) for (int m = 2; m <= 12; m += 5) for (int sc = 78; sc <= 134; sc += 8) for (int at = 0; at < 9; at += 2) {
            Car k; k.stroke(2000, 2000, 2000 + (at % 3 - 1) * 1500, 2000 + (at / 3 - 1) * 900, 4); k.wait(700); k.ev.clear(); k.gest(2, 1, 100);
            const int dx = way == 0 ? 1 : way == 1 ? -1 : 0, dy = way == 2 ? 1 : way == 3 ? -1 : 0, q = 2 * m - 1;
            for (int i = 0; i < m; ++i) { const int a = len[u] * 2 * i / q - len[u] / 2, b = len[u] * (2 * i + 1) / q - len[u] / 2; k.msg(2000 + a * dx, 2000 + a * dy, 2000 + b * dx, 2000 + b * dy, i == 0); k.gest(2, 2, 100 + (sc - 100) * (i + 1) / m); }
            k.gest(2, 4, sc); lifted(k, true); k.wait(1500); ++all;
            bool two = false; double up[2] = { 99, 99 }; int y0[2] = { 0, 0 };
            for (size_t e = 0; e < k.ev.size(); ++e) {
                const Ev& v = k.ev[e];
                if (v.action == 5) { two = true; up[0] = up[1] = 0; y0[0] = v.y[0]; y0[1] = v.y[1]; }
                if (two && v.n == 2) for (int f = 0; f < 2; ++f) if (abs(v.y[f] - y0[f]) > up[f]) up[f] = abs(v.y[f] - y0[f]);
                if (v.action == 6) few += up[0] < 22 || up[1] < 22;
            }
            const double off = 100 * fabs(log(sc / 100.0)); const bool slides = off < 22 && len[u] >= 23 * off;
            sl += slides; n += !k.clean() || (slides && (two || near85(k) > 0));
        }
        printf("undecided: %d slides with a drift, %d of them slides: %d with two fingers or a click; zooms with a finger too still: %d\n", all, sl, n, few);
        check("undecided: a slide is one finger and no click", !n && sl > 1000); check("undecided: a zoom's fingers are no taps", !few);
    }
    {   // two fingers on the phone soon after they move on the pad
        Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear(); k.gest(2, 1, 100); const long long t0 = k.t;
        for (int i = 1; i <= 7; ++i) { k.msg(2000, 2000, 2000, 2000, i == 1); k.gest(2, 2, 100 + 60 * i / 7); }
        check("undecided: two fingers within 260 ms of a pinch", !k.ev.empty() && k.ev[0].at - t0 <= 260);
    }
    for (int both = 0; both < 2; ++both) for (int kind = 0; kind < 4; ++kind) for (int way = 0; way < 4; ++way) {   // shown pressed without a gap, no push meanwhile
        g_both = both != 0;
        Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.gest(2, 1, 100);
        const int dx = way == 0 ? 1 : way == 1 ? -1 : 0, dy = way == 2 ? 1 : way == 3 ? -1 : 0;
        int ups = 0; bool was = k.c.pressed();
        for (int i = 0; i < 24; ++i) {
            const int a = kind == 1 ? 0 : 130 * i, sc = kind == 0 ? 101 : way % 2 ? 100 - 65 * (i + 1) / 24 : 100 + 140 * (i + 1) / 24;
            uint8_t d[13]; d[0] = ++k.seq; const int x0 = 1000 + dx * a / 2 + (dx < 0) * 2000, y0 = 1000 + dy * a / 2 + (dy < 0) * 2000;
            Car::put(d + 1, x0, y0, 0, i == 0); Car::put(d + 7, x0 + dx * 32, y0 + dy * 32, 0, 0);
            for (int t = 0; t < 4; ++t) { k.wait(20); ups += !was && k.c.pressed(); was = k.c.pressed(); }
            std::string o; k.c.feed(d, 13, k.t, o); k.take(o); k.gest(2, 2, sc);
            if (kind == 3 && i == 12) { const bool a1 = k.push(true), a2 = k.push(false); check("a push while two fingers scroll or zoom is nothing", a1 && a2); }
        }
        check("pressed at the end of it", k.c.pressed());
        k.gest(2, 4, 100); const bool a1 = k.push(true), a2 = k.push(false); check("... and right after", a1 && a2);
        lifted(k, true);
        for (int t = 0; t < 75; ++t) { k.wait(20); ups += !was && k.c.pressed(); was = k.c.pressed(); }
        check("the cursor is shown pressed once, without a gap", ups == 1 && !k.c.pressed() && k.clean());
        k.ev.clear(); check("a push works again", k.push(true) && k.push(false) && k.ev.size() == 2 && k.clean());
    }
    // one of the two lost for a moment (close to each other), as an end and as one finger that is new: the same slide, the same zoom
    for (int both = 0; both < 2; ++both) for (int how = 0; how < 3; ++how) for (int pinch = 0; pinch < 2; ++pinch) for (int gap = 1; gap <= 2; ++gap) {
        g_both = both != 0;
        Car a, b; Car* c[2] = { &a, &b }; int ups[2] = { 0, 0 };
        for (int j = 0; j < 2; ++j) {
            Car& k = *c[j]; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear(); k.gest(2, 1, 100); bool was = false;
            for (int i = 0; i < 12; ++i) {
                const int w = pinch ? 0 : 60 * i; k.msg(1500 + w, 2000, 1500 + w + (pinch ? 0 : 30), 2000, i == 0);
                if (j && i >= 6 && i < 6 + gap) { if (i == 6) { if (how) k.gest(2, 4, 100); if (how != 1) k.gest(1, 1, 0); } }
                else k.gest(2, 2, pinch ? 100 + 8 * (i + 1) - (j && how && i >= 6 + gap ? 8 * (6 + gap) : 0) : 101);
                ups[j] += !was && k.c.pressed(); was = k.c.pressed();
            }
            k.gest(2, 4, 100); lifted(k, true); k.wait(1500);
        }
        const Way p = wayOf(a), q = wayOf(b);
        if (!pinch) check("a finger lost for a moment: the same slide", a.clean() && b.clean() && fabs(p.x - q.x) < 25 && ups[1] == 1 && !near85(b));
        else check("a finger lost for a moment: the same zoom", b.clean() && fabs(log(zoomed(a) / zoomed(b))) < 0.35 && ups[1] == 1);
        if (pinch ? fabs(log(zoomed(a) / zoomed(b))) >= 0.30 || ups[1] != 1 : fabs(p.x - q.x) >= 25 || ups[1] != 1) printf("lost: both %d how %d pinch %d gap %d: way %.0f %.0f zoom %.2f %.2f ups %d\n", both, how, pinch, gap, p.x, q.x, zoomed(a), zoomed(b), ups[1]);
    }
    g_both = false;
    for (int share = 5; share <= 10; ++share) for (int s = 0; s < 2; ++s) {   // one finger stays, the other goes far away from it: a slide at first, a zoom in the end
        Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear(); k.gest(2, 1, 100);
        for (int i = 1; i <= 8; ++i) { const int w = 13 * share * i; k.msg(1000 + w - 6 * share, 1000 + w - 6 * share, 1000 + w, 1000 + w, i == 1); k.gest(2, 2, s ? 100 + 80 * (i - 1) / 7 : 100 - 50 * (i - 1) / 7); }
        k.wait(200); k.gest(2, 4, 100); lifted(k, true); k.wait(1500);
        const double got = zoomed(k); check("a slide that was a pinch still zooms", k.clean() && (s ? got > 1.5 : got < 0.67));
    }
    // tap and drag: the content goes exactly as far as the cursor, in steps as small as 80 ms of the pad allow
    for (int way = 0; way < 4; ++way) for (int units = 700; units <= 2100; units += 700) {
        const int dx = way == 0 ? 1 : way == 1 ? -1 : 0, dy = way == 2 ? 1 : way == 3 ? -1 : 0, x0 = 2000 - dx * units / 2, y0 = 2000 - dy * units / 2;
        Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.stroke(2000, 2000, 2010, 2010, 1); lifted(k, true); k.wait(80);
        const int x = k.c.x(), y = k.c.y(); k.ev.clear();
        k.stroke(x0, y0, x0 + dx * units, y0 + dy * units, 6); lifted(k, true); k.wait(300);
        const Way w = wayOf(k);
        check("a drag: one finger, down at the cursor", w.downs == 1 && k.clean() && abs(k.ev[0].x[0] - x) <= 1 && abs(k.ev[0].y[0] - y) <= 1);
        check("... as far as the cursor went", fabs(w.x - (k.c.x() - x)) <= 1 && fabs(w.y - (k.c.y() - y)) <= 1);
        check("... smooth", w.moves >= 10 && w.step < 45); if (w.moves < 10 || w.step >= 45) printf("way %d units %d: %d moves, longest %.0f\n", way, units, w.moves, w.step);
    }
    check("sensitivity: half, as it was, twice", PadCursor::speedOf(0) == 50 && PadCursor::speedOf(50) == 100 && PadCursor::speedOf(100) == 200 && PadCursor::speedOf(-9) == 50 && PadCursor::speedOf(999) == 200);
    for (int percent = 0; percent <= 100; percent += 10) {
        Car a, b; b.c.setup(PadCursor::speedOf(percent), false, false);
        a.stroke(1500, 2000, 2300, 2000, 6); b.stroke(1500, 2000, 2300, 2000, 6);
        check("sensitivity: the cursor goes by as much", fabs((b.c.x() - 640) - (a.c.x() - 640) * PadCursor::speedOf(percent) / 100.0) <= 2);
        for (int way = 0; way < 4; ++way) for (int v = 0; v < kViews; ++v) for (int msgs = 3; msgs <= 9; msgs += 3) {
            Car k; k.c.setup(PadCursor::speedOf(percent), false, false); k.stroke(1500, 2000, 1900, 2000, 3); k.wait(800); k.ev.clear(); k.gest(2, 1, 100);
            const int dx = way == 0 ? 1 : way == 1 ? -1 : 0, dy = way == 2 ? 1 : way == 3 ? -1 : 0, n = 2 * msgs - 1;
            for (int i = 0; i < msgs; ++i) { const int p = 4000 * i / n - 1000, q = 2000 * (2 * i + 1) / n - 1000; k.msg(2000 + p * dx, 2000 + p * dy, 2000 + q * dx, 2000 + q * dy, i == 0); k.gest(2, 2, 101); }
            k.gest(2, 4, 101); lifted(k, true); k.wait(2000);
            const App g = app(k, v);
            check("sensitivity: no click, no button", !g.clicks && !g.dead && k.clean());
        }
    }
    {   // half the picture's height and width with the cursor = half of it on the phone
        Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.stroke(2000, 2000, 2010, 2010, 1); lifted(k, true); k.wait(80); k.ev.clear();
        const int y = k.c.y(); int at = 1200; k.msg(2000, at, 2000, at + 60, true);
        while (y - k.c.y() < 230 && at < 4000) { at += 60; k.msg(2000, at, 2000, at + 30, false); }
        k.wait(100); const Way w = wayOf(k); check("half the height is half the height", fabs(-w.y - (y - k.c.y())) <= 1 && -w.y >= 225); }
    // two fingers: the whole way of the fingers, over the picture's edges too, by the gain of their speed
    for (int way = 0; way < 4; ++way) for (int msgs = 4; msgs <= 12; msgs += 4) {
        const int dx = way == 0 ? 1 : way == 1 ? -1 : 0, dy = way == 2 ? 1 : way == 3 ? -1 : 0, units = 2400;
        Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear(); k.gest(2, 1, 100);
        for (int i = 0; i < msgs; ++i) { const int n = 2 * msgs - 1, a = units * 2 * i / n - units / 2, b = units * (2 * i + 1) / n - units / 2; k.msg(2000 + a * dx, 2000 + a * dy, 2000 + b * dx, 2000 + b * dy, i == 0); k.gest(2, 2, 101); }
        k.gest(2, 4, 101); lifted(k, true); k.wait(400);
        const Way w = wayOf(k); const double along = w.x * dx - w.y * dy, v = units / (2.0 * msgs - 1), g = 0.12 + 0.20 * (v < 60 ? 0 : v > 360 ? 1 : (v - 60) / 300);
        char t[120]; snprintf(t, sizeof(t), "two fingers, way %d, %d messages: %.0f of %.0f px, %d touches, longest step %.0f", way, msgs, along, units * g, w.downs, w.step);
        check(t, (along > units * g - 55 || along > units * g * 0.85) && along < units * g + 45 && w.step < 80 && k.clean());     // 80: the fastest, 740 px in 0.28 s, 53 a step and what the edge held up
        if (way == 0 || way == 2) printf("%s\n", t);
    }
    // every gesture, every direction, after every other one: each does its own and nothing else
    for (int told = 0; told < 2; ++told) for (int a = 0; a < kGestures; ++a) for (int b = 0; b < kGestures; ++b) for (int way = 0; way < 4; ++way) {
        Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000);
        one(k, a, told != 0, (way + 1) % 4); k.wait(1300);
        if (!k.c.visible()) { k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); }
        k.ev.clear(); const int x = k.c.x(), y = k.c.y();
        one(k, b, told != 0, way); k.wait(1500);
        const bool still = b == kGMove || b == kGDrag || b == kGTurn || (k.c.x() == x && k.c.y() == y);
        char t[80]; snprintf(t, sizeof(t), "gesture %d after %d, way %d, lift %s", b, a, way, told ? "told" : "lost");
        const Got g = got(k);
        check(t, as(b, way, g) && still && k.clean());
        if (!as(b, way, g) || !still || !k.clean()) printf("   taps %d drags %d pinches %d by %d,%d still %d clean %d\n", g.taps, g.drags, g.pinches, g.dx, g.dy, still, k.clean());
    }
    // at once after each other: whatever comes of it, no tap but by a tap or a push, every finger lifted
    for (int gap = 0; gap <= 400; gap += 80) for (int a = 0; a < kGestures; ++a) for (int b = 0; b < kGestures; ++b) {
        Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear();
        one(k, a, true, 2); k.wait(gap); one(k, b, true, 0); k.wait(1500);
        const int may = (a == kGTap || a == kGPush) + (b == kGTap || b == kGPush);
        char t[80]; snprintf(t, sizeof(t), "gesture %d, %d ms, gesture %d: no tap of its own", a, gap, b);
        check(t, got(k).taps <= may && k.clean());
        check("... nor something short enough to be one", !ghosts(k, may, 44));
    }
    {   // the F36, 2026-12-29: the second finger later; the end of the first one's drag (03 .. 04) comes in the middle
        static const char* const rec[] = { "03 07 ff 07 ff 01 00 00 00 00 01", "05 00 00 00 00 02 00 6c 00 00 02", "06 03 70 08 f8 00 01 03 78 09 18 00 00", "07 03 58 09 a0 00 00 03 40 0a 10 00 00",
            "03 07 ff 07 ff 04 00 00 00 00 01", "05 00 00 00 00 02 00 73 00 00 02", "09 03 18 0b 38 00 00 02 f0 0b 90 00 00", "05 00 00 00 00 02 00 78 00 00 02", "0a 02 e8 0b 90 00 00 02 e0 0b b0 00 00",
            "05 00 00 00 00 02 00 7e 00 00 02", "0b 02 b0 0b f0 00 00 02 a0 0c 10 00 00", "05 00 00 00 00 02 00 82 00 00 02", "0c 02 a0 0c 28 00 00 02 98 0c 58 00 00", "0d 02 a0 0c 88 00 00 02 a8 0c c0 00 00",
            "0e 02 c0 0d 08 00 00 02 b0 0d 00 00 00", "05 00 00 00 00 04 00 77 00 00 02" };
        Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear();
        for (size_t i = 0; i < sizeof(rec) / sizeof(rec[0]); ++i) k.bytes(rec[i]);
        k.wait(800); const Got g = got(k);
        check("the F36's slide: one drag", g.drags == 1 && !g.taps && !g.pinches && g.dy < -80 && k.clean());
    }
    {   static const char* const rec[] = { "03 07 ff 07 ff 01 00 00 00 00 01", "05 00 00 00 00 02 00 6a 00 00 02", "07 08 70 0a e8 00 01 08 c0 0b 78 00 00", "05 00 00 00 00 02 01 79 00 00 02", "08 08 f0 0b d0 00 00 09 38 0c 30 00 00",
            "03 07 ff 07 ff 04 00 00 00 00 01", "05 00 00 00 00 02 00 8d 00 00 02", "0a 09 78 0d 18 00 00 09 88 0d 48 00 00", "05 00 00 00 00 02 00 93 00 00 02", "0b 09 90 0d 70 00 00 09 c0 0d c0 00 00", "05 00 00 00 00 02 00 9d 00 00 02",
            "0c 09 f0 0e 28 00 00 0a 18 0e 60 00 00", "05 00 00 00 00 02 00 a3 00 00 02", "0d 0a 38 0e 88 00 00 0a 48 0e 90 00 00", "05 00 00 00 00 02 00 ad 00 00 02", "03 07 ff 07 ff 04 00 00 00 00 01", "05 00 00 00 00 04 00 ad 00 00 02" };
        Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear();
        for (size_t i = 0; i < sizeof(rec) / sizeof(rec[0]); ++i) k.bytes(rec[i]);
        k.wait(1000); const Got g = got(k);
        check("the F36's pinch (was a scroll of 24 px)", g.pinches > 0 && !g.drags && !g.taps && k.clean());
        double by = 1; for (size_t i = 0, a = 0; i < k.ev.size(); ++i) { if (k.ev[i].action == 5) a = i; if (k.ev[i].action == 6) by *= span(k.ev[i]) / span(k.ev[a]); }
        check("... and one that is felt: twice or more", by >= 2); printf("the F36's pinch of 1.63 zooms %.2f times\n", by);
    }
    {   Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear();
        one(k, kGTap, true, 0); k.wait(100); k.gest(1, 1, 0); k.stroke(2000, 2000, 2700, 2700, 4); check("tap, drag: held", k.c.pressed());
        for (int i = 0; i < 6; ++i) k.msg(2700, 2700, 2701, 2700, false);
        check("... while the finger lies still", k.c.pressed()); k.push(true); k.push(false); k.wait(900); check("... and a push takes it over, one finger in all", k.clean()); }
    // the knob turned: whatever the pad was doing, no finger on the screen, the turn is the phone's
    for (int late = 0; late < 5; ++late) {
        Car k; k.stroke(1500, 2000, 2000, 2300, 3); k.wait(400); k.ev.clear();
        bool phone = true;
        if (late == 1) k.stroke(2000, 1500, 2010, 1510, 1);              // turned with a finger on the pad
        if (late == 2) { k.stroke(2000, 1500, 2010, 1510, 1); k.wait(260); }   // just lifted: it took hold of the knob
        if (late == 3) { k.gest(2, 1, 100); k.msg(2000, 2000, 2005, 2000, true); }
        for (int i = 0; i < 6; ++i) { phone = phone && !k.turn(i % 2 ? -3 : 2); if (late == 4) k.stroke(2000, 1500, 2010, 1510, 1); if (late == 3) k.gest(2, 2, 160); k.wait(100); }
        k.stroke(2000, 1500, 2010, 1510, 1); k.wait(600);
        check("turned: never a tap, never a finger", phone && k.ev.empty() && !k.c.visible());
    }
    {   Car k; k.stroke(1500, 2000, 2000, 2300, 3); k.push(true); k.ev.clear(); check("turned while pushed: swallowed", k.turn(1) && k.ev.empty()); k.push(false); check("and let go once", k.ev.size() == 1 && k.ev[0].action == 1); }
    {   // recorded as above: both fingers slide up and down again, their distance changes by up to 19 %
        static const char* const rec[] = { "06 00 00 00 00 01 00 64 00 00 02", "0d 0b 10 03 70 00 01 0a f0 03 98 00 00", "06 00 00 00 00 02 00 5c 00 00 02",
            "02 0a c0 04 10 00 00 0a b8 04 60 00 00", "06 00 00 00 00 02 00 56 00 00 02", "03 0a b8 04 b8 00 00 0a 98 05 08 00 00", "06 00 00 00 00 02 00 52 00 00 02",
            "04 0a b0 05 38 00 00 0a c8 05 b0 00 00", "06 00 00 00 00 02 00 51 00 00 02", "05 0a b8 06 28 00 00 0a 98 07 58 00 00", "06 00 00 00 00 02 00 5d 00 00 02",
            "07 0a 18 09 88 00 00 09 e8 09 c8 00 00", "09 09 78 0a 50 00 00 08 c0 0a 70 00 00", "06 00 00 00 00 04 00 5c 00 00 02" };
        Car k; k.stroke(1500, 2000, 2000, 2300, 3); k.wait(400); const int x = k.c.x(), y = k.c.y(); k.ev.clear();
        for (size_t i = 0; i < sizeof(rec) / sizeof(rec[0]); ++i) k.bytes(rec[i]);
        k.wait(500);
        bool one = k.ev.size() > 3; for (size_t i = 0; i < k.ev.size(); ++i) one = one && k.ev[i].n == 1;
        check("a recorded slide of two fingers: a scroll, the cursor stays", one && k.ev[1].y[0] < k.ev[0].y[0] && k.clean() && k.c.x() == x && k.c.y() == y); }
    // two fingers
    {   // recorded in an F10 by bralex3399 (nbt-aacp discussion 207): fingers going together
        static const char* const rec[] = { "06 00 00 00 00 01 00 64 00 00 02", "07 0f 18 09 70 00 01 0e f0 09 68 00 00", "06 00 00 00 00 02 00 5d 00 00 02",
            "08 0e c8 09 68 00 00 0e 68 09 58 00 00", "06 00 00 00 00 02 01 56 00 00 02", "09 0e 28 08 e8 00 00 0d e8 08 c0 00 00", "06 00 00 00 00 02 01 4c 00 00 02",
            "0a 0d 40 08 98 00 00 0d 08 08 78 00 00", "06 00 00 00 00 02 01 41 00 00 02", "0b 0c b8 08 58 00 00 0c 88 08 38 00 00", "06 00 00 00 00 02 00 39 00 00 02",
            "0c 0c 78 08 30 00 00 0c 60 08 20 00 00", "06 00 00 00 00 02 00 2b 00 00 02", "0e 0c 58 08 10 00 00 0f ff 0f ff 0f 03", "06 00 00 00 00 04 00 25 00 00 02" };
        Car k; k.stroke(1500, 2000, 2000, 2300, 3); k.wait(400); const int x = k.c.x(), y = k.c.y(); k.ev.clear();
        for (size_t i = 0; i < sizeof(rec) / sizeof(rec[0]); ++i) k.bytes(rec[i]);
        k.wait(1500);
        int downs = 0; bool out = true; double from = 0;
        for (size_t i = 0; i < k.ev.size(); ++i) { downs += k.ev[i].action == 0; if (k.ev[i].action == 5) from = span(k.ev[i]); if (k.ev[i].action == 6) out = out && span(k.ev[i]) < from; }
        check("a recorded pinch: only zooms out, the cursor stays", downs >= 1 && out && k.clean() && k.c.x() == x && k.c.y() == y && k.c.visible());
        k.bytes("00 00 00 00 00 01 01 04 00 08 00 00 01"); k.stroke(1000, 2000, 1800, 2000, 3);
        check("one finger after it: the cursor again", k.c.x() > x); }
    for (int both = 0; both < 2; ++both) {     // the F36's again (2026-12-30, kurzor16's log): what was taken for something else
        g_both = both != 0;
        {   // a zoom out, one distance left out as the second finger came: it was 90 px of a scroll first
            static const char* const rec[] = { "06 00 00 00 00 02 00 61 00 00 02", "0d 06 48 03 00 00 00 06 60 03 18 00 00", "06 00 00 00 00 02 00 5e 00 00 02", "0e 06 70 03 30 00 00 07 00 03 48 00 00",
                "03 07 ff 07 ff 04 00 00 00 00 01", "00 07 58 03 60 00 00 07 78 03 80 00 00", "06 00 00 00 00 02 00 4e 00 00 02", "01 07 b8 03 98 00 00 07 f0 03 a8 00 00", "06 00 00 00 00 02 00 48 00 00 02",
                "02 08 20 03 c0 00 00 08 50 03 c8 00 00", "06 00 00 00 00 02 00 42 00 00 02", "03 08 80 03 d8 00 00 08 90 03 e0 00 00", "06 00 00 00 00 02 00 39 00 00 02", "06 00 00 00 00 04 00 39 00 00 02" };
            Car k; k.stroke(1500, 2800, 1900, 2800, 3); k.wait(1000); k.ev.clear();
            for (size_t i = 0; i < sizeof(rec) / sizeof(rec[0]); ++i) k.bytes(rec[i]);
            k.wait(1500); const Got g = got(k); check("a zoom does not begin as a scroll", g.pinches > 0 && !g.drags && !g.taps && k.clean()); }
        for (int what = 0; what < 2; ++what) {  // a scroll: the distance leaps as the fingers are lifted; one lost for a moment, then it counts anew
            Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear(); k.gest(2, 1, 100);
            for (int i = 0; i < 10; ++i) {
                k.msg(2000, 1000 + 160 * i, 2000, 1080 + 160 * i, i == 0);
                if (what && i == 5) { k.gest(2, 4, 222); continue; }
                k.gest(2, 2, what ? i < 5 ? 214 + 2 * i : 158 - i % 3 : i == 9 ? 95 : 128 - i);
            }
            k.gest(2, 4, what ? 155 : 95); lifted(k, true); k.wait(1500);
            const Got g = got(k); check(what ? "a scroll with a finger lost: no zoom" : "a scroll whose end leaps: no zoom", g.drags > 0 && !g.pinches && !g.taps && k.clean()); }
        {   // there and back: the list is where it was
            Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear(); k.gest(2, 1, 100);
            for (int i = 0; i < 16; ++i) { const int a = i < 8 ? 100 * i : 100 * (15 - i), b = i < 8 ? a + 50 : a - 50; k.msg(2000, 1500 + a, 2000, 1500 + b, i == 0); k.gest(2, 2, 101); }
            k.gest(2, 4, 101); lifted(k, true); k.wait(1500);
            const Got g = got(k); check("there and back: no way left over", g.drags + g.taps > 0 && abs(g.dy) < 45 && !g.pinches && k.clean() && !near85(k)); }
    }
    for (int both = 0; both < 2; ++both) {     // found by random gestures (2026-12-30)
        g_both = both != 0;
        for (int from = 100; from <= 254; from += 77) for (int to = 0; to < 3; ++to) {     // hardly any distance left, a finger lost: a division by 0
            Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.gest(2, 1, 100); k.gest(2, 2, from);
            for (int i = 0; i < 4; ++i) { k.msg(2000, 2000, 2000, 2010, i == 0); k.gest(2, 2, i < 2 ? from : to); }
            k.gest(2, 4, to); k.wait(80); k.gest(2, 2, 150); k.msg(2000, 2000, 2000, 2010, false); k.gest(2, 2, 200); k.gest(2, 4, 200); lifted(k, true); k.wait(3000);
            check("no distance left: all lifted", k.clean() && !k.c.pressed()); }
        for (int wait = 500; wait <= 900; wait += 20) for (int s = 0; s < 2; ++s) {        // a tap while the last of a zoom is still on its way: one after the other
            Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear(); k.gest(2, 1, 100);
            for (int i = 1; i <= 6; ++i) { k.msg(2000, 2000, 2000, 2010, i == 1); k.gest(2, 2, s ? 100 + 25 * i : 100 - 15 * i); }
            k.gest(2, 4, s ? 250 : 10); lifted(k, true); k.wait(wait); k.msg(2000, 2000, 2002, 2002, true); lifted(k, true); k.wait(3000);
            check("a tap soon after a zoom: the zoom's fingers first", k.clean() && !k.c.pressed()); }
    }
    for (int both = 0; both < 2; ++both) {     // found by a second pair of eyes (2026-12-30)
        g_both = both != 0;
        struct Two { static void on(Car& k, int n, int from, int step, int s0, int s1) {
            for (int i = 0; i < n; ++i) { k.msg(2000, from + step * i, 2000, from + step * i + step / 2, i == 0); k.gest(2, 2, s0 + (s1 - s0) * (i + 1) / n); } } };
        for (int shown = 0; shown < 2; ++shown) {
            Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.gest(2, 1, 100); Two::on(k, 8, 1200, 160, 101, 101); k.push(true);
            k.away(5000); k.wait(6000); if (shown) k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1200); k.ev.clear();
            const bool a = k.push(true), b = k.push(false); k.wait(100);
            check("a push whose end was lost: the next one is whole", a == b && k.clean() && !k.c.pressed()); }
        for (int gap = 100; gap <= 1500; gap += 200) for (int s = 0; s < 2; ++s) {
            Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.gest(2, 1, 100); Two::on(k, 8, 2000, 0, 100, s ? 250 : 20);
            k.away(gap); Two::on(k, 6, 2000, 0, s ? 240 : 22, s ? 150 : 60); k.gest(2, 4, 60); lifted(k, true); k.wait(4000);
            check("the page goes in the middle of a zoom: all lifted", k.clean() && !k.c.pressed()); }
        for (int s = 14; s <= 60; s += 4) for (int z = 0; z < 2; ++z) {
            Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.gest(2, 1, 100);
            if (z) Two::on(k, 8, 1200, 160, 101, 101); else Two::on(k, 8, 2000, 0, 100, s);
            bool gone = false; for (int i = 0; i < 80; ++i) { k.msg(2000, 2000, 2000, 2000, false); k.gest(2, 2, z ? 101 : s); gone = gone || !k.c.visible() || !k.c.pressed(); }
            if (z) Two::on(k, 8, 2000, 160, 101, 101); else Two::on(k, 6, 2000, 0, s, s / 2);
            k.gest(2, 4, z ? 101 : s / 2); lifted(k, true); k.wait(4000);
            check("two fingers rest for 6 s and go on: the cursor stays, all lifted", !gone && k.clean() && !k.c.pressed()); }
        {   Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear(); k.gest(2, 1, 100); Two::on(k, 8, 1200, 160, 101, 101);
            k.gest(1, 1, 0); k.gest(2, 2, 0); Two::on(k, 6, 2500, 100, 101, 101); k.gest(2, 4, 101); lifted(k, true); k.wait(3000);
            const Got g = got(k); check("a message without a distance: still a scroll", g.drags && !g.pinches && k.clean()); }
        {   Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear(); k.gest(2, 1, 100); Two::on(k, 3, 2000, 45, 165, 166); k.gest(2, 4, 166); lifted(k, true); k.wait(2000);
            check("a leap and an end: no zoom", !got(k).pinches && k.clean()); }
        for (int far = 0; far < 2; ++far) {     // one C44 of a finger, the pad pauses, the finger is still there
            Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear(); k.msg(2000, 2000, 2000, 2000, true); k.wait(200); const int x = k.c.x();
            for (int i = 0; i < 8; ++i) k.msg(2000 + far * 100 * i, 2000, 2050 * far + 2000 * !far + far * 100 * i - far * 0, 2000, false);
            check("a pause of the pad is no lift", k.ev.empty() && (!far || k.c.x() > x)); lifted(k, true); k.wait(1500); check("... and no click", k.ev.empty()); }
        {   Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.gest(2, 1, 100); Two::on(k, 8, 1200, 160, 101, 101); k.gest(1, 1, 0); k.msg(2000, 2700, 2000, 3000, false);
            k.turn(1); k.ev.clear(); k.gest(2, 2, 101); Two::on(k, 3, 3000, 0, 101, 101); check("turned while a finger is lost: no finger after it", k.ev.empty()); }
        {   Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.gest(2, 1, 100); Two::on(k, 12, 800, 260, 101, 101); k.gest(2, 4, 101); lifted(k, true); k.wait(1500); k.ev.clear();
            k.gest(2, 1, 100); Two::on(k, 4, 2000, 0, 100, 114); k.gest(2, 4, 114); lifted(k, true); k.wait(2000); check("a small zoom after a scroll to the edge", got(k).pinches > 0 && k.clean()); }
        {   Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.gest(2, 1, 100); Two::on(k, 8, 1200, 160, 101, 101); k.gest(2, 4, 101); k.gest(2, 1, 100); k.wait(60); k.ev.clear();
            check("put down anew at once: still no click", k.push(true) && k.push(false) && !got(k).taps); }
        {   Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear(); k.msg(2000, 2000, 2000, 2000, true); lifted(k, true); int n = 0; while (!k.c.pressed() && ++n < 60) k.wait(20);
            k.gest(2, 1, 100); Two::on(k, 10, 1200, 160, 101, 101); k.gest(2, 4, 101); lifted(k, true); k.wait(2000); const Got g = got(k); check("two fingers right after a tap: they scroll", g.taps == 1 && g.drags > 0 && k.clean()); }
    }
    for (int both = 0; both < 2; ++both) {
        g_both = both != 0; int bad = 0;
        for (unsigned seed = 1; seed <= 3000; ++seed) if (!anything(seed)) { if (!bad++) printf("anything: both %d seed %u\n", both, seed); }
        check("anything at any time: all lifted, in order, on the picture", !bad);
        for (int gap = 80; gap <= 320; gap += 80) for (int what = 0; what < 5; ++what) {   // the pad pauses, no finger is lifted
            Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear(); int taps = 0, drags = 0;
            if (what < 2) { k.msg(2000, 2000, 2000, 2000, true); lifted(k, true); k.wait(40); k.msg(2000, 2000, 2000, 2000, true); k.wait(gap - 80 > 0 ? gap - 80 : 0);
                if (gap > 240) continue;
                for (int i = 1; i <= 6; ++i) k.msg(2000 + 80 * i * !what, 2000, 2040 + 80 * i * !what - 40 * what, 2000, false); drags = !what; taps = what; }      // a tap, then a finger that drags / that rests
            else if (what == 2) { for (int i = 0; i < 9; ++i) k.msg(2000, 2000, 2000, 2000, i == 0); k.wait(gap - 80); k.msg(2000, 2000, 2000, 2000, false); }     // rests
            else if (what == 3) { k.stroke(1500, 2000, 1900, 2000, 5); k.wait(gap - 80); k.msg(1900, 2000, 1930, 2000, false); }           // moves the cursor
            else { k.msg(2000, 2000, 2000, 2000, true); lifted(k, true); k.wait(40); for (int i = 0; i < 6; ++i) k.msg(2000 + 80 * i, 2000, 2040 + 80 * i, 2000, i == 0);
                k.wait(gap - 80); for (int i = 6; i < 12; ++i) k.msg(2000 + 80 * i, 2000, 2040 + 80 * i, 2000, false); drags = 1; }        // drags on
            lifted(k, true); k.wait(1500); const Got g = got(k);
            char t[80]; snprintf(t, sizeof(t), "a pause of %d ms, %d: clicks %d drags %d", gap, what, g.taps, g.drags); check(t, g.taps == taps && g.drags == drags && k.clean());
            if (what == 4) check("... and all of the way", !k.ev.empty() && k.ev.back().x[0] - k.ev[0].x[0] > 150); }
        for (int step = 12; step <= 60; step += 3) for (int way = 0; way < 4; ++way) {      // to be built with the car's arithmetic too: -mfpmath=387
            Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear(); k.gest(2, 1, 100);
            const int n = 1100 / step, dx = way == 0 ? step : way == 1 ? -step : 0, dy = way == 2 ? step : way == 3 ? -step : step / 7;
            for (int i = 0; i < n; ++i) { k.msg(2000 + dx * 2 * i, 2000 + dy * 2 * i, 2000 + dx * (2 * i + 1), 2000 + dy * (2 * i + 1), i == 0); k.gest(2, 2, 101); if (abs(2 * i * step) > 1400) break; }
            k.gest(2, 4, 101); lifted(k, true); k.wait(2000);
            const Got g = got(k); int still = 0, worst = 0;
            for (size_t i = 2; i < k.ev.size(); ++i) if (k.ev[i].action == 2 && k.ev[i - 1].action == 2) { const int gap = (int)(k.ev[i].at - k.ev[i - 1].at); if (gap > worst) worst = gap; still += gap > 45; }
            char t[100]; snprintf(t, sizeof(t), "a scroll in one go, step %d way %d: %d drags, halts %d (%d ms)", step, way, g.drags, still, worst);
            check(t, g.drags == 1 && !g.taps && still <= 1 && k.clean()); }
        for (int gap = 0; gap <= 640; gap += 40) for (int what = 0; what < 5; ++what) for (int zoom = 0; zoom < 2; ++zoom) {   // one finger soon after two
            Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.gest(2, 1, 100);
            for (int i = 1; i <= 6; ++i) { k.msg(2000, 1500 + 160 * i * !zoom, 2000, 1580 + 160 * i * !zoom, i == 1); k.gest(2, 2, zoom ? 100 + 15 * i : 101); }
            k.gest(2, 4, zoom ? 190 : 101); k.wait(gap); const int x = k.c.x(), y = k.c.y();
            char t[90]; snprintf(t, sizeof(t), "a finger %d ms after a %s, %d", gap + 80, zoom ? "zoom" : "scroll", what);
            if (what == 0) { for (int i = 0; i < 5; ++i) k.msg(2000 + 160 * i, 2000, 2080 + 160 * i, 2000, i == 0); check(t, k.c.x() > x + 30); }     // moves: the cursor's within 0.4 s
            else if (what == 1) { for (int i = 0; i < 6; ++i) k.msg(2000 + 8 * i, 2000, 2004 + 8 * i, 2000, i == 0); check(t, k.c.x() == x && k.c.y() == y); }   // rests, slips a little
            else if (what == 2) { k.wait(1000); k.ev.clear(); k.gest(2, 1, 100); k.gest(2, 4, 100); k.wait(gap); k.msg(2000, 2000, 2000, 2000, true); lifted(k, true); k.wait(600);  // a tap
                const int taps = got(k).taps; check(t, gap + 40 < 200 ? !taps : gap + 40 > 260 ? taps == 1 : true); }
            else if (what == 3) { k.msg(2000, 2000, 2080, 2000, true); k.gest(2, 1, 100); for (int i = 0; i < 4; ++i) { k.msg(2100, 2000, 2100, 2000, i == 0); k.gest(2, 2, 100); } check(t, k.c.x() == x && k.c.y() == y); }   // the first of two again
            else { k.msg(2000, 2000, 2000, 2000, true); k.turn(1); const bool shown = k.c.visible(); for (int i = 0; i < 5; ++i) k.msg(2000 + 160 * i, 2000, 2080 + 160 * i, 2000, false); check(t, !shown && !k.c.visible()); }    // the hand on the knob
            lifted(k, true); k.wait(2500); snprintf(t, sizeof(t), "one finger soon after two, %d: all lifted", what); check(t, k.clean() && !k.c.pressed()); }
        // let go while it moves (user 2026-12-30: the list stopped dead), not when the fingers stood still before. However the pad tells of the end
        for (int step = 40; step <= 200; step += 20) for (int way = 0; way < 4; ++way) for (int rest = 0; rest <= 480; rest += 160) for (int end = 0; end < 4; ++end) {
            Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear(); k.gest(2, 1, 100);
            const int dx = way == 0 ? step : way == 1 ? -step : 0, dy = way == 2 ? step : way == 3 ? -step : 0; int x = 2000, y = 2000;
            const int n = 1000 / (2 * step) < 5 ? 5 : 1000 / (2 * step); x -= dx * n; y -= dy * n;
            for (int i = 0; i < n; ++i) { k.msg(x, y, x + dx, y + dy, i == 0); x += 2 * dx; y += 2 * dy; k.gest(2, 2, 101); }
            for (int i = 0; i < rest; i += 80) { k.msg(x, y, x, y, false); k.gest(2, 2, 101); }
            if (end == 0) { k.gest(2, 4, 101); lifted(k, true); }                                     // at once
            else if (end == 1) { k.wait(60); k.gest(1, 4, 0); k.wait(80); k.gest(2, 4, 101); }        // the first finger's sign before
            else if (end == 2) { lifted(k, true); k.wait(80); k.gest(2, 4, 101); }                    // the place first
            else { k.gest(2, 4, 101); k.msg(x, y, x + dx, y + dy, false); for (int i = 0; i < 4; ++i) { x += 2 * dx; y += 2 * dy; k.gest(2, 2, 101); k.msg(x, y, x + dx, y + dy, false); } k.gest(2, 4, 101); lifted(k, true); }   // not the end yet
            k.wait(1500);
            size_t up = k.ev.size(); while (up && k.ev[up - 1].action != 1) --up;
            size_t mv = up ? up - 1 : 0; while (mv && k.ev[mv].action != 2) --mv;
            const int stood = up ? (int)(k.ev[up - 1].at - k.ev[mv].at) : 9999; const App g = app(k, way < 2 ? kRow : kList);
            char t[140]; snprintf(t, sizeof(t), "let go: step %d way %d rest %d end %d: stood %d ms, runs on %.0f px, clicks %d", step, way, rest, end, stood, g.fling, g.clicks);
            check(t, k.clean() && !g.clicks && !k.c.pressed() && (rest && end < 3 ? g.fling < 1 : true));
            const int y1 = up ? k.ev[up - 1].y[0] : 0, x1 = up ? k.ev[up - 1].x[0] : 0; const bool edge = y1 < 20 || y1 > 460 || x1 < 140 || x1 > 1250;
            if (!rest && end < 3 && !edge) check(t, stood <= 40); }
        for (int step = 60; step <= 340; step += 20) for (int msgs = 2; msgs <= 6; ++msgs) for (int what = 0; what < 5; ++what) for (int slant = 0; slant < 2; ++slant) {   // how short scrolls end (second review)
            Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear(); k.gest(2, 1, 100); int y = 1400, x = 2000; const int side = slant ? step * 2 / 3 : 0;
            for (int i = 0; i < msgs; ++i) { k.msg(x, y, x + side, y + step, i == 0); y += 2 * step; x += 2 * side; k.gest(2, 2, 101); }
            if (what == 1) k.wait(160 + 80 * slant);                                                                       // the pad says nothing, the fingers rest
            if (what == 2) for (int i = 0; i < 2; ++i) { y -= 2 * step; k.msg(x, y + step, x, y, false); k.gest(2, 2, 101); }   // and back
            if (what == 3) { for (int i = 0; i < 2; ++i) { k.gest(1, 1, 0); k.msg(x, y, x + side, y + step, false); y += 2 * step; x += 2 * side; } for (int i = 0; i < 2; ++i) { k.gest(2, 2, 101); k.msg(x, y, x + side, y + step, false); y += 2 * step; x += 2 * side; } }   // one is lost for 160 ms
            if (what == 4) { k.gest(1, 4, 0); for (int i = 0; i < 2; ++i) { k.msg(x, y, x + side, y + step, false); y += 2 * step; x += 2 * side; } }   // one goes first, the other one goes on
            k.gest(2, 4, 101); lifted(k, true); k.wait(2500);
            char t[120]; snprintf(t, sizeof(t), "short scroll: step %d, %d messages, %d, slant %d", step, msgs, what, slant);
            const Got g = got(k); const App a = app(k, kList); check(t, k.clean() && !k.c.pressed() && !g.pinches && !a.clicks && !(g.taps && what != 2));      // back where it began is no tap: it was away
            size_t up = k.ev.size(); while (up && k.ev[up - 1].action != 1) --up;
            if (up < 3) continue;
            size_t d = up - 1; while (d && k.ev[d].action != 0) --d;
            const int last = k.ev[up - 2].y[0] - k.ev[up - 3].y[0], all = k.ev[up - 1].y[0] - k.ev[d].y[0];      // up on the pad is up on the screen
            if (what == 1) check(t, a.fling < 1);
            if (what == 2 && msgs >= 4 && step <= 200 && g.drags == 1) check(t, !(a.fling > 1 && last < 0));
            if (what == 3 && all > -290 && step * (msgs + 4) < 900) check(t, g.drags == 1); }
        for (int far = 300; far <= 1100; far += 200) {      // two only rest, one goes first: the pad tells of the other's place
            Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear(); k.gest(2, 1, 100); for (int i = 0; i < 6; ++i) { k.msg(2000, 2000, 2000, 2000, i == 0); k.gest(2, 2, 100); }
            k.gest(1, 1, 0); k.msg(2000, 2000 + far, 2000, 2000 + far, false); lifted(k, true); k.wait(2000); check("two that rest and go: nothing", k.ev.empty()); }
        {   Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.gest(2, 1, 100); for (int i = 0; i < 6; ++i) { k.msg(2000, 1500 + 160 * i, 2000, 1580 + 160 * i, i == 0); k.gest(2, 2, 100); }
            k.gest(2, 4, 100); k.gest(2, 1, 100); for (int i = 0; i < 12; ++i) { k.msg(2500, 2000, 2500, 2000, i == 0); k.gest(2, 2, 100); }
            check("put down anew: the scroll's finger is lifted", !k.ev.empty() && k.ev.back().action == 1); }
        {   // a leap at once, 162, and it goes on: a zoom from the start (F36's log)
            static const char* const rec[] = { "06 00 00 00 00 01 00 64 00 00 02", "01 08 d0 04 90 00 01 07 a8 02 a0 00 00", "05 00 00 00 00 02 00 a2 00 00 02", "02 07 98 02 38 00 00 07 58 02 20 00 00",
                "05 00 00 00 00 02 00 c3 00 00 02", "03 07 30 02 18 00 00 07 08 02 08 00 00", "05 00 00 00 00 02 00 dc 00 00 02", "05 00 00 00 00 04 00 dc 00 00 02" };
            Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear();
            for (size_t i = 0; i < sizeof(rec) / sizeof(rec[0]); ++i) k.bytes(rec[i]);
            k.wait(1500); const Got g = got(k); check("a fast zoom does not begin as a scroll", g.pinches && !g.drags && k.clean()); }
        {   // a zoom far from where a finger was before: known by its second distance
            Car k; k.stroke(300, 3600, 400, 3700, 3); k.wait(1000); k.stroke(300, 3600, 700, 3700, 3); lifted(k, true); k.wait(1000); k.ev.clear();
            k.gest(2, 1, 100); k.gest(2, 2, 103); const long long t0 = k.t;
            for (int i = 0; i < 6; ++i) { k.msg(3000, 1000, 3020, 1010, i == 0); k.gest(2, 2, 115 + 3 * i); }
            check("a zoom elsewhere on the pad begins at once", !k.ev.empty() && k.ev[0].at - t0 <= 260); }
        {   // over before its distance was told twice
            Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear(); k.gest(2, 1, 100); k.msg(2000, 1500, 2000, 1900, true); lifted(k, true); k.gest(2, 4, 100); k.wait(2000);
            const Got g = got(k); check("a very short scroll is one", g.drags == 1 && !g.taps && !g.pinches && k.clean()); }
        {   // no distance in one message of a zoom
            Car a, b; Car* c[2] = { &a, &b };
            for (int j = 0; j < 2; ++j) { Car& k = *c[j]; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.ev.clear(); k.gest(2, 1, 100);
                for (int i = 1; i <= 8; ++i) { k.msg(2000, 2000, 2000, 2010, i == 1); k.gest(2, 2, j && i == 6 ? 0 : 100 + 8 * i); } k.gest(2, 4, 164); lifted(k, true); k.wait(2000); }
            check("a zoom with a message without a distance: the same", fabs(log(zoomed(a) / zoomed(b))) < 0.05 && b.clean()); }
        {   Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.gest(2, 1, 100);
            for (int i = 0; i < 12; ++i) { k.msg(2000, 800 + 260 * i, 2000, 930 + 260 * i, i == 0); k.gest(2, 2, 101); } k.gest(2, 4, 101); lifted(k, true); k.wait(1500); k.ev.clear();
            k.gest(2, 1, 100); for (int i = 1; i <= 6; ++i) { k.msg(2000, 2000, 2000, 2005, i == 1); k.gest(2, 2, i < 2 ? 100 : 110); } k.gest(2, 4, 110); lifted(k, true); k.wait(2000);
            check("a very small zoom after a scroll to the edge", got(k).pinches > 0 && k.clean()); }
        for (int wait = 440; wait <= 900; wait += 20) for (int s = 0; s < 2; ++s) {        // tap and drag while the last of a zoom is still on its way
            Car k; k.stroke(1500, 2000, 1900, 2000, 3); k.wait(1000); k.gest(2, 1, 100);
            for (int i = 1; i <= 6; ++i) { k.msg(2000, 2000, 2000, 2010, i == 1); k.gest(2, 2, s ? 100 + 25 * i : 100 - 15 * i); }
            k.gest(2, 4, s ? 250 : 10); lifted(k, true); k.wait(wait); k.msg(2000, 2000, 2002, 2002, true); lifted(k, true); k.stroke(2000, 2000, 2600, 2000, 5); lifted(k, true); k.wait(3000);
            check("a drag soon after a zoom: the zoom's fingers first", k.clean() && !k.c.pressed()); }
    }
    g_both = false;
    for (int up = 0; up < 2; ++up) {   // both slide, the distance wavers
        Car k; k.stroke(1500, 2000, 2000, 2300, 3); k.wait(400); const int x = k.c.x(), y = k.c.y(); k.ev.clear();
        k.gest(2, 1, 100);
        for (int i = 0; i < 10; ++i) { const int v = up ? 1000 + 200 * i : 3000 - 200 * i; k.msg(2000, v, 2010, v + (up ? 100 : -100), i == 0); k.gest(2, 2, 97 + i % 6); }
        k.gest(2, 4, 100); k.wait(300);
        bool one = !k.ev.empty(), way = true; int last = -1;
        for (size_t i = 0; i < k.ev.size(); ++i) { one = one && k.ev[i].n == 1; if (k.ev[i].action == 2) { way = way && (last < 0 || (up ? k.ev[i].y[0] <= last : k.ev[i].y[0] >= last)); } last = k.ev[i].action == 1 ? -1 : k.ev[i].y[0]; }
        check("both fingers slide: the list goes with them, no zoom, the cursor stays", one && way && k.ev.size() > 5 && k.clean() && k.c.x() == x && k.c.y() == y); }
    {   Car k; k.stroke(1500, 2000, 2000, 2300, 3); k.wait(400); const int x = k.c.x(), y = k.c.y(); k.ev.clear();
        k.stroke(1500, 2000, 1700, 2100, 2); check("the first finger alone moved it", k.c.x() != x);
        k.gest(2, 1, 100); check("the second came: back where it was", k.c.x() == x && k.c.y() == y);
        k.msg(1710, 2100, 1720, 2100, false); k.gest(2, 4, 100); k.msg(1900, 2100, 2300, 2100, false);
        check("one finger left of the two: nothing", k.c.x() == x && k.ev.empty()); }
    {   Car k; k.stroke(1500, 2000, 2000, 2300, 3); k.wait(400); k.ev.clear();
        k.gest(2, 1, 100); k.msg(2000, 2000, 2005, 2000, true); k.gest(2, 4, 100); k.wait(500);
        check("two fingers tap: no click", k.ev.empty()); }
    {   Car k; k.stroke(1500, 2000, 2000, 2300, 3); k.wait(400); const int x = k.c.x();
        k.gest(2, 1, 100); k.msg(2000, 2000, 2005, 2000, true); k.wait(1000);
        k.stroke(1000, 2000, 1800, 2000, 3); check("the end was lost: one finger moves it again", k.c.x() > x); }
    {   Car k; k.stroke(1500, 2000, 2000, 2300, 3); k.wait(400); k.push(true); k.ev.clear();
        k.gest(2, 1, 100); k.msg(2000, 2000, 2005, 2000, true); k.gest(2, 2, 160); k.wait(100); k.push(false); k.wait(200);
        check("two fingers while pushed: only the push", k.ev.size() == 1 && k.ev[0].action == 1); }
    {   Car k; k.gest(1, 1, 0); k.stroke(1500, 2000, 1900, 2000, 3); k.gest(1, 2, 0); k.gest(1, 4, 0);
        check("one finger's gestures change nothing", k.c.visible() && k.c.x() > 640 && k.ev.empty()); }
    {   Car k; k.gest(2, 1, 100); k.msg(2000, 2000, 2005, 2000, true); k.gest(2, 2, 169); k.gest(2, 4, 169); k.wait(1000);
        check("no cursor: two fingers zoom in the middle", k.c.visible() && k.c.x() == 640 && k.c.y() == 240 && k.ev.size() > 5 && k.clean()); }
    {   Car k; check("hidden at first", !k.c.visible());
        check("hidden: push and turn are the phone's", !k.push(true) && !k.push(false) && !k.turn(1) && k.all.empty()); }
    {   Car k; k.stroke(2000, 2000, 2010, 2015, 8);
        check("a finger that only rests: nothing", !k.c.visible() && k.all.empty()); }
    {   Car k; k.stroke(1500, 2000, 2500, 2000, 4);
        check("moved right: right of the middle, same height", k.c.visible() && k.c.x() > 700 && k.c.y() == 240 && k.all.empty());
        k.wait(4000); check("still there after 4 s", k.c.visible());
        k.wait(1200); check("gone after 5 s", !k.c.visible());
        k.stroke(1500, 2000, 1500, 2200, 2);
        check("again in the middle, up on the pad = up", k.c.visible() && k.c.x() == 640 && k.c.y() < 240 && k.c.y() > 150); }
    {   Car k; k.stroke(1500, 2000, 1700, 2000, 2);
        for (int i = 0; i < 80; ++i) k.msg(1700 + i % 3, 2000, 1701, 2000 + i % 2, false);
        check("a finger resting on the pad for 6 s: gone all the same", !k.c.visible()); }
    {   Car a, b; a.stroke(1000, 2000, 2000, 2000, 2); b.stroke(1000, 2000, 2000, 2000, 12);
        check("faster goes further", a.c.x() > b.c.x() + 40 && b.c.x() > 740); }
    {   Car k; for (int i = 0; i < 6; ++i) k.stroke(500, 500, 3400, 3900, 3);
        check("stays in the picture", k.c.x() == 1279 && k.c.y() == 0); }
    {   Car k; k.stroke(1500, 2000, 2000, 2000, 3); const int x = k.c.x();
        check("push: the cursor's", k.push(true) && k.c.pressed()); k.msg(2010, 2020, 2100, 2050, false); k.wait(100); check("let go", k.push(false));
        check("one tap at the cursor, not moved by the push", k.ev.size() == 2 && k.ev[0].action == 0 && k.ev[1].action == 1 && k.ev[0].x[0] == x && k.ev[1].x[0] == x && k.ev[0].surface == 3 && k.clean()); }
    {   Car k; k.stroke(1500, 2000, 2000, 2000, 3); k.push(true); k.msg(2200, 2000, 2500, 2000, false); k.msg(2700, 2000, 2900, 2000, false); k.push(false);
        check("pushed and moved: a drag", k.ev.size() >= 4 && k.ev.back().x[0] > k.ev[0].x[0] + 50 && k.clean()); }
    {   Car k; k.stroke(1500, 2000, 1800, 2000, 2); k.zoom(2); k.wait(1000);
        const Ev &a = k.ev[1], &z = k.ev[k.ev.size() - 2];
        check("fingers apart: two fingers apart around the cursor", a.action == 5 && z.action == 6 && z.x[1] - z.x[0] > 1.2 * (a.x[1] - a.x[0]) && abs((z.x[0] + z.x[1]) / 2 - k.c.x()) <= 1 && k.clean());
        k.ev.clear(); k.zoom(-2); k.wait(1000);
        check("fingers together: together", zoomed(k) < 0.5 && zoomed(k) > 0.35 && k.clean());
        check("one step: far enough apart for Android from the start, and far enough moved", oneStep(1) && oneStep(-1));
        k.zoom(3); k.zoom(3); k.zoom(3); k.wait(4000); check("many steps: more than one pinch, all lifted", k.clean());
        k.zoom(1); k.wait(60); k.zoom(-1); k.wait(1000); check("turned back meanwhile", k.clean());
        k.zoom(3); k.wait(60); k.push(true); k.push(false); k.wait(500); check("pushed meanwhile", k.clean());
        k.wait(1200); k.zoom(3); k.wait(60); k.key(); k.wait(500); check("tilted meanwhile: gone", k.clean() && !k.c.visible()); }
    {   Car k; k.stroke(1500, 2000, 1800, 2000, 2); for (int i = 0; i < 5; ++i) { k.wait(3000); k.zoom(1); }
        k.wait(3000); check("each zoom starts the 5 s again", k.c.visible()); }
    {   Car k; for (int i = 0; i < 6; ++i) k.stroke(3000, 2000, 500, 2000, 3);
        check("left edge", k.c.x() == 0); k.zoom(3); k.wait(1000);
        bool off = true; for (size_t i = 0; i < k.ev.size(); ++i) off &= k.ev[i].x[0] >= 115;
        check("zoom keeps off Android Auto's bar", off && k.clean()); }
    {   Car k; k.stroke(3800, 3500, 3800, 2000, 6); k.wait(400);
        check("the pad's right edge: the cursor as anywhere", k.c.visible() && k.c.y() > 300 && k.ev.empty()); }
    for (int right = 0; right < 2; ++right) {
        Car k; k.c.setup(100, false, right != 0, PadCursor::kBarCarPlay);
        for (int i = 0; i < 6; ++i) k.stroke(right ? 500 : 3000, 2000, right ? 3000 : 500, 2000, 3);
        k.zoom(3); k.wait(1000);
        bool off = !k.ev.empty(); for (size_t i = 0; i < k.ev.size(); ++i) for (int j = 0; j < k.ev[i].n; ++j) off &= right ? k.ev[i].x[j] < 1280 - 145 : k.ev[i].x[j] >= 145;
        check("zoom keeps off CarPlay's bar", off && k.clean()); }
    {   Car k; k.c.setup(100, true, false); k.stroke(1500, 2000, 2500, 2000, 4);
        check("focus: the place on the touch pad", !k.ev.empty() && k.ev[0].surface == 7 && k.ev.back().x[0] == k.c.x() * 239 / 1279);
        k.push(true); k.push(false); check("focus: a tap on the screen, the pad's finger up first", k.clean());
        k.msg(2600, 2000, 2900, 2000, false); k.wait(400); check("focus: lifted when the pad is silent", k.clean()); }
    {   Car k; k.turn(1); k.stroke(1500, 2000, 2500, 2000, 3); check("no cursor while the knob is turned", !k.c.visible());
        k.wait(900); k.stroke(1500, 2000, 2500, 2000, 3); check("but after it", k.c.visible()); }
    {   Car k; k.stroke(1500, 2000, 1800, 2000, 2); k.push(true); std::string o; k.c.hide(o); k.take(o);
        check("the page goes while pushed: lifted", k.clean() && !k.push(false)); }
    {   Car k; k.stroke(1500, 2000, 2500, 2000, 4); k.wait(1000); const int x = k.c.x();
        k.stroke(2000, 1500, 2100, 1560, 2); k.wait(400);
        check("a tap on the pad: one tap at the cursor, not moved by it", k.ev.size() == 2 && k.ev[0].action == 0 && k.ev[1].action == 1 && k.ev[0].x[0] == x && k.c.x() == x && k.clean());
        k.wait(4000); check("a tap starts the 5 s again", k.c.visible());
        k.ev.clear(); k.stroke(2000, 1500, 2010, 1510, 2); k.wait(120); k.stroke(2010, 1500, 2010, 1510, 2); k.wait(400);
        check("two taps: two", k.ev.size() == 4 && k.clean());
        k.ev.clear(); k.stroke(3800, 1500, 3810, 1510, 2); k.wait(400); check("a tap at the edge too", k.ev.size() == 2 && k.clean());
        k.ev.clear(); k.stroke(2000, 1500, 2010, 1510, 7); k.wait(400); check("a finger that rests for half a second: none", k.ev.empty());
        k.ev.clear(); k.stroke(2000, 1500, 2600, 1500, 2); k.wait(400); check("a short stroke: none", k.ev.empty()); }
    {   Car k; k.stroke(1500, 2000, 2500, 2000, 4); k.wait(1000);
        k.msg(2000, 1500, 2000, 1500, true); k.push(true); k.wait(100); k.push(false); k.wait(600);
        check("a push with a short touch: one tap, not two", k.ev.size() == 2 && k.clean());
        k.ev.clear(); k.push(true); k.wait(60); k.push(false); k.msg(2000, 1500, 2000, 1500, true); k.wait(600);
        check("the touch of a push reported late", k.ev.size() == 2 && k.clean());
        k.wait(500); k.ev.clear(); k.stroke(2000, 1500, 2010, 1500, 1); while (!k.c.pressed()) k.wait(20); k.push(true); k.wait(200); check("pushed during a tap: held", k.c.pressed()); k.push(false);
        check("... and one tap in all", k.ev.size() == 2 && k.clean()); }
    {   Car k; k.stroke(2000, 1500, 2010, 1510, 2); k.wait(400); check("a tap without a cursor: nothing", k.all.empty() && !k.c.visible()); }
    {   char t[80];   // recorded in an i3
        const uint8_t a[] = { 4, 0, 0x3e, 0, 0x41, 1, 0x23, 0, 0x74, 0 }, b[] = { 5, 4, 0x2b, 0, 0x6b, 0x0f, 0, 0, 0, 0x0e }, e[] = { 0, 0, 0, 0, 0, 0x0f, 0, 0, 0, 0x0c },
                      p[] = { 4, 2, 0x21, 1, 0x44, 3, 0x21, 1, 0x42, 1 };
        check("letters: A, t", PadCursor::letters(a, 10, t, 80) && !strcmp(t, "1: 'A' (62), 2: 't' (35)"));
        check("letters: the last one", PadCursor::letters(b, 10, t, 80) && !strcmp(t, "5: 'k' (43)"));
        check("letters: beyond ASCII", PadCursor::letters(p, 10, t, 80) && !strcmp(t, "3: U+0144 (33), 4: U+0142 (33)"));
        check("letters: none", !PadCursor::letters(e, 10, t, 80) && !PadCursor::letters(a, 5, t, 80)); }
    {   const uint32_t w = nbt_cursor_word(NBT_CURSOR_PRESSED, 1279, 479);
        check("the shared word", nbt_cursor_look(w) == 2 && nbt_cursor_x(w) == 1279 && nbt_cursor_y(w) == 479 && !nbt_cursor_word(0, 5, 5)); }
    printf("%d checks, %d failed\n", count, bad);
    return bad != 0;
}
