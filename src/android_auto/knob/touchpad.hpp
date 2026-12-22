// touchpad.hpp - the pad on top of the iDrive Touch controller as its knob (nbt_knob). Pure, host-tested
// (test_touchpad_host.cpp).
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//
// Messages, gestures and limits as found in cars by aurimelisltu, mmsa-tech and bralex3399 (discussions 16 and 207):
//   C44 (E5/01, Status, 3002 -> the HMI, every 80 ms with a finger on the pad): a counter, then two samples of 6 bytes:
//     X and Y (0..4095, big endian; X grows to the right, Y to the front), 1 = no finger, 1 = first sample of a touch.
//   C41 (Set, to 3002) switches C44 on; without it the pad is silent. iDrive sends it for its own handwriting only, and
//     ignores C44 elsewhere. Never sent as "off" by us: a late one could undo what iDrive has just set.
// Swipe up / down = turns, a long swipe left / right = a tilt, a double tap = a push. A single tap does nothing: a
// finger resting on the pad gave 18 of them in one session.
#ifndef NBT_TOUCHPAD_HPP
#define NBT_TOUCHPAD_HPP
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

namespace nbt {

class Touchpad {
public:
    struct Out { int turn, key; };   // knob steps (down > 0); 21 / 22 tilt left / right, 23 push, 0 none
    Touchpad() : down_(false), used_(false), tap_(false), second_(false), lost_(false),
                 x_(0), y_(0), seq_(-1), start_(0), up_(0), last_(0), msg_(0) {}

    Out feed(const uint8_t* d, size_t n, long long ms) {   // one C44
        Out o = { 0, 0 };
        if (n < 13 || (d[0] == seq_ && ms - msg_ < kSameMs)) return o;
        seq_ = d[0];
        msg_ = ms;
        sample(d + 1, ms, o);
        sample(d + 7, ms, o);
        return o;
    }
    Out tick(long long ms) {   // call every ~50 ms: silence with a finger down = lifted
        Out o = { 0, 0 };
        if (down_ && ms - last_ > kLostMs) {
            lift(last_, o);
            lost_ = true;
        }
        return o;
    }
    static void onMessage(uint8_t d[8], uint8_t& counter) {   // C41 "on" as iDrive sends it; the counter runs 1..14
        counter = (uint8_t)(counter % 14 + 1);
        const uint8_t on[8] = { counter, 0x0F, 0xFF, 0, 0, 0, 0, 1 };
        for (int i = 0; i < 8; ++i) d[i] = on[i];
    }
private:
    enum { kStep = 450, kSide = 2200, kStill = 250,                 // pad units
           kTapMs = 350, kSplitMs = 100, kDoubleMs = 450,           // kSplitMs: less is one touch, split by the pad
           kNear = 600,                                             // both taps of a double tap in one place
           kLateMs = 100, kLostMs = 250,                            // held-back lift; silence that ends a touch
           kSameMs = 20 };                                          // duplicate message filter
    void sample(const uint8_t* s, long long ms, Out& o) {
        if (s[4] > 1) return;   // 0f ff 0f ff 0f 03, seen inside strokes: no position
        if (s[4]) {
            if (down_) lift(ms - last_ > kLateMs ? last_ : ms, o);
            lost_ = false;
            return;
        }
        if (down_ && s[5] && ms - last_ > kLateMs) lift(last_, o);   // new touch, previous lift never came
        if (!down_ && lost_ && !s[5]) { down_ = true; tap_ = false; } // tick() was too early, touch continues
        lost_ = false;
        const int x = s[0] << 8 | s[1], y = s[2] << 8 | s[3];
        if (!down_ || (s[5] && ms - start_ >= kSplitMs)) {
            if (down_ || ms - up_ >= kSplitMs) {   // a new touch
                second_ = !down_ && tap_ && ms - up_ <= kDoubleMs && abs(x - x_) < kNear && abs(y - y_) < kNear;
                used_ = false;
                start_ = ms;
            }
            down_ = true;
            tap_ = false;
            x_ = x; y_ = y;
            last_ = ms;
            return;
        }
        last_ = ms;
        const int dx = x - x_, dy = y_ - y;   // on the screen: right, down
        if (abs(dx) > kStill || abs(dy) > kStill) used_ = true;
        if (abs(dy) >= kStep && abs(dy) >= abs(dx)) {
            o.turn += dy / kStep;
            y_ -= dy / kStep * kStep;
            x_ = x;
        } else if (abs(dx) >= kSide && 2 * abs(dx) > 3 * abs(dy)) {
            o.key = dx > 0 ? 22 : 21;
            x_ = x; y_ = y;
        }
    }
    void lift(long long at, Out& o) {
        down_ = false;
        up_ = at;
        tap_ = !used_ && at - start_ < kTapMs;
        if (tap_ && second_) { o.key = 23; tap_ = false; used_ = true; }
    }
    bool down_, used_, tap_, second_, lost_;
    int x_, y_, seq_;
    long long start_, up_, last_, msg_;
};

}   // namespace nbt
#endif
