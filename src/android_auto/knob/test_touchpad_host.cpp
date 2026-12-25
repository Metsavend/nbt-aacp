// Host test of touchpad.hpp: the C44 messages of the controller's pad as knob steps, tilts and a push.
//   g++ -Wall -Wextra -Isrc/android_auto/knob src/android_auto/knob/test_touchpad_host.cpp -o /tmp/ttp && /tmp/ttp
#include "touchpad.hpp"
#include <stdio.h>

static int g_fail = 0, g_n = 0;
static void check(const char* what, bool ok) { ++g_n; if (!ok) { ++g_fail; printf("FAIL %s\n", what); } }

enum { UP = -1 };   // x of a sample without a finger
struct Pad {
    nbt::Touchpad pad;
    long long t;
    int turn, pushes, left, right, repeat, missed;
    uint8_t counter;
    Pad() : t(100000), turn(0), pushes(0), left(0), right(0), repeat(1), missed(0), counter(0) {}
    void raw(const uint8_t* d, size_t n) {
        for (int i = 0; i < repeat; ++i) {
            const nbt::Touchpad::Out o = pad.feed(d, n, t);
            turn += o.turn;
            if (o.missed) missed = o.missed;
            pushes += o.key == 23; left += o.key == 21; right += o.key == 22;
        }
        t += 80;
    }
    static void put(uint8_t* s, int x, int y, bool first) {
        const bool up = x == UP;
        if (up) x = y = 0;
        s[0] = (uint8_t)(x >> 8); s[1] = (uint8_t)x; s[2] = (uint8_t)(y >> 8); s[3] = (uint8_t)y;
        s[4] = up; s[5] = up || first;
    }
    void msg(int xa, int ya, int xb, int yb, bool first) {
        uint8_t d[13] = { counter = (uint8_t)((counter + 1) % 15) };
        put(d + 1, xa, ya, first); put(d + 7, xb, yb, false);
        raw(d, 13);
    }
    void stroke(int xa, int ya, int xb, int yb, int msgs) {   // finger down, a line, finger up
        for (int i = 0; i < msgs; ++i)
            msg(xa + (xb - xa) * 2 * i / (2 * msgs - 1), ya + (yb - ya) * 2 * i / (2 * msgs - 1),
                xa + (xb - xa) * (2 * i + 1) / (2 * msgs - 1), ya + (yb - ya) * (2 * i + 1) / (2 * msgs - 1), i == 0);
        msg(UP, 0, UP, 0, false);
    }
    void tap(int x, int y) { msg(x, y, UP, 0, true); }   // down and up within one message
    bool only(int wantTurn) const { return turn == wantTurn && !pushes && !left && !right; }
};

