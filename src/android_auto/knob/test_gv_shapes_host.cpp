// Host test of gv_shapes.hpp, on files the test builds itself (none of BMW's data):
//   - a small vector model is read: a square (with a zero-length line, dropped), a straight cubic flattened by BMW's rule,
//     a circle (move + 2 cubics + 2 smooth cubics) and its groups; each defect is refused: wrong magic, version, length,
//     a section running past the file, other counts, an unknown command, a gradient;
//   - a property archive: a key found by its hashed parts, an array and a string read, a missing key is empty;
//   - the symbol program (draw, mirror, conditions on outDir), the mirror of outDir, Android Auto's manoeuvres;
//   - the lane row: pitch, centring, dividers and borders, the window of 8 lanes with its cut edge, its background;
//   - what goes out as BMW's controller sends it: circles as centre and diameter (+1 on the HUD), strokes with their
//     width and line colour, fills filtered (Douglas-Peucker 0.5), points rounded up from 5/16 and repeats dropped,
//     the colour tables;
//   - a view with a picture and a compass whose record is missing is refused (gv::load read past the record's end).
//   g++ -std=gnu++0x -Wall -Wextra -Isrc/android_auto/knob src/android_auto/knob/test_gv_shapes_host.cpp -o /tmp/tgv && /tmp/tgv
#include "gv_shapes.hpp"
#include <stdlib.h>
#include <sys/stat.h>

static int g_fail = 0, g_n = 0;
static void check(const char* what, bool ok) { ++g_n; if (!ok) { ++g_fail; printf("FAIL %s\n", what); } }

