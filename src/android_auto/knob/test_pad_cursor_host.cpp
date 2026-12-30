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

struct Ev { int surface, action, index, n, x[2], y[2]; long long at; };
struct Car {
    PadCursor c;
    long long t;
    uint8_t seq;
    std::string all;
    std::vector<Ev> ev;
    Car() : t(100000), seq(0) {}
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
            size_t m = i - 1; while (m > down && k.ev[m].at > e.at - 100) --m;
            if (taken && view != kMap && e.at - k.ev[i - 1].at < 40 && i - 1 > down) {
                const double ms = (double)(e.at - k.ev[m].at) < 20 ? 20 : (double)(e.at - k.ev[m].at);
                const double v = (view == kRow ? k.ev[i - 1].x[0] - k.ev[m].x[0] : k.ev[i - 1].y[0] - k.ev[m].y[0]) / ms;
                if (fabs(v) > 0.05) a.fling += fabs(v) * 300;
            }
        }
    }
    return a;
}

int main() {
    {   // two fingers in every direction, the cursor anywhere, slow to fast, short to the whole pad, over each of the views
        static const char* const view[] = { "map", "list", "grid", "row" };
        static const char* const dir[] = { "right", "left", "up", "down" };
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
                if (goes) { little += along < want * 0.8 - 30; far += along + g.fling > want * 1.1 + 45; }
                across += fabs(side) > 20 || (!goes && fabs(along) > 20);
            }
            char t[200]; snprintf(t, sizeof(t), "%s, two fingers %s: %d slides, clicked %d, on a button %d, too little %d, too far %d, sideways %d, runs on by %.0f px", view[v], dir[way], all, clicks, dead, little, far, across, fling / all);
            check(t, !clicks && !dead && !little && !far && !across);
            printf("%s\n", t);
        }
    }
    {   // two fingers never click: the cursor in the middle, at the edges and in the corners, slides and pinches of all lengths
        int bad1 = 0, bad2 = 0, bad3 = 0, all = 0;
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
            check("sensitivity: no click, no button, no running on", !g.clicks && !g.dead && g.fling < 1 && k.clean());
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
        check(t, (along > units * g - 55 || along > units * g * 0.85) && along < units * g + 45 && w.step < 75 && k.clean());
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
    {   Car k; k.gest(2, 1, 100); k.msg(2000, 2000, 2005, 2000, true); k.gest(2, 2, 169); k.wait(1000);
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
