// Host test of nbt_remote's pure parts: web.hpp, ccs.hpp, shots.hpp, remote_conf.hpp.
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//   g++ -std=gnu++98 -Wall -Wextra -fsanitize=address,undefined -Isrc/remote -Isrc/android_auto/knob/ref
//       src/remote/test_remote_host.cpp -lz -o /tmp/trh && /tmp/trh [WalServer libz.so.2]
#include "car/ccs_decoder.hpp"
#include "ccs.hpp"
#include "frame.hpp"
#include "remote_conf.hpp"
#include "shots.hpp"
#include "wal_fast.hpp"
#include "wal_grab.h"
#include "nv_screen.hpp"
#include "update.hpp"
#include "folder.hpp"
#include "menu.hpp"
#include "volume.hpp"
#include "pipeline.hpp"
#include "web.hpp"
using std::string;

static int g_fail = 0, g_n = 0;
static void check(const char* what, bool ok) { ++g_n; if (!ok) { ++g_fail; printf("FAIL %s\n", what); } }
static string hex(const string& s) { string o; char b[3]; for (size_t i = 0; i < s.size(); ++i) { snprintf(b, 3, "%02x", (uint8_t)s[i]); o += b; } return o; }
static string hex(const ccs::Out& o) { return hex(string((const char*)o.d, 7)); }