struct W {   // MSB-first bit writer
    gv::Bytes b; size_t n;
    W() : n(0) {}
    W& put(long v, int bits) {
        for (int i = bits - 1; i >= 0; --i, ++n) {
            if (n % 8 == 0) b.push_back(0);
            if ((unsigned long)v >> i & 1) b.back() |= 0x80 >> (n % 8);
        }
        return *this;
    }
};
static void u32(gv::Bytes& d, uint32_t v) { for (int i = 0; i < 4; ++i) d.push_back(v >> 8 * i & 255); }
// a property archive with one int array under a dotted key, as a file
static void xar(const std::string& path, const std::string& key, const int* v, size_t n) {
    gv::Bytes d(0x28, 0);
    memcpy(&d[0], "rax", 4); memcpy(&d[0x24], "dpx", 4); d[6] = 1;
    u32(d, 0); u32(d, 0); u32(d, 0); u32(d, 16);   // the root, its child the next node
    for (size_t i = 0, e; i <= key.size(); i = e + 1) {
        e = key.find('.', i); if (e == std::string::npos) e = key.size();
        uint32_t h = 0;
        for (size_t k = i; k < e; ++k) h = h * 37 + (uint32_t)(int)(signed char)key[k];
        u32(d, h); u32(d, e == key.size() ? 3 : 0); u32(d, 0); u32(d, e == key.size() ? 0 : d.size() - 0x28 + 4);
    }
    u32(d, n); for (size_t i = 0; i < n; ++i) u32(d, v[i]);
    d[0x10] = d.size();
    FILE* f = fopen(path.c_str(), "wb"); fwrite(&d[0], 1, d.size(), f); fclose(f);
}
static gv::Bytes section(const char* tag, const std::vector<gv::Bytes>& e) {
    gv::Bytes d(tag, tag + 4), body;
    std::vector<uint32_t> at;
    for (size_t i = 0; i < e.size(); ++i) {
        at.push_back(3 + e.size() + body.size() / 4);
        body.insert(body.end(), e[i].begin(), e[i].end());
        body.resize((body.size() + 3) / 4 * 4);
    }
    u32(d, 3 + e.size() + body.size() / 4); u32(d, e.size());
    for (size_t i = 0; i < at.size(); ++i) u32(d, at[i]);
    d.insert(d.end(), body.begin(), body.end());
    return d;
}
static gv::Bytes style(int paint, long rgb, bool stroke) {
    W w; w.put(!stroke, 1).put(stroke, 1).put(stroke, 1).put(0, 5);
    if (stroke) w.put(7, 16);
    w.put(paint, 4).put(255, 8).put(rgb, 24);
    if (stroke) w.put(32, 16).put(0, 2).put(0, 2).put(0, 16); else w.put(1, 1);
    return w.b;
}
static gv::Bytes path(int st, int flags, const W& w) {
    gv::Bytes d; d.push_back(st); d.push_back(0); d.push_back(0); d.push_back(0); d.push_back(5); d.push_back(flags);
    d.insert(d.end(), w.b.begin(), w.b.end());
    return d;
}
static W pen() { W w; w.put(9, 4).put(7, 4).put(0, 8).put(0, 8); return w; }   // deltas of 10 bits, start (0, 0)
static W& mv(W& w, int c, int x, int y) { return w.put(c, 3).put(x, 10).put(y, 10); }
static W& cu(W& w, int c, int a, int b, int x, int y, int e, int f) {
    w.put(c, 3);
    if (c == 4) w.put(a, 10).put(b, 10);
    return w.put(x, 10).put(y, 10).put(e, 10).put(f, 10);
}
// the model: styles light fill, dark stroke 2 px; paths square, cubic (stroked), circle; groups all, the square, the circle
static gv::Bytes model(int paint, int cmd) {
    std::vector<gv::Bytes> st, pa, gr;
    st.push_back(style(1, 0xC0C0C0, false)); st.push_back(style(paint, 0x101010, true));
    W sq = pen(); mv(sq, 1, 16, 16); mv(sq, 2, 32, 0); mv(sq, cmd, 0, 0); mv(sq, 2, 0, 32); mv(sq, 2, -32, 0); mv(sq, 2, 0, -32); sq.put(0, 3);
    W cv = pen(); mv(cv, 1, 0, 0); cu(cv, 4, 160, 0, 160, 0, 160, 0); cu(cv, 4, 160, 0, 160, 0, 160, 0); cv.put(0, 3);
    W ci = pen(); mv(ci, 1, 0, -48); cu(ci, 4, 26, 0, 22, 22, 0, 26); cu(ci, 4, 0, 26, -22, 22, -26, 0);
    cu(ci, 6, 0, 0, -48, -22, 0, -26); cu(ci, 6, 0, 0, 22, -48, 26, 0); ci.put(0, 3);
    pa.push_back(path(0, 0, sq)); pa.push_back(path(1, 0, cv)); pa.push_back(path(0, 0x80, ci));
    gv::Bytes d((const uint8_t*)"4PVX", (const uint8_t*)"4PVX" + 4), s = section("LYTS", st), p = section("HTAP", pa), g((const uint8_t*)"UORG", (const uint8_t*)"UORG" + 4);
    u32(g, 3 + 9); u32(g, 3);
    const uint32_t rows[9] = { 0, 0, 3, 1000, 0, 1, 1001, 2, 1 };
    for (int i = 0; i < 9; ++i) u32(g, rows[i]);
    u32(d, 7); u32(d, 0); for (int i = 0; i < 4; ++i) u32(d, 0);
    d.insert(d.end(), s.begin(), s.end()); d.insert(d.end(), p.begin(), p.end()); d.insert(d.end(), g.begin(), g.end());
    d[8] = d.size() / 4 & 255; d[9] = d.size() / 4 >> 8;
    return d;
}
static bool at(const std::vector<gv::P>& v, size_t i, double x, double y) { return i < v.size() && v[i].x == x && v[i].y == y; }
static bool first(const gv::Items& f, size_t i, int x, int y) { return i < f.size() && !f[i].p.empty() && f[i].p[0].x == x && f[i].p[0].y == y; }
static std::string pts(const std::vector<carrow::Pt>& v) {
    std::string s; char b[24];
    for (size_t i = 0; i < v.size(); ++i) { snprintf(b, sizeof(b), "%s%d,%d", i ? " " : "", v[i].x, v[i].y); s += b; }
    return s;
}
static std::string pts(const std::vector<gv::P>& v) {
    std::string s; char b[40];
    for (size_t i = 0; i < v.size(); ++i) { snprintf(b, sizeof(b), "%s%g,%g", i ? " " : "", v[i].x, v[i].y); s += b; }
    return s;
}
static std::vector<gv::P> line(const double* xy, int n) {
    std::vector<gv::P> v;
    for (int i = 0; i < n; ++i) v.push_back(carrow::mk(xy[2 * i], xy[2 * i + 1]));
    return v;
}
static std::string filtered(const double* xy, int n) {   // what BMW's fill filter keeps of the points
    const std::vector<gv::P> v = line(xy, n);
    std::vector<gv::P> o(1, v[0]);
    gv::filter(v, 0, v.size() - 1, o);
    return pts(o);
}
static std::string why(const gv::Bytes& d, size_t paths, size_t groups) { gv::Model m; const char* e = gv::readXvp(d, 2, paths, groups, m); return e ? e : ""; }