int main() {
    {   // recorded in a car (valinet/nbt-aacp discussion 16): a finger moving to the front, then lifted
        const uint8_t a[13] = { 0x01, 0x05, 0xf0, 0x03, 0x10, 0x00, 0x01, 0x05, 0xe8, 0x03, 0x48, 0x00, 0x00 };
        const uint8_t b[13] = { 0x02, 0x06, 0x20, 0x04, 0x20, 0x00, 0x00, 0x06, 0x40, 0x05, 0x48, 0x00, 0x00 };
        const uint8_t c[13] = { 0x03, 0x06, 0x40, 0x05, 0x50, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01 };
        Pad p; p.raw(a, 13); p.raw(b, 13); p.raw(c, 13);
        check("recorded swipe to the front: one step up", p.only(-1));
    }
    { Pad p; p.stroke(2000, 3600, 2000, 400, 6); check("swipe down 3200: 5 steps down", p.only(5)); }
    { Pad p; p.stroke(2000, 400, 2000, 3600, 6); check("swipe up 3200: 5 steps up", p.only(-5)); }
    { Pad p; p.stroke(2000, 3600, 2000, 400, 1); check("a flick within one message: the same 5", p.only(5)); }
    { Pad p; p.stroke(2000, 2000, 2000, 3000, 4); p.stroke(2000, 500, 2000, 900, 4); check("each touch starts anew: 2 steps, then 1", p.only(-3)); }
    { Pad p; p.stroke(400, 2000, 3400, 2300, 6); check("long swipe right: one tilt right", p.right == 1 && !p.turn && !p.left && !p.pushes); }
    { Pad p; p.stroke(3400, 2000, 400, 1700, 6); check("long swipe left: one tilt left", p.left == 1 && !p.turn && !p.right && !p.pushes); }
    { Pad p; p.stroke(1000, 2000, 2040, 2100, 2); check("a quick swipe right of 1040: one tilt", p.right == 1 && !p.turn && !p.left && !p.pushes); }
    { Pad p; p.stroke(1000, 2000, 1616, 1752, 7); check("616 sideways (recorded in an F10): one tilt", p.right == 1 && !p.turn && !p.left && !p.pushes); }
    { Pad p; p.stroke(1500, 2000, 1000, 2100, 6); check("500 sideways: nothing", p.only(0) && !p.missed);
      p.t += 600; p.tap(2000, 2000); check("the next touch tells of it", p.only(0) && p.missed == -500); }

    { Pad p; p.tap(2000, 2000); p.t += 600; check("one tap: nothing", p.only(0)); }
    { Pad p; p.tap(2000, 2000); p.t += 120; p.tap(2050, 1980); check("double tap: one push", p.pushes == 1 && !p.turn); }
    { Pad p; p.stroke(2000, 2000, 2010, 2010, 1); p.stroke(2050, 1980, 2050, 1990, 1); check("a quick one, the finger off for 80 ms: one push", p.pushes == 1 && !p.turn); }
    { Pad p; p.tap(2000, 2000); p.t -= 40; p.stroke(2000, 2000, 2010, 2010, 2); p.t += 600; check("a touch bouncing as it starts: nothing", p.only(0)); }
    { Pad p; p.repeat = 2; p.tap(2000, 2000); p.t += 120; p.tap(2050, 1980); p.t += 120; p.stroke(2000, 3600, 2000, 400, 6);
      check("every message twice: still one push, 5 steps", p.pushes == 1 && p.turn == 5); }
    { Pad p; p.tap(2000, 2000); p.t -= 40; p.tap(2000, 2000); p.t += 600; check("a touch split for 40 ms: one tap, nothing", p.only(0)); }
    { Pad p; p.tap(2000, 2000); p.t += 600; p.tap(2000, 2000); check("two taps 0.7 s apart: nothing", p.only(0)); }
    { Pad p; p.tap(2000, 2000); p.t += 120; p.tap(2000, 2000); p.t += 120; p.tap(2000, 2000); check("three taps: one push", p.pushes == 1); }
    { Pad p; p.stroke(2000, 2000, 2010, 2010, 10); p.t += 120; p.stroke(2000, 2000, 2010, 2010, 10); check("a resting hand, twice: nothing", p.only(0)); }
    { Pad p; p.stroke(2000, 2000, 2000, 2400, 2); p.t += 120; p.stroke(2000, 2000, 2000, 2400, 2); check("two short strokes are not taps: a step each", p.only(-2)); }

    {   // recorded in an F10 (bralex3399, discussion 207): two double taps and a tap; every second lift comes with the next touch
        static const struct { int ms; uint8_t d[13]; } m[] = {
            { 0, { 3, 0, 0, 0, 0, 1, 1, 6, 0xc0, 5, 0x60, 0, 1 } }, { 85, { 4, 6, 0xc0, 5, 0x68, 0, 0, 0, 0, 0, 0, 1, 1 } },
            { 249, { 5, 6, 0xc0, 5, 0x60, 0, 1, 6, 0xc8, 5, 0x58, 0, 0 } }, { 633, { 6, 0, 0, 0, 0, 1, 1, 8, 0x70, 5, 0xc8, 0, 1 } },
            { 712, { 7, 8, 0x60, 5, 0xe8, 0, 0, 0, 0, 0, 0, 1, 1 } }, { 892, { 8, 8, 0, 5, 0xe0, 0, 1, 7, 0xf8, 5, 0xd0, 0, 0 } },
            { 1086, { 9, 0, 0, 0, 0, 1, 1, 7, 0xb8, 5, 0xc0, 0, 1 } }, { 1167, { 10, 7, 0xb8, 5, 0xc8, 0, 0, 0, 0, 0, 0, 1, 1 } } };
        Pad p;
        int after[8];
        for (int i = 0; i < 8; ++i) { p.t = 100000 + m[i].ms; p.raw(m[i].d, 13); after[i] = p.pushes; }
        check("recorded double taps: each pushes as its second tap lands", after[1] == 0 && after[2] == 1 && after[4] == 1 && after[5] == 2);
        check("recorded double taps: the tap after them does nothing", p.pushes == 2 && !p.turn && !p.left && !p.right);
    }
    { Pad p; p.stroke(2000, 3600, 2000, 2800, 2); p.t += 60; p.tap(2000, 2000); p.t += 60; p.tap(2000, 2000); check("a swipe, then a double tap: one push", p.pushes == 1 && p.turn == 1); }
    { Pad p; p.tap(2000, 800); p.t += 120; p.stroke(2000, 3600, 2000, 2800, 2); check("a tap, then a swipe from elsewhere: no push", p.only(1)); }

    {   // 0f ff 0f ff 0f 03 comes inside strokes: no position
        Pad p;
        uint8_t d[13] = { 0, 0x07, 0xd0, 0x07, 0xd0, 0, 1, 0x0f, 0xff, 0x0f, 0xff, 0x0f, 0x03 };
        p.raw(d, 13); p.msg(2000, 2000, UP, 0, false);
        check("a sample without a position: no jump", p.only(0));
    }
    {   // the message with the lift lost: the next touch says it is a new one
        Pad p;
        p.msg(2000, 400, 2000, 400, true); p.t += 200; p.msg(2000, 3600, 2000, 3600, true); p.msg(UP, 0, UP, 0, false);
        check("lift lost: no jump to the next touch", p.only(0));
    }
    { Pad p; const uint8_t d[12] = { 0 }; p.raw(d, 12); p.raw(0, 0); check("short and empty messages: nothing", p.only(0)); }
    {   // what switches the pad on: the counter runs 1..14
        uint8_t d[8], n = 0;
        nbt::Touchpad::onMessage(d, n);
        check("on: 01 0f ff 00 00 00 00 01", d[0] == 1 && d[1] == 0x0f && d[2] == 0xff && !d[3] && !d[4] && !d[5] && !d[6] && d[7] == 1);
        for (int i = 0; i < 13; ++i) nbt::Touchpad::onMessage(d, n);
        check("the 14th: 0e", d[0] == 14);
        nbt::Touchpad::onMessage(d, n);
        check("then 01 again, never 00", d[0] == 1);
    }
    printf("%s: %d/%d\n", g_fail ? "FAIL" : "PASS", g_n - g_fail, g_n);
    return g_fail ? 1 : 0;
}