static void testWeb() {
    web::Request r;
    const string get = "GET /stream/idrive?seq=4 HTTP/1.1\r\nHost: a:8080\r\nAuthorization: Basic YWRtaW46YWRtaW4=\r\n\r\n";
    check("request", web::parseRequest(get + "GET", &r) == (long)get.size() && r.method == "GET" && r.path == "/stream/idrive" && r.query == "seq=4" && r.header("host") == "a:8080");
    bool part = true;
    for (size_t i = 0; i < get.size(); ++i) part = part && web::parseRequest(get.substr(0, i), &r) == 0;
    check("in pieces: not yet", part);
    const string post = "POST /password HTTP/1.1\r\nContent-Length: 11\r\n\r\na=b%20c&d=+";
    check("a form", web::parseRequest(post, &r) == (long)post.size() && web::fields(r.body)["a"] == "b c" && web::fields(r.body)["d"] == " ");
    check("no request", web::parseRequest("hello\r\n\r\n", &r) < 0 && web::parseRequest("GET x HTTP/1.1\r\n\r\n", &r) < 0);
    check("too long", web::parseRequest(string(web::kMaxHeader + 1, 'a'), &r) < 0 && web::parseRequest("POST / HTTP/1.1\r\nContent-Length: 99999999\r\n\r\n", &r) < 0);
    check("login", web::authorized("Basic YWRtaW46YWRtaW4=", "admin:admin") && !web::authorized("Basic YWRtaW46YWRtaW4=", "admin:admin2") &&
          !web::authorized("Basic YWRtaW46YWRtaW4=", "admin:admi") && !web::authorized("", "admin:admin") && !web::authorized("Basic !", "admin:admin"));
    web::parseRequest("GET / HTTP/1.1\r\nHost: 169.254.199.99:8080\r\nOrigin: http://169.254.199.99:8080\r\n\r\n", &r);
    check("our own page", web::sameOrigin(r));
    web::parseRequest("GET / HTTP/1.1\r\nHost: 169.254.199.99:8080\r\nOrigin: http://other.example\r\n\r\n", &r);
    check("another site's page", !web::sameOrigin(r));
    check("sha1", hex(web::sha1("abc")) == "a9993e364706816aba3e25717850c26c9cd0d89d" && hex(web::sha1(string(1000, 'a'))) == "291e9a6c66994949b57ba5e650361e98fc36b1ba");
    check("WebSocket accept (RFC 6455)", web::wsAccept("dGhlIHNhbXBsZSBub25jZQ==") == "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=");
    int op = 0;
    string d;
    const string frame("\x81\x85\x37\xfa\x21\x3d\x7f\x9f\x4d\x51\x58", 11);
    check("a masked frame (RFC 6455)", web::wsParse(frame + "x", &op, &d) == 11 && op == 1 && d == "Hello" && web::wsParse(frame.substr(0, 10), &op, &d) == 0);
    check("an unmasked one is refused", web::wsParse(web::wsFrame(1, "Hello"), &op, &d) < 0);
    check("paths", web::safePath("/static/a.js") && !web::safePath("/../x") && !web::safePath("/a\\b"));
    check("mime", !strcmp(web::mime("/a/b.css"), "text/css; charset=utf-8") && !strcmp(web::mime("/x"), "application/octet-stream"));
    web::Map t;
    t["Save"] = "Salvare"; t["_n"] = "7"; t["_code"] = "x[[Save]]";
    check("tokens", web::replaceTokens("a [[Save]] [[Other text]] = [[_n]]; b[[c", t) == "a Salvare Other text = 7; b[[c");
    check("a token's value is not looked at again", web::replaceTokens("[[_code]]", t) == "x[[Save]]");
    web::Map j;
    check("JSON", web::Json::parse("{ \"a\": \"x\\n\\u0103\\ud83d\\ude00\\\"\", \"b\": { \"name\": \"N\", \"p\": true }, \"n\": -3 }", &j) &&
          j["a"] == "x\n\xc4\x83\xf0\x9f\x98\x80\"" && j["b/name"] == "N" && j["b/p"] == "true" && j["n"] == "-3");
    check("no JSON", !web::Json::parse("{\"a\":}", &j) && !web::Json::parse("{\"a\":\"b\"", &j) && !web::Json::parse("", &j) && !web::Json::parse("{\"a\":[1]}", &j));
    check("quote", web::Json::quote("a\"\\\n") == "\"a\\\"\\\\\\u000a\"");
    check("url", web::urlDecode(web::urlEncode("Parol\xc4\x83 & 1%")) == "Parol\xc4\x83 & 1%");
}
// iDrive and the real knob, after iDrive's own code (ccs.hpp). The confirmation comes when confirm() is called.
struct Idrive {
    uint16_t at, knob, start;   // iDrive's last position, the knob's, the configuration's
    bool asked;
    int turned, jumps;
    Idrive() : at(0x1234), knob(0x1234), start(0x7FFF), asked(false), turned(0), jumps(0) {}
    void get(const ccs::Out& o) {
        if (o.fkt != 0xC10) return;
        const uint16_t pos = (uint16_t)(o.d[3] << 8 | o.d[4]);
        if (o.d[2] == 0xFF) { asked = true; return; }
        if (o.d[6]) { start = 0x7FFF; asked = true; return; }
        const int n = (int16_t)(pos - at);
        turned += n;
        jumps += n > 20 || n < -20;
        at = pos;
    }
    bool confirm() { if (!asked) return false; asked = false; at = knob = start; return true; }
    ccs::Out real(int n) {
        knob = (uint16_t)(knob + n);
        const ccs::Out o = { 0xC10, { 1, 0x1D, 0x22, (uint8_t)(knob >> 8), (uint8_t)knob, 0x1E, 0 } };
        get(o);
        return o;
    }
};
// ours, iDrive, nbt_knob's decoder (which gives the turns to the phone), in 10 ms steps
struct Bench {
    ccs::Controller c;
    Idrive h;
    nbt::car::CcsDecoder d;
    int phone, after;        // after: ms until the knob confirms
    bool tells;              // we see the confirmation
    long long now, due;
    Bench(int a, bool t) : phone(0), after(a), tells(t), now(1000), due(0) {}
    void give(const std::vector<ccs::Out>& m) {
        nbt::car::CcsEvent e[nbt::car::CCS_MAX_RESET_EVENTS];
        for (size_t i = 0; i < m.size(); ++i) {
            h.get(m[i]);
            const int n = d.feed(0xE5, 1, m[i].fkt, 0xC, m[i].d, 7, e, 14);
            for (int q = 0; q < n; ++q) phone += e[q].delta;
        }
        if (h.asked && !due) due = now + after;
    }
    void pass(int ms) {
        for (const long long to = now + ms; now < to;) {
            now += 10;
            std::vector<ccs::Out> m;
            if (due && now >= due) { due = 0; if (h.confirm() && tells) c.configured(now, &m); }
            c.tick(now, &m);
            give(m);
        }
    }
    void turn(int n) { std::vector<ccs::Out> m; c.turn(n, now, &m); give(m); }
};
static void testController() {
    ccs::Controller c;
    std::vector<ccs::Out> o;
    const uint8_t key24[7] = { 1, 0x1D, 0x24, 0, 0, 0, 1 }, key68[7] = { 1, 0x1D, 0x68, 0, 0, 0, 1 }, keyFD[7] = { 1, 0x1D, 0xFD, 0, 0, 0, 1 };
    c.seen(0xC20, key24);
    c.key(ccs::kBack, true, &o);
    c.key(ccs::kBack, true, &o);
    c.key(ccs::kBack, false, &o);
    check("BACK as the car's (car log)", o.size() == 2 && o[0].fkt == 0xC20 && hex(o[0]) == "011d2501000002" && hex(o[1]) == "011d2600000002");
    o.clear();
    c.seen(0xC20, key68);
    c.key(ccs::kTiltRight, true, &o);
    c.key(ccs::kTiltRight, false, &o);
    check("tilt right as the car's (car log)", o.size() == 2 && hex(o[0]) == "011d6901021d01" && hex(o[1]) == "011d6a00001d01");
    for (int tells = 0; tells < 2; ++tells) {
        Bench b(30, tells != 0);
        const int steps[] = { 1, 1, 1, -1, -1, 3, -3, 1 };
        int wrong = 0;
        for (size_t k = 0; k < sizeof(steps) / sizeof(steps[0]); ++k) {   // each alone
            const int was = b.h.turned, phone = b.phone;
            b.turn(steps[k]);
            b.pass(600);
            wrong += b.h.turned - was != steps[k] || (k && b.phone - phone != steps[k]);
            b.pass(1400);
            wrong += b.h.turned - was != steps[k];
        }
        check(tells ? "turns one by one, the knob's confirmation seen" : "turns one by one, the confirmation not seen", !wrong && !b.h.jumps);
        int was = b.h.turned;
        for (int k = 0; k < 8; ++k) { b.turn(k < 5 ? 1 : -1); b.pass(60); }
        b.pass(700);
        check("quick ones: all of them", b.h.turned == was + 2 && !b.h.jumps);
        b.pass(2000);
        was = b.h.turned;
        const ccs::Out r = b.h.real(1);
        check("the real knob after ours: one", b.h.turned == was + 1);
        b.c.seen(0xC10, r.d);
        const int count = b.h.turned;
        std::vector<ccs::Out> m;
        b.c.turn(-1, b.now, &m);
        b.give(m);
        check("ours right after the real one: at once", m.size() == 1 && b.h.turned == count - 1);
        b.pass(3000);
        b.h.start = 0x0005; b.h.asked = true; b.due = b.now + 10;      // iDrive configures the knob for another list
        b.pass(200);
        was = b.h.turned;
        b.turn(2);
        b.pass(900);
        if (tells) check("after iDrive's own configuration", b.h.turned == was + 2 && !b.h.jumps);
    }
    ccs::Controller all;
    nbt::car::CcsDecoder d;
    nbt::car::CcsEvent e[nbt::car::CCS_MAX_RESET_EVENTS];
    int keys = 0;
    o.clear();
    for (int k = ccs::kMenu; k <= ccs::kTiltLeft; ++k) { all.key(k, true, &o); all.key(k, false, &o); }
    for (size_t i = 0; i < o.size(); ++i) keys += d.feed(0xE5, 1, o[i].fkt, 0xC, o[i].d, 7, e, 14);
    check("every key down and up", keys == 2 * (ccs::kTiltLeft - ccs::kMenu + 1));
    c.seen(0xC20, keyFD);
    o.clear();
    c.key(ccs::kMenu, true, &o); c.key(ccs::kMenu, false, &o);
    check("the counter never is FF", o[0].d[2] == 0xFE && o[1].d[2] == 0x00);
    using namespace ccs;
    check("iDrive in front", wayOf(kMenu, false, true, true) == kToIdrive && wayOf(kBack, false, true, true) == kBackOnIdrive &&
          wayOf(kBack, false, false, false) == kToIdrive && wayOf(kTiltDown, false, true, true) == kToIdrive);
    check("the phone's page", wayOf(kMenu, true, true, true) == kLeave && wayOf(kBack, true, true, true) == kBackOnPhone &&
          wayOf(kPush, true, true, true) == kToPhone && wayOf(kTiltLeft, true, true, true) == kToPhone && wayOf(kRadio, true, true, true) == kToIdrive);
    check("the phone's page without a phone", wayOf(kMenu, true, false, true) == kLeave && wayOf(kBack, true, false, true) == kLeave);
    check("the phone's keys", phoneKey(kTiltRight) == 22 && phoneKey(kPush) == 23 && phoneKey(kBack) == 4);
}
// the first turn after MENU: iDrive has given the knob 7FFF to start from (car logs, discussion 495)
static int turnAfter(const uint8_t key[7], int before, int pos) {
    nbt::car::CcsDecoder d;
    nbt::car::CcsEvent e[nbt::car::CCS_MAX_RESET_EVENTS];
    const int at[2] = { 0x7FFF, 0x7FFF + before };
    for (int i = 0; i < 2; ++i) {
        const uint8_t t[7] = { 1, 0x1D, 9, (uint8_t)(at[i] >> 8), (uint8_t)at[i], 0x1E, 0 };
        d.feed(0xE5, 1, 0xC10, 0xC, t, 7, e, 14);
    }
    if (key) d.feed(0xE5, 1, 0xC20, 0xC, key, 7, e, 14);
    const uint8_t t[7] = { 1, 0x1D, 10, (uint8_t)(pos >> 8), (uint8_t)pos, 0x1E, 0 };
    const int n = d.feed(0xE5, 1, 0xC10, 0xC, t, 7, e, 14);
    return n && e[n - 1].kind == 2 ? e[n - 1].delta : 0;
}
static void testFirstTurn() {
    const uint8_t menu[7] = { 1, 0x1D, 0x30, 1, 0, 0, 1 }, push[7] = { 1, 0x1D, 0x30, 0, 0, 0x1E, 1 };
    int wrong = 0;
    for (int before = -60; before <= 60; ++before) {
        wrong += turnAfter(menu, before, 0x8000) != 1 || turnAfter(menu, before, 0x7FFE) != -1 || turnAfter(menu, before, 0x8001) != 2;
        for (int n = -5; n <= 5; ++n) wrong += n && turnAfter(0, before, 0x7FFF + before + n) != n;   // no key: as it is
        for (int n = -5; n <= 5; ++n) wrong += n && turnAfter(push, before, 0x7FFF + before + n) != n;
        if (before > 3) wrong += turnAfter(menu, before, 0x7FFF + before + 1) != 1;   // MENU without a new start position
    }
    check("the first turn after MENU: the way it was turned", !wrong);
    check("... after a push with a new start position", turnAfter(push, 39, 0x8000) == 1 && turnAfter(push, -9, 0x7FFE) == -1);
    check("... from another start position: not a jump", turnAfter(menu, 30, 0x0006) == 0);
    check("... a quick one: all of it", turnAfter(menu, 20, 0x7FFF + 8) == 8 && turnAfter(menu, 20, 0x7FFF - 7) == -7);
}
static void testShots() {
    shots::Plan p;
    check("nobody looks: none", p.wait(1000, 0, 10) == -1);
    p.key(1000);
    check("nor after a key", p.wait(2000, 0, 10) == -1);
    p = shots::Plan();
    check("the first at once", p.wait(1000, 1, 10) == 0);
    p.start(1000);
    check("one at a time", p.wait(1100, 1, 10) == -1);
    p.end(1060, 40, true);
    check("the next a second after the last began", p.wait(1060, 1, 10) == 940);
    p.key(1400);
    check("after a key soon", p.wait(1400, 1, 10) == shots::kAfterKey && p.wait(1500, 1, 10) == 0);
    p.start(1450); p.end(1500, 40, true);
    check("then as often as a page may ask for", p.wait(1500, 1, 10) == 50 && p.wait(1500, 1, 5) == 150);
    check("for a while", p.wait(2400, 1, 10) == 0 && p.wait(2600, 0.1, 10) > 8000);
    p = shots::Plan();
    p.start(1000); p.end(1800, 700, true);
    check("the screen gets twice as long as the picture took", p.wait(1800, 10, 10) == 1400);
    p.key(1810);
    check("but a key does not wait for that", p.wait(1810, 10, 10) == shots::kAfterKey);
    p.start(1850); p.end(2550, 700, true);
    check("after a key as long as it took", p.wait(2550, 10, 10) == 700);
    p.start(3200); p.end(13200, 0, false);
    check("after a failure 3 s", p.wait(13200, 5, 10) == shots::kFailGap);
    p = shots::Plan();
    p.start(1000); p.end(1050, 50, true, true);
    check("from the GPU, no key: as ever", !p.eager(1060) && p.wait(1060, 1, 30) == 940);
    p.key(1600);
    check("a key: at once", p.eager(1600) && p.wait(1600, 1, 30) == 0);
    p.start(1600); p.end(1641, 41, true, true);
    check("then at once again, for the next frame", p.eager(1641) && p.wait(1641, 1, 30) == 0);
    p.start(1641); p.end(1651, 10, true, true);
    check("not more than a page may ask for", p.wait(1651, 1, 30) == 23);
    p.start(2780); p.end(2810, 30, true, true);
    check("after a while: as ever", !p.eager(2810) && p.wait(2810, 1, 30) == 970);
    p.key(3000); p.start(3000); p.end(3100, 0, false, true);
    check("a failure: 3 s all the same", p.wait(3100, 1, 30) == shots::kFailGap);
    p = shots::Plan();
    p.soon();
    check("asked for without a page", p.wait(5, 0, 10) == 0);
}
static frame::Image picture(int w, int h) {
    frame::Image m;
    m.w = w; m.h = h;
    for (int i = 0; i < w * h; ++i) m.px.push_back(0xFF000000u | (uint32_t)(i * 7 + i / 97 * 65793 + (i >> 9)) % 0x1000000u);
    return m;
}
// QOI's bytes back into pixels, from its specification
static bool readQoi(const string& s, size_t n, std::vector<uint32_t>* px) {
    uint32_t seen[64] = { 0 };
    uint8_t r = 0, g = 0, b = 0;
    size_t at = 0;
    px->clear();
    while (px->size() < n) {
        if (at >= s.size()) return false;
        const uint8_t v = (uint8_t)s[at++];
        int run = 1;
        if (v == 0xFE) { r = (uint8_t)s[at]; g = (uint8_t)s[at + 1]; b = (uint8_t)s[at + 2]; at += 3; }
        else if (v == 0xFF) return false;
        else if (v >> 6 == 0) { r = (uint8_t)seen[v]; g = (uint8_t)(seen[v] >> 8); b = (uint8_t)(seen[v] >> 16); }
        else if (v >> 6 == 1) { r = (uint8_t)(r + (v >> 4 & 3) - 2); g = (uint8_t)(g + (v >> 2 & 3) - 2); b = (uint8_t)(b + (v & 3) - 2); }
        else if (v >> 6 == 2) { const uint8_t w = (uint8_t)s[at++]; const int d = (v & 63) - 32; r = (uint8_t)(r + d + (w >> 4) - 8); g = (uint8_t)(g + d); b = (uint8_t)(b + d + (w & 15) - 8); }
        else run = (v & 63) + 1;
        const uint32_t c = 0xFF000000u | (uint32_t)b << 16 | (uint32_t)g << 8 | r;
        seen[(r * 3 + g * 5 + b * 7 + 255 * 11) & 63] = c;
        while (run--) px->push_back(c);
    }
    return px->size() == n && at == s.size();
}
static bool same(const frame::Image& a, const frame::Image& b) { return a.w == b.w && a.h == b.h && a.px == b.px; }
static void testFrames() {
    frame::Image a = picture(64, 40), b = a, c;
    check("a picture there and back", frame::readPng(frame::writePng(a, a.all()), &c) && same(a, c));
    check("no change", frame::changed(a, b).empty());
    b.px[64 * 10 + 20] ^= 0x100;
    b.px[64 * 12 + 5] ^= 0x10000;
    const frame::Rect r = frame::changed(a, b);
    check("the box that changed", r.x == 5 && r.y == 10 && r.w == 16 && r.h == 3);
    frame::Image part;
    bool ok = frame::readPng(frame::writePng(b, r), &part) && part.w == 16 && part.h == 3;
    for (int y = 0; ok && y < r.h; ++y) memcpy(&a.px[(size_t)(64 * (r.y + y) + r.x)], &part.px[(size_t)(16 * y)], 64);
    check("the old one with that part is the new one", ok && same(a, b));
    check("another size: all of it", frame::changed(picture(10, 10), b).w == 64 && frame::changed(frame::Image(), b).h == 40);
    std::vector<uint32_t> q;
    ok = readQoi(frame::writeQoi(b, r), 48, &q);
    for (int i = 0; ok && i < 48; ++i) ok = q[(size_t)i] == part.px[(size_t)i];
    check("the part as QOI", ok);
    srand(1);
    for (int t = 0; ok && t < 200; ++t) {   // runs, small steps, colours seen before, anything
        frame::Image m;
        m.w = 1 + rand() % 90; m.h = 1 + rand() % 9;
        uint32_t col = 0xFF000000u;
        for (int i = 0; i < m.w * m.h; ++i) {
            const int k = rand() % 8;
            if (k == 0) col = 0xFF000000u | (uint32_t)(rand() & 0xFFFFFF);
            else if (k == 1) col = 0xFF000000u | ((col + 0x010101u * (uint32_t)(rand() % 3)) & 0xFFFFFFu);
            else if (k == 2 && i > 5) col = m.px[(size_t)(i - 5)];
            m.px.push_back(col);
        }
        ok = readQoi(frame::writeQoi(m, m.all()), m.px.size(), &q) && q == m.px;
    }
    check("QOI of all kinds of pictures", ok);
    const uint32_t gl[4] = { 0x00030201, 0x11060504, 0x22090807, 0x330c0b0a };
    c.w = c.h = 2;
    frame::fromGl(gl, &c);
    check("from glReadPixels: turned over, opaque", c.px[0] == 0xFF090807 && c.px[1] == 0xFF0c0b0a && c.px[2] == 0xFF030201 && c.px[3] == 0xFF060504);
    const string png = frame::writePng(b, b.all());
    bool bad = true;
    for (size_t i = 0; i < png.size(); i += 5) bad = bad && !frame::readPng(png.substr(0, i), &c);
    for (size_t i = 8; i < png.size(); i += 3) { string x = png; x[i] = (char)(x[i] ^ 0x55); frame::readPng(x, &c); }   // no crash
    check("cut off: not taken", bad);
    frame::History h;
    h.add(1, b.all());
    h.add(2, frame::Rect(1, 1, 2, 2));
    h.add(3, frame::Rect(10, 5, 2, 2));
    frame::Rect s = h.since(1, b);
    check("what a page with an older one needs", s.x == 1 && s.y == 1 && s.w == 11 && s.h == 6 && h.since(2, b).x == 10 && h.since(3, b).empty());
    check("a page with none, or one too old: all", h.since(-1, b).w == 64 && h.since(0, b).w == 64);
    for (int i = 4; i < 60; ++i) h.add(i, frame::Rect(i, 0, 1, 1));
    check("long ago: all", h.since(20, b).w == 64 && h.since(30, b).x == 31 && h.since(30, b).w == 29);
}
// WalServer and libz.so.2 as they lie in memory: their files' two segments each (the libz one given, or made up)
class FileMemory : public walfast::Memory {
public:
    struct Part { uint32_t at; string d; bool rw; };
    std::vector<Part> parts;
    int writes;
    bool refuse, forget;
    FileMemory() : writes(0), refuse(false), forget(false) {}
    void add(uint32_t at, const string& d, bool rw) { Part p = { at, d, rw }; parts.push_back(p); }
    Part* find(uint32_t at, int n) { for (size_t i = 0; i < parts.size(); ++i) if (at >= parts[i].at && at + (uint32_t)n <= parts[i].at + parts[i].d.size()) return &parts[i]; return 0; }
    bool read(uint32_t at, void* p, int n) { Part* s = find(at, n); if (s) memcpy(p, s->d.data() + (at - s->at), (size_t)n); return s != 0; }
    bool write(uint32_t at, const void* p, int n) {
        Part* s = find(at, n);
        ++writes;
        if (!s || !s->rw || refuse) return false;
        if (!forget) s->d.replace(at - s->at, (size_t)n, (const char*)p, (size_t)n);
        return true;
    }
    uint32_t word(uint32_t at) { uint32_t v = 0; read(at, &v, 4); return v; }
};
static string fileOf(const char* name) {
    string s;
    char b[4096];
    size_t n;
    FILE* f = fopen(name, "rb");
    while (f && (n = fread(b, 1, sizeof(b), f)) > 0) s.append(b, n);
    if (f) fclose(f);
    return s;
}
static void testFast(const char* wal, const char* libz) {
    const uint32_t base = 0xb0300000u, entry9 = base + walfast::kTable + 108;
    FileMemory m;
    string w, z;
    if (wal && libz) {
        w = fileOf(wal);
        z = fileOf(libz);
        check("the car's WalServer", w.size() == 109900);
        m.add(0x8048000, w.substr(0, 0x1a098), false);
        m.add(0x8063098, w.substr(0x1a098, 0xcb4), true);
        m.add(base, z.substr(0, 0xfb24), false);
        string d = z.substr(0xfb3c, 0x2b4);
        for (int i = 0; i < 10; ++i) { uint32_t f; memcpy(&f, &d[0xfb60 - 0xfb3c + 12 * i + 8], 4); f += base; memcpy(&d[0xfb60 - 0xfb3c + 12 * i + 8], &f, 4); }   // as the loader
        m.add(base + 0x10b3c, d, true);
        check("its pointer to deflateInit_ before the first picture", m.word(walfast::kSlot) == walfast::kStub);
    } else {
        m.add(walfast::kCall, string("\x6a\x09\x50\xe8\xdd\x28\xff\xff", 8), false);
        const uint32_t stub = walfast::kStub;
        m.add(walfast::kSlot, string((const char*)&stub, 4), true);
        string d;
        for (int i = 0; i < 10; ++i) { const walfast::Entry e = walfast::loaded(i, base); d.append((const char*)&e, sizeof(e)); }
        m.add(base + walfast::kTable, d, true);
    }
    check("before the first picture: later", walfast::set(&m, true) == "not yet" && walfast::set(&m, false).empty() && !m.writes);
    const uint32_t init = base + walfast::kInit;
    m.write(walfast::kSlot, &init, 4);
    m.writes = 0;
    const std::vector<FileMemory::Part> was = m.parts;
    check("fast", walfast::set(&m, true).empty() && m.writes == 1);
    check("9 is as 1", m.word(entry9) == 0x00040004 && m.word(entry9 + 4) == 0x00040008 && m.word(entry9 + 8) == base + 0x382b);
    check("again: nothing to do", walfast::set(&m, true).empty() && m.writes == 1);
    check("and back", walfast::set(&m, false).empty() && m.writes == 2);
    bool asWas = true;
    for (size_t i = 0; i < was.size(); ++i) asWas = asWas && was[i].d == m.parts[i].d;
    check("byte for byte as it was", asWas);
    m.refuse = true;
    check("refused: said so", !walfast::set(&m, true).empty());
    m.refuse = false; m.forget = true;
    check("not taken: said so", !walfast::set(&m, true).empty());
    m.forget = false;
    const uint32_t other = 0x12345678;
    m.write(base + walfast::kTable + 36, &other, 4);
    m.writes = 0;
    check("another zlib: hands off", !walfast::set(&m, true).empty() && !m.writes);
    const uint32_t wild = 0x41c2 + 0x12340000;
    m.write(walfast::kSlot, &wild, 4);
    m.writes = 0;
    check("a pointer to somewhere else: hands off", !walfast::set(&m, true).empty() && !m.writes);
}
static int readPart(void* m, unsigned at, void* to, unsigned n) { return ((FileMemory*)m)->read(at, to, (int)n); }
static void testGrab() {   // the whole of it ran inside WalServer's own code on a PC; here: what is not as expected is refused
    const uint32_t frame_ = 0x8047800, pic = frame_ - 0x58, path = 0x8066730;
    uint32_t stack[256];
    for (int i = 0; i < 256; ++i) stack[i] = 0x80586f1u + (uint32_t)i % 3;   // much that only looks like it
    const uint32_t f[11] = { 0x80586f1, path, 0x101, 0666, 7, 8, pic, frame_, 0x8051e9c, pic, path };
    memcpy(stack + 100, f, sizeof(f));
    FileMemory m;
    uint32_t image[4] = { 0, 1280, 480, 3 }, ref[2] = { 0x8070000, 1 }, buf[3] = { 1, 1280 * 480 * 4, 0x9000000 };
    m.add(pic, string((const char*)image, 16), true);
    m.add(frame_ - 0x20, string((const char*)ref, 8), true);
    m.add(0x8070000, string((const char*)buf, 12), true);
    const uint32_t server = 0x8100000;
    m.add(frame_ + 8, string((const char*)&server, 4), true);
    wal_picture p;
    check("the picture in the window server's memory", !wal_find(readPart, &m, stack, sizeof(stack), path, &p) && p.width == 1280 && p.height == 480 && p.pixels == 0x9000000 && p.height_at == pic + 8 && p.server == server);
    check("another path", wal_find(readPart, &m, stack, sizeof(stack), path + 4, &p) != 0);
    check("not there", wal_find(readPart, &m, stack, 400, path, &p) != 0 && wal_find(readPart, &m, stack, 0, path, &p) != 0);
    bool refused = true;
    for (int i = 0; i < 11; ++i) if (i != 4 && i != 5) { stack[100 + i] ^= 4; refused = refused && wal_find(readPart, &m, stack, sizeof(stack), path, &p); stack[100 + i] ^= 4; }
    check("any other value on its stack", refused);
    const uint32_t other = 1281;
    m.write(pic + 4, &other, 4);
    check("a size that does not fit its buffer", wal_find(readPart, &m, stack, sizeof(stack), path, &p) != 0);
}
static bool unQoi(const string& s, std::vector<uint32_t>* px) {   // as the page does it
    const uint8_t* b = (const uint8_t*)s.data();
    const uint8_t* const end = b + s.size();
    uint32_t seen[64] = { 0 }, c = 0xFF000000u;
    size_t i = 0;
    while (b < end) {
        const int v = *b++;
        int r = (int)(c & 255), g = (int)(c >> 8 & 255), l = (int)(c >> 16 & 255);
        size_t n = 1;
        if (v == 0xFF) { const int w = *b++; i += w < 0x80 ? (size_t)w + 1 : (size_t)((w & 127) << 8 | *b++) + 129; continue; }
        if (v == 0xFE) { r = b[0]; g = b[1]; l = b[2]; b += 3; }
        else if (v < 0x40) { c = seen[v]; r = (int)(c & 255); g = (int)(c >> 8 & 255); l = (int)(c >> 16 & 255); }
        else if (v < 0x80) { r += (v >> 4 & 3) - 2; g += (v >> 2 & 3) - 2; l += (v & 3) - 2; }
        else if (v < 0xC0) { const int w = *b++, dg = (v & 63) - 32; r += dg + (w >> 4) - 8; g += dg; l += dg + (w & 15) - 8; }
        else n = (size_t)(v & 63) + 1;
        c = 0xFF000000u | (uint32_t)(l & 255) << 16 | (uint32_t)(g & 255) << 8 | (uint32_t)(r & 255);
        seen[((c & 255) * 3 + (c >> 8 & 255) * 5 + (c >> 16 & 255) * 7 + 255 * 11) & 63] = c;
        while (n--) { if (i >= px->size()) return false; (*px)[i++] = c; }
    }
    return i <= px->size();
}
struct Words {   // a memory of single words, and one file
    std::map<uint32_t, uint32_t> w;
    std::string file;
    uint32_t base;
    Words() : base(0xB0300000u) {}
    static int read(void* u, unsigned at, void* to, unsigned n) {
        Words* const m = (Words*)u;
        if (at >= m->base && at + n <= m->base + m->file.size() && !m->w.count(at)) { memcpy(to, &m->file[at - m->base], n); return 1; }
        for (unsigned i = 0; i < n; i += 4) { if (!m->w.count(at + i)) return 0; memcpy((char*)to + i, &m->w[at + i], 4); }
        return 1;
    }
};
static void testGpu(const char* egl) {   // egl: the car's libEGL.so
    nv::Desc d;
    Words m;
    uint32_t image = 0;
    const uint32_t wal = 0x8100000, surface = 0x8200000, device = 0x8300000, table = 0x8400000, objects = 0x8500000, handle = 6u << 27 | 5 << 14 | 2;
    check("what the driver imports: its size", sizeof(nv::Desc) == 0x40);
    for (int k = 0; k < 3; ++k) {
        const uint32_t i = 0x8600000 + 0x100 * k;
        for (int q = 0; q < 0x88; q += 4) m.w[i + q] = 0;
        m.w[i] = device; m.w[i + 0xc] = 0x258000; m.w[i + 0x10] = 3; m.w[i + 0x14] = 0x5c000010 + k; m.w[i + 0x1c] = 0x1000; m.w[i + 0x34] = 0x1f0000cf;
        m.w[i + 0x38] = 0x10009; m.w[i + 0x40] = 480u << 16 | 1280; m.w[i + 0x44] = 1; m.w[i + 0x5c] = 77;
    }
    m.w[device + 0x24] = 0xc1d00042;
    check("the window server's image", !nv::exportImage(Words::read, &m, 0x8600100, &d) && d.client == 0xc1d00042 && d.memory == 0x5c000011 && d.w == 1280 && d.h == 480 &&
          d.flags == 1 && d.layout == 9 && d.levels == 1 && d.depth == 1 && d.address[0] == 0x1000 && d.more[1] == 77 && !d.shown);
    m.w[0x8600100 + 0x34] = 0x0f0000e8;
    check("16 bits a pixel: not this way", nv::exportImage(Words::read, &m, 0x8600100, &d) && nv::exportImage(Words::read, &m, 0, &d));
    nv::Surface s;
    m.w[nv::kSwapSlot] = m.base + nv::kEglSwap;
    m.w[wal + 0x2f8] = handle;
    m.file.assign(0x22000, 'x');
    check("another libEGL: not this way", s.open(Words::read, &m, wal) && s.front(Words::read, &m, &image));
    if (egl) {
        FILE* f = fopen(egl, "rb");
        std::vector<char> b(200000);
        m.file.assign(&b[0], f ? fread(&b[0], 1, b.size(), f) : 0);
        if (f) fclose(f);
        m.w[m.base + nv::kEglGot + 0x228] = table;
        m.w[m.base + nv::kEglGot + 0x224] = 0x8700000;
        m.w[0x8700370] = 1;
        for (int q = 0; q < 24; q += 4) m.w[table + q] = 0;
        m.w[table + 0xc] = objects; m.w[table + 0x14] = 8; m.w[objects + 8] = surface;
        for (int q = 0; q < 0xd8; q += 4) m.w[surface + q] = 0;
        m.w[surface] = handle; m.w[surface + 0xa8] = 3; m.w[surface + 0xb0] = 1; m.w[surface + 0xd4] = 3;
        for (int k = 0; k < 3; ++k) m.w[surface + 0x78 + 4 * k] = 0x8600000 + 0x100 * k;
        check("the window server's surface", !s.open(Words::read, &m, wal) && !s.front(Words::read, &m, &image) && image == 0x8600000);
        uint32_t n = 0;
        m.w[0x8700370] = 4711;
        check("how many frames it has shown", s.frames(Words::read, &m, &n) && n == 4711);
        m.w[surface + 0xac] = 2;
        check("after the next swap", !s.front(Words::read, &m, &image) && image == 0x8600200);
        m.w[surface + 0xac] = 3;
        check("a number too high", s.front(Words::read, &m, &image) != 0);
        m.w[surface] = handle + 1;
        check("a surface that is gone", s.open(Words::read, &m, wal) != 0);
    }
    frame::Image own, back;
    own.w = 64; own.h = 48;
    std::vector<uint32_t> raw(64 * 48);
    own.px.resize(64 * 48, 0xFF000000u);
    int best = 0;
    for (size_t i = 0; i < raw.size(); ++i) raw[i] = 0x22000000u;
    check("all black: cannot be told", nv::match(&raw[0], own, &best) == -1 && best == 100);
    bool ways = true;
    for (int way = 0; way < 4; ++way) {
        for (size_t i = 0; i < raw.size(); ++i) raw[i] = (uint32_t)i * 2654435761u;
        back.w = 64; back.h = 48;
        nv::convert(&raw[0], way, &back);
        ways = ways && nv::match(&raw[0], back, &best) == way && best == 100;
    }
    check("the order of colours and lines is found", ways);
    bool parts = true;
    std::vector<uint8_t> room;
    for (int way = 0; way < 4; ++way) {
        std::vector<uint32_t> before, now = raw, page(64 * 48, 0);
        frame::Image whole;
        frame::Rect r;
        whole.w = 64; whole.h = 48;
        parts = parts && unQoi(nv::difference(&before, &now[0], way, 64, 48, &r, &room), &page) && r.w == 64 && r.h == 48 && before == now;
        nv::convert(&now[0], way, &whole);
        parts = parts && page == whole.px;
        parts = parts && nv::difference(&before, &now[0], way, 64, 48, &r, &room).empty() && r.empty();
        for (int y = 5; y < 9; ++y) for (int x = 10; x < 30; ++x) if (x % 5) now[(size_t)(y * 64 + x)] ^= 0x00FFFFFF;
        now[40 * 64 + 63] = now[40 * 64 + 62] = 0x00123456;
        const string d = nv::difference(&before, &now[0], way, 64, 48, &r, &room);
        nv::convert(&now[0], way, &whole);
        parts = parts && unQoi(d, &page) && page == whole.px && before == now && d.size() < 400 && r.x == 11 && r.w == 53 && r.h == 36 && r.y == (way & 2 ? 7 : 5);
    }
    check("only what changed is sent, and the page has it right", parts);
    std::vector<uint32_t> one_(16 * 40, 5), two_ = one_;
    bool same = nv_same64(&one_[0], &two_[0], 40) == 40;
    for (size_t i = 0; i < one_.size(); ++i) { two_[i] ^= 0x100; same = same && nv_same64(&one_[0], &two_[0], 40) == i / 16; two_[i] ^= 0x100; }
    {   // nv_copy: every length up to two blocks and more, from and to every address
        bool good = true;
        std::vector<unsigned char> from(4200), to(4200);
        for (size_t i = 0; i < from.size(); ++i) from[i] = (unsigned char)(i * 7 + i / 251);
        for (unsigned n = 0; n < 4100; n += n < 200 ? 1 : 97)
            for (unsigned a = 0; a < 16; ++a) {
                const unsigned b = n % 5;
                std::fill(to.begin(), to.end(), 0xEE);
                nv_copy(&to[b + 1], &from[a], n);
                good = good && !memcmp(&to[b + 1], &from[a], n) && to[b] == 0xEE && to[b + 1 + n] == 0xEE;
            }
        check("a USB transfer read 16 bytes at a time: the same bytes and not one more", good);
    }
    check("16 bytes at a time: every pixel counts", same && nv_same64(&one_[1], &two_[1], 39) == 39 && nv_same64(&one_[0], &two_[0], 0) == 0);
    uint8_t few[64];
    const uint32_t counts[] = { 1, 128, 129, 130, 5000, 32896, 32897, 614399 };
    bool stays = true;
    for (size_t i = 0; i < sizeof(counts) / sizeof(counts[0]); ++i) {
        frame::Qoi q(few);
        q.stay(counts[i]);
        q.put(0xFF112233u);
        std::vector<uint32_t> page(counts[i] + 1, 7);
        stays = stays && unQoi(q.text(), &page) && page[0] == 7 && page[counts[i] - 1] == 7 && page[counts[i]] == 0xFF112233u;
    }
    check("pixels that stay, few and many", stays);
    for (size_t i = 0; i < raw.size() / 2; ++i) back.px[i] ^= 0x10;
    check("half of it another picture: not taken", nv::match(&raw[0], back, &best) == -1);
}
// a pretended GPU: 60 frames a second, each with a moving box; a copy is written slowly, so one that is being packed meanwhile
// would show it
struct FakeGpu {
    enum { W = 320, H = 120 };
    std::vector<uint32_t> place[2];
    int half, copies, copyMs, sinkMs, failAt, given, nothings, broken, part;
    volatile bool still;
    uint32_t frozen;
    std::vector<uint32_t> page;
    long long t0;
    FakeGpu() : half(0), copies(0), copyMs(6), sinkMs(0), failAt(-1), given(0), nothings(0), broken(0), part(0), still(false), frozen(0), page(W * H, 0), t0(ms()) { place[0].resize(W * H); place[1].resize(W * H); }
    static long long ms() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000; }
    static uint32_t pixel(uint32_t f, int x, int y) { const int at = (int)(f * 3 % (W - 40)); return x >= at && x < at + 40 && y > 20 && y < 90 ? 0xFF000000u | (f * 2654435761u & 0xFFFFFF) | 1 : 0xFF202020u; }
    bool frames(uint32_t* n) { *n = still ? frozen : (uint32_t)((ms() - t0) * 60 / 1000) + 1; return true; }
    const char* copy(const uint32_t** px, int* w, int* h) {
        if (copies++ == failAt) return "gone";
        uint32_t f;
        frames(&f);
        std::vector<uint32_t>& p = place[half ^= 1];
        for (int y = 0; y < H; ++y) { for (int x = 0; x < W; ++x) p[(size_t)(y * W + x)] = pixel(f, x, y); if (y % 20 == 0) usleep((useconds_t)copyMs * 1000 / 6); }
        *px = &p[0]; *w = W; *h = H;
        return 0;
    }
    void picture(Picture* p) {          // as the page: put together, it must be one whole frame
        ++given;
        if (!p->part.empty() && !unQoi(p->part, &page)) ++broken;
        uint32_t box = 0;
        int boxes = 0, other = 0;
        for (size_t i = 0; i < page.size(); ++i) if (page[i] != 0xFF202020u) { if (!box) box = page[i]; if (page[i] == box) ++boxes; else ++other; }
        if (other || boxes != 40 * 69) ++broken;
        part += (int)p->part.size();
        if (sinkMs) usleep((useconds_t)sinkMs * 1000);
    }
    void nothing() { ++nothings; }
};
static void quiet() {}
static void testPipeline() {
    for (int slow = 0; slow < 3; ++slow) {
        FakeGpu* const g = new FakeGpu();      // the thread stays: so does this
        g->sinkMs = slow == 1 ? 12 : slow == 2 ? 2 : 0;
        g->copyMs = slow == 2 ? 1 : 6;
        Pipeline<FakeGpu, FakeGpu>* const p = new Pipeline<FakeGpu, FakeGpu>(g, g, quiet);
        bool ok = true;
        const long long t0 = FakeGpu::ms();
        int n = 0;
        while (FakeGpu::ms() - t0 < 700) { ok = ok && !p->next(false, 100); ++n; }
        p->idle();
        check(slow == 1 ? "a slow page: every picture whole, in order" : slow == 2 ? "a fast GPU: every picture whole, in order" : "every picture whole, in order", ok && !g->broken && g->given == n && n > 15);
        g->frames(&g->frozen);
        g->still = true;
        p->next(false, 30);
        p->idle();
        const int was = g->given;
        check("nothing new: nothing copied, said only when asked", !p->next(false, 20) && !g->nothings && !p->next(true, 0) && g->nothings == 1 && g->given == was);
        frame::Image whole;
        whole.w = FakeGpu::W; whole.h = FakeGpu::H;
        p->show(whole.all(), &whole);
        check("the whole picture on request", whole.px == g->page);
        g->still = false;
        g->failAt = g->copies;
        usleep(40000);
        const char* const err = p->next(true, 100);
        check("the GPU gone: said so, all before it given", err && !strcmp(err, "gone") && !g->broken);
        check("and back again: goes on", !p->next(true, 100) && (p->idle(), !g->broken));
    }
}
static void testFolder() {
    check("paths", folder::clean("/a//b/./c/../d/") == "/a/b/d" && folder::clean("/../..") == "/" && folder::clean("/") == "/" && folder::clean("a") == "" && folder::clean("") == "" && folder::clean("/fs/ram3/..") == "/fs");
    check("devices and programs' memory", folder::special("/dev/ser1") && folder::special("/proc") && folder::special("/proc/1/as") && !folder::special("/devices") && !folder::special("/fs/dev"));
    check("programs", folder::program("\x7f" "ELF", 4) && folder::program("#!/b", 4) && !folder::program("\x7f" "EL", 3) && !folder::program("# !", 3) && !folder::program("", 0) && !folder::program("PK", 2));
    char base[] = "/tmp/nbt-folder-XXXXXX";
    const string at = mkdtemp(base);
    update::put(at + "/b \"x\".txt", "hello", 0640);
    update::folder(at + "/a");
    if (symlink("/nowhere", (at + "/z").c_str()) != 0) {}
    const string j = folder::json(at);
    check("a folder", j.find("\"entries\":[[\"a\",\"d\",0,") != string::npos && j.find("[\"b \\\"x\\\".txt\",\"f\",5,") != string::npos && j.find(",416]") != string::npos && j.find("[\"z\",\"l\",0,0,0]") != string::npos);
    check("none", folder::json(at + "/no").find("\"error\":\"No such file") != string::npos && folder::json(at + "/a").find("\"entries\":[]") != string::npos);
    check("/dev: names only", folder::json("/dev").find("[\"null\",\"s\",0,0,0]") != string::npos);
    if (system(("rm -rf " + at).c_str()) != 0) {}
}
static string theFile(const string& path) { string s; return update::readAll(path, &s) ? s : "(none)"; }
static string volumeOut(volume::Volume& v, long long now) {
    std::vector<volume::Out> out;
    v.tick(now, &out);
    string s;
    char b[64];
    for (size_t i = 0; i < out.size(); ++i) {
        snprintf(b, sizeof(b), "%04X>%04X %02X/%02X:%03X:%X ", out[i].src, out[i].dst, out[i].fb, out[i].inst, out[i].fkt, out[i].op);
        s += b;
        for (int k = 0; k < out[i].n; ++k) { snprintf(b, sizeof(b), "%02X", out[i].d[k]); s += b; }
        s += ' ';
    }
    return s;
}
static void testVolume() {   // AudioMaster 20/00 200 + iDrive 15/0C UI + ConnectionMaster 03/00 053/054 (0x0008 comfort mute)
    const uint8_t l40[5] = { 1, 0, 40, 0, 100 }, full[5] = { 1, 0, 100, 0, 100 };
    const uint8_t cMuted[8] = { 0, 0, 0x00, 0xF3, 0x04, 0x00, 0x08, 0x00 };
    const uint8_t cUnmuted[5] = { 0, 0, 0x00, 0xF3, 0x00 };
    volume::Volume v;
    check("nothing to do", volumeOut(v, 0) == "" && !v.busy() && v.level() == -1 && !v.muted());
    v.press(1);
    check("volume up: UI popup + AudioMaster Increment", volumeOut(v, 1000) == "3002>2021 15/0C:C01:C 0201 0000>100F 20/00:200:3 01 " && volumeOut(v, 1039) == "");
    check("knob UI released at 40 ms", volumeOut(v, 1040) == "3002>2021 15/0C:C01:C 0000 ");
    v.level(l40, 5, 1050);
    check("answered and ready after gap", volumeOut(v, 1100) == "" && !v.busy() && v.level() == 40 && v.changed());
    v.press(-1);
    check("volume down: UI popup + AudioMaster Decrement", volumeOut(v, 2000) == "3002>2021 15/0C:C01:C 0101 0000>100F 20/00:200:4 01 ");
    v.level(l40, 5, 2030);
    check("knob UI released", volumeOut(v, 2040) == "3002>2021 15/0C:C01:C 0000 ");
    check("idle after gap", volumeOut(v, 2100) == "" && !v.busy());
    v.press(0);
    check("mute: UI popup + BuildHighSyncConnection(0008)", volumeOut(v, 2500) == "3002>2021 15/0C:C04:C 01 0000>100E 03/00:053:6 02010008 ");
    check("mute UI released at 150 ms", volumeOut(v, 2650) == "3002>2021 15/0C:C04:C 00 ");
    v.muteAck(0x053, 0xD);
    v.connections(cMuted, sizeof(cMuted));
    check("muted via 03/00 C03", v.muted() && volumeOut(v, 2710) == "" && !v.busy());
    v.press(0);
    check("unmute: UI popup + RemoveHighSyncConnection(0008)", volumeOut(v, 3000) == "3002>2021 15/0C:C04:C 01 0000>100E 03/00:054:6 02020008 ");
    v.muteAck(0x054, 0xD);
    v.connections(cUnmuted, sizeof(cUnmuted));
    check("unmuted via 03/00 C03", !v.muted() && v.changed());
    for (long long t = 3010; t <= 3300; t += 10) volumeOut(v, t);
    // volume step while muted also removes 0x0008
    v.connections(cMuted, sizeof(cMuted));
    v.press(1);
    check("step while muted unmutes + UI + Increment",
          volumeOut(v, 4000) == "0000>100E 03/00:054:6 02030008 3002>2021 15/0C:C01:C 0201 0000>100F 20/00:200:3 01 ");
    volume::Volume w;
    w.idriveAt(0x2023);
    w.press(1);
    check("to iDrive where it is now", volumeOut(w, 0) == "3002>2023 15/0C:C01:C 0201 0000>100F 20/00:200:3 01 ");
    for (long long t = 0; t <= 800; t += 10) volumeOut(w, t);
    check("no answer: said once", w.failed() && !w.busy());
    w.seen(0xC01, 0x3001, 0x2011, 2, 4000);
    w.press(1);
    check("learns panel src, keeps iDrive dst", volumeOut(w, 5000) == "3001>2023 15/0C:C01:C 0201 0000>100F 20/00:200:3 01 ");
    volume::Volume m;
    m.level(full, 5, 0); m.press(1);
    for (long long t = 10; t <= 1000; t += 10) volumeOut(m, t);
    check("at the top nothing answers, no error", !m.busy() && !m.failed());
}
// a selection page's list in the menu's values: row i is the chosen one
static bool chosen(const string& j, unsigned list, int i) {
    char head[64];
    snprintf(head, sizeof(head), "\"%u\":{\"action\":%u,\"one\":1,\"rows\":[", list, list + 2);
    size_t p = j.find(head);
    if (p == string::npos) return false;
    p = j.find("\"rows\":[", p) + 7;
    for (int k = 0; k <= i; ++k) if ((p = j.find('[', p + 1)) == string::npos) return false;
    return j[p + 1] == '1';
}
static void testMenu() {
    char base[] = "/tmp/nbt-menu-XXXXXX";
    const string at = mkdtemp(base), pkg = at + "/var/opt/hmi/data/rw/NbtAndroidAutoRT", ram = at + "/fs/ram3";
    if (system(("mkdir -p " + pkg + "/slot-a " + pkg + "/slot-b " + ram).c_str()) != 0) {}
    settings::g_top = at.c_str();
    struct Has { static bool f(const string& p) { return access(p.c_str(), F_OK) == 0; } };
    string j = menu::json('a');
    check("defaults", j.find("\"733\":1,") != string::npos && j.find("\"4404\":0,") != string::npos && chosen(j, 4007, 1) && !chosen(j, 4007, 0) && j.find("\"931\":0,\"4521\":0,\"4411\":25,\"1105\":150,\"3405\":50}") != string::npos);
    check("greyed", j.find("\"greyed\":[3100,") != string::npos && j.find(",4403") == string::npos && j.find(",1044]") != string::npos);
    check("the slots", j.find("Slot A: empty") != string::npos && j.find("\"1046\":\"Reboot and use slot B\"") != string::npos && j.find("\"1098\"") == string::npos);
    check("a row with its value: what it shows and the page it opens", j.find("\"4000\":{\"opens\":46,\"rows\":[[\"Bring session to front\",\"Only at startup\"]]}") != string::npos &&
                                                                    j.find("\"4140\":{\"opens\":74,\"rows\":[[\"Overlay\",\"None\"]]}") != string::npos);
    check("a box whose file means off", menu::act(733, 0, false, 'a') == menu::kDone && Has::f(pkg + "/restore-source-off") && menu::act(733, 1, false, 'a') == menu::kDone && !Has::f(pkg + "/restore-source-off"));
    // "Show speed limit" (owner 2026-12-21: one tick): decoder.speedlimit "both"; an older choice's word counts as on
    check("the speed limit", menu::act(4404, 1, false, 'a') == menu::kDone && theFile(pkg + "/decoder.speedlimit") == "both\n" && menu::json('a').find("\"4404\":1") != string::npos &&
                             menu::act(4404, 0, false, 'a') == menu::kDone && !Has::f(pkg + "/decoder.speedlimit"));
    update::put(pkg + "/decoder.speedlimit", "cluster\n", 0644);
    check("the speed limit: an older choice is on", menu::json('a').find("\"4404\":1") != string::npos);
    menu::act(1131, 0, false, 'a');
    check("the speed limit greyed while the directions are off", menu::json('a').find(",4403") != string::npos);
    check("a selection page: its options, each with what it does", j.find("\"4127\":{\"action\":4129,\"one\":1,\"rows\":[[1,\"Automatic\",\"Maintains connection only for Android Auto\"],"
                                                                          "[0,\"Always\",\"Maintains connection for CarPlay and Android Auto\"]]}") != string::npos);
    check("the playback methods", j.find("\"4067\":{\"action\":4069,\"one\":1,\"rows\":[[1,\"Automatic\",\"Override Online Entertainment (F3)\"],[0,\"Legacy\",\"Override Rear-seat Entertainment (F6)\"]]}") != string::npos);
    check("a selection page: no such option", menu::act(4129, 2, false, 'a') == menu::kUnknown && menu::act(4129, -1, false, 'a') == menu::kUnknown && !Has::f(pkg + "/maintain-bt-on"));
    menu::act(1131, 1, false, 'a');
    // "Overlay": the files nbt_knob's overlaySet() keeps, and the session that runs
    update::put(ram + "/nbt-aa-panel-off", "", 0644);
    menu::act(4149, 0, false, 'a');
    check("overlay: Trip", Has::f(pkg + "/panel-at-start") && !Has::f(pkg + "/decoder.panelsize") && !Has::f(pkg + "/decoder.panelpage2") && !Has::f(ram + "/nbt-aa-panel-off") && !Has::f(ram + "/nbt-aa-panel-page2") &&
                           chosen(menu::json('a'), 4147, 0) && menu::json('a').find("[\"Overlay\",\"Trip\"]") != string::npos);
    menu::act(4149, 1, false, 'a');
    check("overlay: Vehicle", Has::f(pkg + "/panel-at-start") && Has::f(pkg + "/decoder.panelpage2") && Has::f(ram + "/nbt-aa-panel-page2") && chosen(menu::json('a'), 4147, 1));
    menu::act(4149, 2, false, 'a');
    check("overlay: All", theFile(pkg + "/decoder.panelsize") == "full\n" && Has::f(pkg + "/panel-at-start") && chosen(menu::json('a'), 4147, 2));
    menu::act(4149, 3, false, 'a');
    check("overlay: None", !Has::f(pkg + "/panel-at-start") && Has::f(ram + "/nbt-aa-panel-off") && chosen(menu::json('a'), 4147, 3));
    check("the overlay's side", menu::act(4407, 1, false, 'a') == menu::kDone && Has::f(pkg + "/decoder.altoverlay") && menu::act(4407, 0, false, 'a') == menu::kDone && !Has::f(pkg + "/decoder.altoverlay"));
    check("a selection", menu::act(4029, 2, false, 'a') == menu::kDone && theFile(pkg + "/drive-side") == "right\n" && menu::json('a').find("[\"Driver side\",\"Right-hand\"]") != string::npos &&
                         menu::act(4029, 0, false, 'a') == menu::kDone && !Has::f(pkg + "/drive-side"));
    // "Layout": two files, MINI over split800
    check("layout: Split screen", menu::act(4109, 1, false, 'a') == menu::kDone && Has::f(pkg + "/split800") && !Has::f(pkg + "/mini-screen") && chosen(menu::json('a'), 4107, 1));
    check("layout: MINI", menu::act(4109, 2, false, 'a') == menu::kDone && !Has::f(pkg + "/split800") && Has::f(pkg + "/mini-screen"));
    update::put(pkg + "/split800", "", 0644);
    check("layout: MINI wins over split800", chosen(menu::json('a'), 4107, 2) && !chosen(menu::json('a'), 4107, 1));
    check("layout: Full screen", menu::act(4109, 0, false, 'a') == menu::kDone && !Has::f(pkg + "/split800") && !Has::f(pkg + "/mini-screen"));
    // "Keep telephone connected": maintain-bt-on
    check("telephone: Always", menu::act(4129, 1, false, 'a') == menu::kDone && Has::f(pkg + "/maintain-bt-on"));
    check("telephone: Automatic", menu::act(4129, 0, false, 'a') == menu::kDone && !Has::f(pkg + "/maintain-bt-on"));
    // "Clicking the BMW app should": bmw-app, none for BACK
    check("BMW app", menu::act(4169, 1, false, 'a') == menu::kDone && theFile(pkg + "/bmw-app") == "menu\n" && menu::act(4169, 2, false, 'a') == menu::kDone && theFile(pkg + "/bmw-app") == "fav8\n" &&
                     menu::act(4169, 3, false, 'a') == menu::kDone && theFile(pkg + "/bmw-app") == "none\n" && menu::act(4169, 0, false, 'a') == menu::kDone && !Has::f(pkg + "/bmw-app"));
    // the buttons: a list, a row's push switches its tick; the last two are ticked until their file says off
    check("buttons", j.find("\"4170\":{\"action\":4172,\"rows\":[[0,\"MEDIA button\",\"Opens current music app\"],") != string::npos &&
                             menu::act(4172, 3, false, 'a') == menu::kDone && Has::f(pkg + "/menu-home") && menu::act(4172, 0, false, 'a') == menu::kDone && Has::f(pkg + "/media-to-phone") &&
                             menu::act(4172, 0, false, 'a') == menu::kDone && !Has::f(pkg + "/media-to-phone") && menu::act(4172, 7, false, 'a') == menu::kUnknown);
    check("buttons: on by default", j.find("[1,\"BACK long press\",") != string::npos && j.find("[1,\"Voice button long press\",") != string::npos &&
                                    menu::act(4172, 5, false, 'a') == menu::kDone && Has::f(pkg + "/hold-back-off") && menu::json('a').find("[0,\"BACK long press\",") != string::npos &&
                                    menu::act(4172, 6, false, 'a') == menu::kDone && Has::f(pkg + "/voice-off") && menu::act(4172, 5, false, 'a') == menu::kDone && !Has::f(pkg + "/hold-back-off"));
    check("controller touchpad", menu::act(909, 1, false, 'a') == menu::kDone && Has::f(pkg + "/touchpad") && menu::act(909, 0, false, 'a') == menu::kDone && !Has::f(pkg + "/touchpad"));
    check("touchpad cursor", menu::act(3402, 1, false, 'a') == menu::kDone && Has::f(pkg + "/touch-cursor") && !Has::f(pkg + "/touchpad") && menu::act(3402, 0, false, 'a') == menu::kDone && !Has::f(pkg + "/touch-cursor"));
    check("touchpad: gestures or the cursor", menu::act(909, 1, false, 'a') == menu::kDone && menu::act(3402, 1, false, 'a') == menu::kDone && Has::f(pkg + "/touch-cursor") && !Has::f(pkg + "/touchpad") &&
                                              menu::act(909, 1, false, 'a') == menu::kDone && Has::f(pkg + "/touchpad") && !Has::f(pkg + "/touch-cursor") && menu::act(909, 0, false, 'a') == menu::kDone && !Has::f(pkg + "/touchpad"));
    // "Touchpad sensitivity": only with the cursor, no file for 50 %
    check("sensitivity: greyed without the cursor", menu::json('a').find(",3404") != string::npos && menu::json('a').find(",3408") != string::npos && menu::act(3405, 80, false, 'a') == menu::kUnknown && !Has::f(pkg + "/touch-sensitivity"));
    menu::act(3402, 1, false, 'a');
    check("sensitivity: with it", menu::json('a').find(",3404") == string::npos && menu::json('a').find("\"3405\":[\"Touchpad sensitivity\",\" %\"]") != string::npos &&
                                  menu::act(3405, 78, false, 'a') == menu::kDone && theFile(pkg + "/touch-sensitivity") == "80\n" && menu::json('a').find("\"3405\":80}") != string::npos &&
                                  menu::act(3405, 50, false, 'a') == menu::kDone && !Has::f(pkg + "/touch-sensitivity") && menu::act(3405, 0, false, 'a') == menu::kDone && theFile(pkg + "/touch-sensitivity") == "0\n");
    check("two fingers: the map moves while zooming", menu::json('a').find(",3408") == string::npos && menu::act(3409, 1, false, 'a') == menu::kDone && Has::f(pkg + "/touch-two-fingers") && Has::f(pkg + "/touch-cursor") &&
                                          menu::act(3409, 0, false, 'a') == menu::kDone && !Has::f(pkg + "/touch-two-fingers") && menu::act(3409, 1, false, 'a') == menu::kDone);
    menu::act(3402, 0, false, 'a');   // the value stays for the next time, "reset leaves no file" below takes it
    check("the rows of the menu before are gone", menu::act(702, 0, false, 'a') == menu::kUnknown && menu::act(712, 0, false, 'a') == menu::kUnknown && menu::act(725, 1, false, 'a') == menu::kUnknown && menu::act(739, 1, false, 'a') == menu::kUnknown && menu::act(711, 0, false, 'a') == menu::kUnknown && menu::act(713, 1, false, 'a') == menu::kUnknown &&
                                                menu::act(741, 1, false, 'a') == menu::kUnknown && menu::act(917, 1, false, 'a') == menu::kUnknown && menu::act(3201, 0, false, 'a') == menu::kUnknown &&
                                                menu::act(4089, 1, false, 'a') == menu::kUnknown);
    update::put(pkg + "/decoder.volpill", "compact\n", 0644);   // of an older version, for "reset leaves no file" below
    check("gain while it moves", menu::act(931, 6, true, 'a') == menu::kDone && theFile(ram + "/nbt-aa-gain") == "6\n" && !Has::f(pkg + "/audio-gain"));
    check("gain", menu::act(931, 500, false, 'a') == menu::kDone && theFile(pkg + "/audio-gain") == "24\n" && !Has::f(ram + "/nbt-aa-gain"));
    check("music volume during navigation", menu::act(4411, 60, true, 'a') == menu::kDone && !Has::f(pkg + "/nav-volume") &&
                                          menu::act(4411, 63, false, 'a') == menu::kDone && theFile(pkg + "/nav-volume") == "65\n" &&
                                          menu::act(4411, 25, false, 'a') == menu::kDone && !Has::f(pkg + "/nav-volume") &&
                                          menu::act(4411, 50, false, 'a') == menu::kDone && Has::f(pkg + "/nav-volume"));
    check("DPI, no session", menu::act(1105, 174, false, 'a') == menu::kDone && theFile(pkg + "/interface-dpi") == "170\n" && !Has::f(ram + "/nbt-aa-reconnect"));
    update::put(ram + "/nbt-aa-state", "state=running kind=carplay phone=1\n", 0644);
    menu::act(1105, 160, false, 'a');
    const bool carplay = Has::f(ram + "/nbt-aa-reconnect");
    update::put(ram + "/nbt-aa-state", "state=running kind=android phone=1\n", 0644);
    menu::act(1105, 160, false, 'a');
    const bool same = Has::f(ram + "/nbt-aa-reconnect");
    menu::act(1105, 180, false, 'a');
    check("DPI connects an Android phone again, when it changes", !carplay && !same && Has::f(ram + "/nbt-aa-reconnect"));
    check("logging", menu::act(1092, 1, false, 'a') == menu::kDone && menu::json('a').find("\"1098\":\"Logging starts after a reboot\"") != string::npos);
    // Connections' devices (src/idrive/devices.hpp): the lists' rows, a row's click, "Manage USB devices"
    if (system(("mkdir -p " + pkg + "/usb").c_str()) != 0) {}
    update::put(pkg + "/usb/0123456789ab", "Phone A\niphone\n", 0644);
    update::put(pkg + "/usb/R58M", "\nandroid\n", 0644);
    check("USB: the learned devices, none used", menu::json('a').find("\"4420\":{\"action\":4422,\"rows\":[[0,\"Phone A (0123456789ab)\"],[0,\"Android phone (R58M)\"]]}") != string::npos);
    check("USB: a row's click uses the device", menu::act(4422, 1, false, 'a') == menu::kDone && Has::f(pkg + "/usb/R58M.on") && menu::json('a').find("[1,\"Android phone (R58M)\"]") != string::npos &&
                                                menu::act(4422, 1, false, 'a') == menu::kDone && !Has::f(pkg + "/usb/R58M.on") && menu::act(4422, 2, false, 'a') == menu::kUnknown);
    menu::act(4422, 0, false, 'a');
    check("USB: forget the marked ones", menu::act(4427, 0, false, 'a') == menu::kDone && menu::json('a').find("\"4425\":{\"action\":4427,\"rows\":[[1,\"Phone A (0123456789ab)\"],[0,") != string::npos &&
                                         menu::act(4429, 1, false, 'a') == menu::kDone && !Has::f(pkg + "/usb/0123456789ab") && !Has::f(pkg + "/usb/0123456789ab.on") && Has::f(pkg + "/usb/R58M"));
    update::put(ram + "/nbt-aa-bt-list", "0123456789ab\t0003\tPhone A\n0123456789ac\t0003\t\n", 0644);
    check("Bluetooth: the car's phones", menu::json('a').find("\"4430\":{\"action\":4432,\"rows\":[[0,\"Phone A\"],[0,\"01:23:45:67:89:ac\"]]}") != string::npos);
    check("Bluetooth: a row's click allows wireless", menu::act(4432, 0, false, 'a') == menu::kDone && Has::f(pkg + "/bt/0123456789ab.on") && menu::json('a').find("[1,\"Phone A\"]") != string::npos);
    menu::act(4422, 0, false, 'a');   // the Android phone, for the reset below
    check("web server", menu::act(3301, 1, false, 'a') == menu::kWebServer && Has::f(pkg + "/web-server"));
    check("SSH and SFTP", menu::act(3304, 1, false, 'a') == menu::kWebServer && Has::f(pkg + "/ssh-server") && menu::act(3304, 0, false, 'a') == menu::kWebServer && !Has::f(pkg + "/ssh-server"));
    unlink((ram + "/nbt-aa-reconnect").c_str());
    update::put(pkg + "/remote.conf", "x", 0644);
    check("reset", menu::act(731, 1, false, 'a') == menu::kWebServer && Has::f(ram + "/nbt-aa-reconnect") && menu::act(731, 1, false, 'a') == menu::kDone);
    check("reset: no device is used any more, the learned ones stay", !Has::f(pkg + "/usb/R58M.on") && !Has::f(pkg + "/bt") && Has::f(pkg + "/usb/R58M"));
    if (system(("rm -rf " + pkg + "/usb").c_str()) != 0) {}
    if (system(("rm -rf " + pkg + "/slot-? " + pkg + "/remote.conf; rmdir " + pkg).c_str()) != 0) {}
    check("reset leaves no file", !Has::f(pkg));
    if (system(("mkdir -p " + pkg + "/slot-b").c_str()) != 0) {}
    check("no other slot", menu::act(1053, 1, false, 'a') == menu::kUnknown && !Has::f(pkg + "/slot"));
    update::put(pkg + "/slot-b/libNbtAndroidAutoMain.so", "x", 0644); update::put(pkg + "/slot-b/unproven", "", 0644); update::put(pkg + "/slot-b/version", "1.2\n", 0644);
    check("a broken one", menu::json('a').find("Slot B: 1.2 (broken)") != string::npos);
    check("the other slot", menu::act(1053, 1, false, 'a') == menu::kReboot && theFile(pkg + "/slot") == "b\n" && !Has::f(pkg + "/slot-b/unproven"));
    check("not known, not here", menu::act(703, 1, false, 'a') == menu::kUnknown && menu::act(3136, 1, false, 'a') == menu::kUnknown && menu::act(0, 1, false, 'a') == menu::kUnknown &&
                                 menu::act(4434, 1, false, 'a') == menu::kUnknown && menu::act(4002, 0, false, 'a') == menu::kUnknown);
    settings::g_top = "";
    if (system(("rm -rf " + at).c_str()) != 0) {}
}
struct Lines : update::Log { string all; void line(const string& s) { all += s + "\n"; } };
static string deflated(const string& s) { uLongf n = compressBound((uLong)s.size()); string o(n, 0); compress((Bytef*)&o[0], &n, (const Bytef*)s.data(), (uLong)s.size()); o.resize(n); return o; }
static void pack(const string& path, const string& text) { update::put(path, text, 0644); }
static string entry(const char* mode, const string& target, const string& data) { return string(mode) + " " + web::num((long long)data.size()) + " " + web::sha256(data) + " " + web::num((long long)deflated(data).size()) + " " + target + "\n"; }
static void testUpdate() {
    check("SHA-256", web::sha256("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855" &&
          web::sha256("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" &&
          web::sha256("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1" &&
          web::sha256(string(1000000, 'a')) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    const char* const good[] = { "{slot}/boot.sh", NBT_RT "/wifi.conf.default", NBT_RT "/wifi-firmware/rtl8821aufw.bin", NBT_PLUGIN "/libNbtAndroidAuto.so", NBT_SRM "/libnbt_aa_guard.so", NBT_SRM "/srm.cfg" };
    const char* const bad[] = { "{slot}/", "{slot}/../x", "{slot}/a/b", "/etc/passwd", NBT_RT "/../x", NBT_RT "/slot", NBT_RT "/slot-a/boot.sh", NBT_RT "//x", NBT_RT "/a/../../x", NBT_PLUGIN "/a/b", NBT_PLUGIN "x/y", "boot.sh", "", NBT_RT "/a b", NBT_RT "/$(x)" };
    bool names = true;
    for (size_t i = 0; i < sizeof(good) / sizeof(good[0]); ++i) names = names && update::goodTarget(good[i]);
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i) if (update::goodTarget(bad[i])) { names = false; printf("  taken: %s\n", bad[i]); }
    check("only our own folders", names);

    char base[] = "/tmp/nbt-update-XXXXXX";
    const string root = mkdtemp(base), file = root + "/p.nbtupdate", info = root + "/info", rt = root + NBT_RT, plugin = root + NBT_PLUGIN;
    update::folder(rt + "/slot-a");
    update::folder(rt + "/slot-b/old-folder");
    update::folder(plugin);
    update::put(rt + "/slot-a/boot.sh", "the one that runs", 0700);
    update::put(rt + "/slot-b/boot.sh", "older", 0700);
    update::put(rt + "/slot-b/gone", "older", 0700);
    update::put(rt + "/slot-b/old-folder/x", "older", 0700);
    update::put(rt + "/slot-b/proven", "", 0644);
    update::put(rt + "/slot", "a\n", 0644);
    update::put(rt + "/remote.conf", "password=x\n", 0600);
    update::put(plugin + "/libNbtAndroidAuto.so", "old loader", 0755);
    update::put(plugin + "/NbtAndroidAuto.manifest", "manifest", 0644);
    update::put(info, "running=a\nselected=a\n", 0644);
    const string boot(70000, 'b'), so(200000, 's');
    const string head = "NBTUPDATE2\nversion 2026.12.17-test\n" + entry("700", "{slot}/boot.sh", boot) + entry("755", "{slot}/libNbtAndroidAutoMain.so", so) + entry("644", NBT_RT "/wifi-firmware/f.bin", "fw") +
                        entry("755", NBT_PLUGIN "/libNbtAndroidAuto.so", "new loader") + entry("644", NBT_PLUGIN "/NbtAndroidAuto.manifest", "manifest") + "\n";
    const string all = head + deflated(boot) + deflated(so) + deflated("fw") + deflated("new loader") + deflated("manifest");
    Lines log;
    char slot = 0;
    { update::Package p; check("not a package", update::put(file, "MZ something else", 0644).empty() && !update::readPackage(file, &p).empty()); }
    { update::Package p; pack(file, all.substr(0, all.size() - 3)); check("cut short", update::readPackage(file, &p) == "The file is not complete."); }
    { update::Package p; string t = all; t[head.size() + 5] ^= 1; pack(file, t); check("a changed byte", update::readPackage(file, &p).compare(0, 19, "The file is damaged") == 0); }
    { update::Package p; pack(file, all + "x"); check("something behind it", !update::readPackage(file, &p).empty()); }
    { update::Package p; pack(file, "NBTUPDATE2\nversion x\n" + entry("700", "{slot}/../../boot.sh", "x") + "\n" + deflated("x")); check("a way out of our folders", !update::readPackage(file, &p).empty()); }
    { update::Package p; pack(file, "NBTUPDATE2\nversion x\n" + entry("700", "{slot}/boot.sh", "x") + "\n" + deflated("x")); check("without the plugin", !update::readPackage(file, &p).empty()); }
    { update::Package p; string t = head; t.replace(t.find(" 70000 "), 7, " 69999 "); pack(file, t + all.substr(head.size())); check("longer than it says", !update::readPackage(file, &p).empty()); }
    { update::Package p; pack(file, all); string t = theFile(file); t.resize(t.size() / 2); update::put(file, t, 0644); check("half of the file", !update::readPackage(file, &p).empty()); }
    check("nothing has been written so far", theFile(rt + "/slot-b/boot.sh") == "older" && theFile(rt + "/slot") == "a\n" && access((rt + "/slot-b/unproven").c_str(), F_OK) != 0);
    pack(file, all);
    update::Package p;
    check("a whole one", update::readPackage(file, &p).empty() && p.version == "2026.12.17-test" && p.files.size() == 5);
    const string upd = root + NBT_UPDATE;
    const string err = update::install(p, root, info, 0, false, &log, &slot);
    struct stat st;
    check("says what it does", err.empty() && slot == 'b' && log.all.find("Package 2026.12.17-test, 5 files\nStaging for slot B") == 0 &&
          log.all.find("  stage boot.sh") != string::npos && log.all.find("Staged 5 files") != string::npos &&
          log.all.find("the loader and the manifest swapped in") != string::npos);
    check("staged for the boot service", theFile(upd + "/slot/boot.sh") == boot && theFile(upd + "/slot/libNbtAndroidAutoMain.so") == so &&
          theFile(upd + "/slot/version") == "2026.12.17-test\n" && theFile(upd + "/rt/wifi-firmware/f.bin") == "fw" &&
          theFile(upd + "/plugin/libNbtAndroidAuto.so") == "new loader" && theFile(upd + "/plugin/NbtAndroidAuto.manifest") == "manifest" &&
          theFile(upd + "/request") == "install b\n");
    check("slots and settings untouched", theFile(rt + "/slot-a/boot.sh") == "the one that runs" && theFile(rt + "/slot-b/boot.sh") == "older" &&
          theFile(rt + "/slot") == "a\n" && theFile(rt + "/remote.conf") == "password=x\n");
    check("the loader bootstrap is in place", theFile(plugin + "/libNbtAndroidAuto.so") == "new loader" && update::names(plugin).size() == 2 &&
          stat((plugin + "/libNbtAndroidAuto.so").c_str(), &st) == 0 && (st.st_mode & 0777) == 0755 &&
          access((rt + "/stage-plugin.new").c_str(), F_OK) != 0 && access((rt + "/stage-plugin.old").c_str(), F_OK) != 0);
    check("modes staged", stat((upd + "/slot/boot.sh").c_str(), &st) == 0 && (st.st_mode & 0777) == 0700);
    log.all = "";
    check("into the chosen slot marker", update::install(p, root, info, 'a', false, &log, &slot).empty() && slot == 'a' &&
          theFile(upd + "/request") == "install a\n" && theFile(upd + "/slot/boot.sh") == boot);
    log.all = "";
    check("into the one not in use marker (no live info -> auto)", update::install(p, root, root + "/no-info", 0, false, &log, &slot).empty() && slot == 0 &&
          theFile(upd + "/request") == "install auto\n");
    // SRM ticked: stage sys files and write the bootstrap guard/srm.cfg; unticked: skip both
    {
        update::File fg; fg.target = NBT_SRM "/libnbt_aa_guard.so"; fg.mode = 0644; fg.data = "new guard"; fg.size = fg.data.size(); fg.sum = web::sha256(fg.data);
        update::File fc; fc.target = NBT_SRM "/srm.cfg"; fc.mode = 0644; fc.data = "srm cfg"; fc.size = fc.data.size(); fc.sum = web::sha256(fc.data);
        p.files.push_back(fg); p.files.push_back(fc);
        update::put(root + NBT_SRM "/libnbt_aa_hook.so", "legacy", 0644);
        check("srm staged and bootstrapped", update::install(p, root, info, 0, true, &log, &slot).empty() &&
              theFile(upd + "/sys/libnbt_aa_guard.so") == "new guard" && theFile(upd + "/sys/srm.cfg") == "srm cfg" &&
              theFile(root + NBT_SRM "/libnbt_aa_guard.so") == "new guard" && theFile(root + NBT_SRM "/srm.cfg") == "srm cfg" &&
              access((root + NBT_SRM "/libnbt_aa_hook.so").c_str(), F_OK) != 0);
        check("srm unticked skipped", update::install(p, root, info, 0, false, &log, &slot).empty() &&
              access((upd + "/sys").c_str(), F_OK) != 0 && theFile(root + NBT_SRM "/srm.cfg") == "srm cfg");
    }
    check("queueUninstall", update::queueUninstall(root).empty() && theFile(upd + "/request") == "uninstall\n");
    check("menu uninstall button", menu::json('a').find("\"4473\":\"uninstall\"") != string::npos &&
          menu::json('a').find("\"4474\":\"back\"") != string::npos && menu::act(4473, 1, false, 'a') == menu::kUninstall);
    if (system(("rm -rf " + root).c_str()) != 0) {}
}
static void testConf() {
    conf::Conf c;
    check("defaults", c.port == 8000 && c.user == "admin" && c.password == "admin" && c.fps == 1 && !c.fast && c.language == "en-US");
    check("a file", conf::parse("# x\r\nport = 90\r\npassword=a=b #1\nfps=2.5\n\nbind=127.0.0.1", &c).empty() && c.port == 90 && c.password == "a=b #1" && c.fps == 2.5 && c.bind == "127.0.0.1");
    check("port 80808", conf::parse("\nport=80808", &c) == "line 2: port: 1 to 65535");
    check("others", !conf::parse("x=1", &c).empty() && !conf::parse("port", &c).empty() && !conf::parse("language=../x", &c).empty() && !conf::parse("user=a:b", &c).empty() &&
          !conf::parse("fps=nan", &c).empty() && !conf::parse("bind=1.2.3", &c).empty() && !conf::parse("fps=9\nmax_fps=2", &c).empty());
    check("one changed", conf::change("# c\nport=1\n password = x\nfps=1\n", "password", "new") == "# c\nport=1\npassword=new\nfps=1\n");
    check("one added", conf::change("port=1", "language", "ro-RO") == "port=1\nlanguage=ro-RO\n");
}
int main(int argc, char** argv) {
    testWeb(); testController();
    testFirstTurn(); testShots(); testFrames(); testFast(argc > 2 ? argv[1] : 0, argc > 2 ? argv[2] : 0); testGrab(); testGpu(argc > 3 ? argv[3] : 0); testPipeline(); testFolder(); testVolume(); testMenu(); testUpdate(); testConf();
    printf("%d checks, %d failed\n", g_n, g_fail);
    return g_fail != 0;
}