int main() {
    // ---- the vector model
    gv::Model m;
    gv::Bytes d = model(1, 2);
    const char* e = gv::readXvp(d, 2, 3, 3, m);
    check("a valid model is read", e == 0);
    if (e) { printf("  %s\n", e); return 1; }
    check("styles: the fill's colour; the stroke's colour and width", m.fill[0] == 0xC0C0C0FF && m.line[0] == -1 &&
          m.fill[1] == -1 && m.line[1] == 0x101010FF && m.width[1] == 32);
    const std::vector<gv::P>& sq = m.paths[0].parts[0];
    check("square: 5 points, the zero-length line dropped", sq.size() == 5 && at(sq, 0, 1, 1) && at(sq, 1, 3, 1) && at(sq, 2, 3, 3) && at(sq, 3, 1, 3) && at(sq, 4, 1, 1));
    const std::vector<gv::P>& cv = m.paths[1].parts[0];
    check("a straight cubic: its midpoint and its end", cv.size() == 5 && at(cv, 1, 15, 0) && at(cv, 2, 30, 0) && at(cv, 3, 45, 0) && at(cv, 4, 60, 0));
    check("circle: centre and radius", m.paths[2].circle && at(m.paths[2].parts[0], 0, 0, 0) && fabs(m.paths[2].r - 3) < 1e-9);
    check("groups", m.first.size() == 3 && m.first[1] == 0 && m.count[1] == 1 && m.first[2] == 2 && m.count[2] == 1);
    d = model(1, 2); d[0] = 'X';
    check("wrong magic refused", why(d, 3, 3) == "not a vector model");
    d = model(1, 2); d[4] = 6;
    check("other version refused", why(d, 3, 3) == "version");
    d = model(1, 2); d.push_back(0); d.push_back(0); d.push_back(0); d.push_back(0);
    check("length not the file's refused", why(d, 3, 3) == "length");
    d = model(1, 2); d[0x1C + 4] += 200;
    check("a section past the file refused", why(d, 3, 3) == "section length");
    d = model(1, 2);
    check("other counts refused", why(d, 4, 3) == "counts (another build)" && why(d, 3, 2) == "counts (another build)");
    d = model(1, 3);
    check("an unknown command refused", why(d, 3, 3) == "path");
    d = model(3, 2);
    check("a gradient refused", why(d, 3, 3) == "style");
    d = model(1, 2); d.resize(d.size() - 4); d[8] = d.size() / 4 & 255;
    check("a cut file refused", why(d, 3, 3) == "section length");

    // ---- the property archive: root, a (directory) -> b (3 ints), s (string)
    gv::Xar x;
    x.d.assign(0x28, 0); memcpy(&x.d[0], "rax", 4); memcpy(&x.d[0x24], "dpx", 4); x.d[6] = 1;
    const uint32_t nodes[] = { 0x2A, 0, 0, 16,   97, 0, 0, 32,   98, 3 | 16 << 16, 64, 0, 3, 5, (uint32_t)-6, 7,
                               115, 2 | 4 << 16, 0, 0, 0x007A7978 };
    for (size_t i = 0; i < sizeof(nodes) / 4; ++i) u32(x.d, nodes[i]);
    x.d[0x10] = x.d.size();
    check("archive accepted", x.ok());
    std::vector<int> v = x.ints("a.b");
    check("archive: ints by key", v.size() == 3 && v[0] == 5 && v[1] == -6 && v[2] == 7);
    check("archive: string by key", x.str("a.s") == "xyz");
    check("archive: a missing key is empty", x.ints("a.c").empty() && x.str("b").empty() && x.ints("a.s").empty());
    x.d[0x10] = 0;
    check("archive with another length refused", !x.ok());

    // ---- the symbol: type 5 runs program 1: if outDir & 0x80 draw group 1; mirror; if outDir & 0x80 draw group 2
    gv::Display s;
    d = model(1, 2); gv::readXvp(d, 2, 3, 3, s.m);
    s.symbolAt = carrow::mk(10, 20);
    s.program.assign(8, 0); s.steps.assign(8, 8); s.program[5] = 1;
    s.programs.resize(2);
    const int prog[] = { 0, 1, 0x80, 1 << 24 | 9, 5, 0, 0, 1, 0x80, 2 << 24 | 9 };
    s.programs[1].assign(prog, prog + 10);
    std::vector<int> other(s.programs[1]), mix(s.programs[1]);
    mix[9] = 2 << 24 | 8;
    check("program accepted for its model; all its images in another model: emptied (draws nothing); a mix refused",
          gv::program(s.programs[1], 9, s.m) && gv::program(other, 8, s.m) && other.empty() && !gv::program(mix, 9, s.m));
    const int late[] = { 5, 0, 0, 8, 1, 1 << 24 | 9 };   // a side-street test after a mirror
    std::vector<int> lateD3(late, late + 6);
    check("program testing d3 after a mirror refused", !gv::program(lateD3, 9, s.m));
    gv::Items f = gv::symbol(s, 5, 0x80);
    check("program: right draws group 1 at the origin, a fill in 04",
          f.size() == 1 && f[0].kind == gv::kFill && f[0].colour == 4 && pts(f[0].p) == "11,21 13,21 13,23 11,23 11,21");
    f = gv::symbol(s, 5, 0x02);
    check("program: left draws group 2 mirrored: a circle, centre (10, 20), diameter 2 r = 6, in 04",
          f.size() == 1 && f[0].kind == gv::kCircle && f[0].colour == 4 && first(f, 0, 10, 20) && f[0].size == 6);
    s.hud = true; f = gv::symbol(s, 5, 0x02); s.hud = false;
    check("circle on the HUD: 1 px wider", f.size() == 1 && f[0].size == 7);
    check("program: straight draws nothing", gv::symbol(s, 5, 0x01).empty() && gv::symbol(s, 99, 0x80).empty());
    // type 6 runs program 2: if outDir & 0x01 and d3 & 0x02 draw group 1 (BMW's operands low mask bit first)
    const int side[] = { 0, 9, 0x01, 0x02, 1 << 24 | 9 };
    s.program[6] = 2; s.programs.resize(3); s.programs[2].assign(side, side + 5);
    check("program: a side street (d3) drawn only when its bit is set",
          gv::program(s.programs[2], 9, s.m) && gv::symbol(s, 6, 0x01, 0x02).size() == 1 && gv::symbol(s, 6, 0x01, 0x04).empty() &&
          gv::symbol(s, 6, 0x01).empty() && gv::symbol(s, 6, 0x02, 0x02).empty());
    s.graphic = 2 << 24 | 9; s.graphicAt = carrow::mk(4, 5);
    f = gv::graphic(s);
    check("picture (Graphic2D): its image at the element's p1", f.size() == 1 && f[0].kind == gv::kCircle && first(f, 0, 4, 5));
    s.graphic = 0;
    check("no picture, no compass: nothing", gv::graphic(s).empty() && gv::compass(s).empty());
    f.clear(); gv::image(s.m, 2, carrow::mk(10.9, -3.9), false, false, f);
    check("circle centre floored, not rounded (10.9 -> 10, -3.9 -> -4)", f.size() == 1 && first(f, 0, 10, -4));
    f.clear(); gv::image(s.m, 0, carrow::mk(0, 0), false, false, f);
    check("group of all three: the square a fill, the cubic a stroke (218 0A, 219 2, unfiltered, its (0, 0) dropped), "
          "then the circle", f.size() == 3 && f[0].kind == gv::kFill && pts(f[0].p) == "1,1 3,1 3,3 1,3 1,1" &&
          f[1].kind == gv::kStroke && f[1].colour == 0x0A && f[1].size == 2 && pts(f[1].p) == "15,0 30,0 45,0 60,0" &&
          f[2].kind == gv::kCircle);

    // ---- points as the controller rounds them, the viewer's fill filter, the colour tables
    check("rounding: trunc(16 v), floor, up from 5/16", gv::px(10.30) == 10 && gv::px(10.32) == 11 && gv::px(2.3125) == 3 &&
          gv::px(2.3124) == 2 && gv::px(-0.4) == 0 && gv::px(-0.7) == 0 && gv::px(-0.75) == -1);
    const double rep[] = { 0.1, 0.2, 3, 3, 3.2, 3.1, 5, 5 };
    check("points: a repeat after rounding dropped, a first (0, 0) too", pts(gv::pixels(line(rep, 4))) == "3,3 5,5");
    const double slim[] = { 0, 0, 5, 0.4, 10, 0 }, off[] = { 0, 0, 5, 0.5, 10, 0 }, ring[] = { 0, 0, 4, 0.3, 8, 0, 8, 8, 0, 8, 0, 0 };
    check("filter: a point 0.4 px off the chord dropped, 0.5 kept", filtered(slim, 3) == "0,0 10,0" && filtered(off, 3) == "0,0 5,0.5 10,0");
    check("filter: a closed ring split at its middle point", filtered(ring, 6) == "0,0 8,0 8,8 0,8 0,0");
    check("fill colours", gv::fillIndex(0xC0C0C0FF) == 4 && gv::fillIndex(0xC2C2C2FF) == 4 && gv::fillIndex(0x101010FF) == 0x0A &&
          gv::fillIndex(0x121212FF) == 0x0A && gv::fillIndex(0xB5B5B5FF) == 5 && gv::fillIndex(0xB7B7B7FF) == 7 &&
          gv::fillIndex(0xE12237FF) == 2 && gv::fillIndex(0x5C1417FF) == 3 && gv::fillIndex(0x800000FF) == 8 &&
          gv::fillIndex(0x0C0C0C00) == 8 && gv::fillIndex(0x123456FF) == 4);
    check("line colours", gv::lineIndex(0xC0C0C0FF) == 4 && gv::lineIndex(0xC2C2C2FF) == 2 && gv::lineIndex(0x101010FF) == 0x0A &&
          gv::lineIndex(0xE12237FF) == 2 && gv::lineIndex(0x5C1417FF) == 3 && gv::lineIndex(0) == 2);
    check("mirror of outDir, 8 steps", gv::mirrored(1, 8) == 1 && gv::mirrored(2, 8) == 0x80 && gv::mirrored(4, 8) == 0x40 &&
          gv::mirrored(8, 8) == 0x20 && gv::mirrored(0x80, 8) == 2 && gv::mirrored(0x40, 8) == 4);
    check("mirror of outDir, 12 steps", gv::mirrored(1 << 3, 12) == 1u << 9 && gv::mirrored(1 << 11, 12) == 2);
    int t; unsigned o;
    gv::fromAa(7, false, 0, t, o); check("AA turn left", t == 13 && o == 0x04);
    gv::fromAa(10, false, 0, t, o); check("AA sharp right", t == 13 && o == 0x20);
    gv::fromAa(12, false, 0, t, o); check("AA U-turn right", t == 25 && o == 0x40);
    gv::fromAa(22, false, 0, t, o); check("AA off-ramp right", t == 15 && o == 0x80);
    gv::fromAa(1, false, 0, t, o); check("AA straight", t == 11 && o == 1);
    gv::fromAa(34, true, 90, t, o); check("AA roundabout counter-clockwise, exit at 90", t == 21 && o == 1u << 9);
    gv::fromAa(32, true, 90, t, o); check("AA roundabout clockwise, exit at 90", t == 22 && o == 1u << 3);
    gv::fromAa(34, false, 0, t, o); check("AA roundabout without an angle: straight on", t == 21 && o == 1);
    check("side streets: a roundabout's exits by the counter-clockwise rule on either ring (CarPlay writes them so), none "
          "for other manoeuvres",
          gv::sideStreets(34, "90,180,270") == (1u << 9 | 1u << 0 | 1u << 3) && gv::sideStreets(32, "90") == 1u << 9 &&
          gv::sideStreets(34, "") == 0 && gv::sideStreets(7, "90,180") == 0);

    // ---- BMW's phase and view (NavigationEngine's cells, the controller's view mask)
    check("phase: prepare from 700 m, main from 320 m, now from 60 m, unknown without a distance",
          gv::phase(701, false) == 1 && gv::phase(700, false) == 2 && gv::phase(321, false) == 2 && gv::phase(320, false) == 3 &&
          gv::phase(61, false) == 3 && gv::phase(60, false) == 4 && gv::phase(0, false) == 4 && gv::phase(-1, false) == 0);
    check("phase of a destination: now from 25 m", gv::phase(26, true) == 3 && gv::phase(25, true) == 4);
    check("view: far before main; big symbol for roundabouts, forks, exits and a 6WA's plain turns; U-turn view; a 6WB's "
          "turns, straight and the destination stay far", gv::viewOf(21, 2) == gv::kFar && gv::viewOf(21, 3) == gv::kLg && gv::viewOf(22, 4) == gv::kLg &&
          gv::viewOf(19, 3) == gv::kLg && gv::viewOf(15, 3) == gv::kLg && gv::viewOf(16, 3) == gv::kLg && gv::viewOf(25, 3) == gv::kUta &&
          gv::viewOf(13, 4, true) == gv::kLg && gv::viewOf(13, 4) == gv::kFar && gv::viewOf(13, 2, true) == gv::kFar && gv::viewOf(11, 3) == gv::kFar && gv::viewOf(3, 4) == gv::kFar);
    gv::Item it; it.kind = gv::kFill; it.rgba = 0xC0C0C0FF;
    bool lg = gv::guidingArrow(it, 2401), far = gv::guidingArrow(it, 2204);
    it.kind = gv::kStroke;
    const bool stroke = gv::guidingArrow(it, 2204);
    it.kind = gv::kCircle; it.rgba = 0x323232FF;
    const bool disc = gv::guidingArrow(it, 2201);
    it.kind = gv::kFill;
    const bool fill32 = gv::guidingArrow(it, 2401);
    it.rgba = 0x202020FF; lg = lg && gv::guidingArrow(it, 2204);
    it.rgba = 0xE12237FF; far = far || gv::guidingArrow(it, 2401);
    check("category: 0xC0C0C0 fills in x401 and its strokes anywhere, white / 0x202020 fills, 0x323232 circles are the "
          "guiding arrow; the rest the icon", lg && !far && stroke && disc && !fill32);

    // ---- the lane row in an element 0..200: pitch 20..40, margins 2 / 3, centred, borders, window of 8
    s.lane.assign(289, 0);
    s.lane[3] = 20 | 40 << 16; s.lane[4] = 2 | 3 << 16; s.lane[8] = 1 | 3 << 16;
    const int img[4][3] = { { gv::kLaneRecommended, 1, 0 }, { gv::kLaneDivider + gv::kDashed, 1, 0 },
                            { gv::kLaneDivider + gv::kBorder, 1, 2 }, { gv::kLaneUsage + gv::kDots, 1, 8 } };
    for (int i = 0; i < 4; ++i) { s.lane[1 + 4 * img[i][0]] = 2 | img[i][2] << 24; s.lane[2 + 4 * img[i][0]] = img[i][1] << 24 | 9; }
    s.laneX0 = 0; s.laneX1 = 200; s.laneY0 = 0;
    std::vector<bool> take(3, false); take[1] = true;
    f = gv::lanes(s, take);
    check("3 lanes: pitch 40 centred, the middle one recommended, dashes between, borders outside",
          f.size() == 5 && first(f, 0, 100, 1) && first(f, 1, 38, 1) && first(f, 2, 80, 1) && first(f, 3, 120, 1) && first(f, 4, 162, 1));
    take.assign(10, false); take[0] = true;
    f = gv::lanes(s, take);
    check("10 lanes: a window of 8, the right edge cut (dots, no border)",
          f.size() == 10 && first(f, 0, 16, 1) && first(f, 1, 176, 1) && first(f, 2, 2, 1) && first(f, 3, 28, 1) && first(f, 9, 172, 1));
    check("no lanes, nothing", gv::lanes(s, std::vector<bool>()).empty());
    s.lane[5] = 40 << 16; s.lane[7] = (int)0x800000FF;
    take.assign(3, false); take[1] = true;
    f = gv::lanes(s, take);
    check("the row's background first, in 08, as wide as the lanes, 0 to 40 high", f.size() == 6 && f[0].kind == gv::kFill &&
          f[0].colour == 8 && pts(f[0].p) == "39,0 159,0 159,40 39,40" && first(f, 1, 100, 1));
    s.lane[7] = (int)0xBCBCBCFF;
    const int onCluster = gv::lanes(s, take)[0].colour;
    s.hud = true;
    check("the lane row's 05 (orange on the HUD by day) is 04 on the HUD, 05 on the cluster",
          onCluster == 5 && gv::lanes(s, take)[0].colour == 4);
    s.hud = false;

    // ---- a view with a picture (type 4) and a compass (type 18) whose record the archive lacks
    char dir[] = "/tmp/gvXXXXXX";
    const std::string db = std::string(mkdtemp(dir)) + "/gvStyleDB";
    mkdir(db.c_str(), 0700);
    const int ver[] = { 7, 1 }, both[] = { 0, 0, 0, 0,  0, 0, 4, 0, 1 << 24 | 9,  0, 0, 18, 0, 5 };
    xar(db + "/manifest.xar", "styledb.version.structure", ver, 2);
    xar(db + "/GVDefault_ImageProperty.xar", "model.x", ver, 1);
    xar(db + "/GVDefault_GuidingDay.xar", "guiding.*.viewStyle2201", both, 14);
    const char* refused = gv::load(dir, 2201, s);
    check("a view with a picture and a compass without its record: refused", refused && !strcmp(refused, "compass"));

    printf("%d/%d checks passed\n", g_n - g_fail, g_n);
    return g_fail ? 1 : 0;
}
