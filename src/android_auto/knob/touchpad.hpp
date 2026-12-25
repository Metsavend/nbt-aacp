// touchpad.hpp - the pad on top of the iDrive Touch controller as its knob (nbt_knob). Pure, host-tested
// (test_touchpad_host.cpp).
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//
// Messages, gestures and limits as found in cars by aurimelisltu, mmsa-tech and bralex3399 (discussions 16 and 207):
//   C44 (E5/01, Status, 3002 -> the HMI, every 80 ms with a finger on the pad): a counter, then two samples of 6 bytes:
//     X and Y (0..4095, big endian; X grows to the right, Y to the front), 1 = no finger, 1 = first sample of a touch.
//     A lift that is the first of the two samples comes only with the next touch, however late that is (74 of 168
//     touches of an F10): no gesture here waits for a lift, a touch ends at its last position.
//   C41 (Set, to 3002) switches C44 on; without it the pad is silent. iDrive sends it for its own handwriting only, and
//     ignores C44 elsewhere. Never sent as "off" by us: a late one could undo what iDrive has just set.
// Swipe up / down = turns, a swipe left / right = one tilt, a double tap = a push as the second one lands. A single tap
// does nothing: a finger resting on the pad gave 18 of them in one session.
#ifndef NBT_TOUCHPAD_HPP
#define NBT_TOUCHPAD_HPP
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

namespace nbt {

class Touchpad {
public:
    struct Out { int turn, key, missed; };   // knob steps (down > 0); 21 / 22 tilt left / right, 23 push, 0 none; how far
                                             // the touch before went sideways, too short for a tilt (for the log)
    Touchpad() : down_(false), way_(kDone), seq_(-1), x_(0), y_(0), side_(0), start_(0), last_(0) {}

    Out feed(const uint8_t* d, size_t n, long long ms) {   // one C44
        Out o = { 0, 0, 0 };
        if (n < 13 || d[0] == seq_) return o;   // the same message again
        seq_ = d[0];
        sample(d + 1, ms - 40, o); sample(d + 7, ms, o);   // 25 samples a second
        return o;
    }
    static void onMessage(uint8_t d[8], uint8_t& counter) {   // C41 "on" as iDrive sends it; the counter runs 1..14
        counter = (uint8_t)(counter % 14 + 1);
        const uint8_t on[8] = { counter, 0x0F, 0xFF, 0, 0, 0, 0, 1 };
        for (int i = 0; i < 8; ++i) d[i] = on[i];
    }
private:
    enum { kMove = 300, kStep = 700, kSide = 600,          // pad units: a swipe from here on and its first turn, a further
                                                           // turn, a tilt (taps moved 128 at most, swipes 616 or more)
           kNear = 600,                                    // both taps in one place (176 at most)
           kTapMs = 350, kSplitMs = 100, kDoubleMs = 450 };   // kSplitMs: a touch this soon after one's start is the same
    enum Way { kStill, kMoved, kUpDown, kDone };           // the touch so far; kMoved: which way is open; kDone: it pushed or tilted
    void sample(const uint8_t* s, long long ms, Out& o) {
        if (s[4] > 1) return;   // 0f ff 0f ff 0f 03, seen inside strokes: no position
        if (s[4]) { down_ = false; return; }
        const int x = s[0] << 8 | s[1], y = s[2] << 8 | s[3];
        if (!down_ || s[5]) {
            if (ms - start_ >= kSplitMs) {
                const bool second = way_ == kStill && last_ - start_ < kTapMs && ms - last_ <= kDoubleMs &&
                                    abs(x - x_) < kNear && abs(y - y_) < kNear;
                if (second) o.key = 23;
                if (way_ == kMoved) o.missed = side_;
                way_ = second ? kDone : kStill;
                start_ = ms;
            }
            down_ = true;
            x_ = x; y_ = y;
        }
        last_ = ms;
        const int dx = side_ = x - x_, dy = y_ - y;   // on the screen: right, down
        if (way_ <= kMoved && (abs(dx) > kMove || abs(dy) > kMove)) {
            way_ = kMoved;
            if (abs(dy) > kMove && abs(dy) >= abs(dx)) {
                way_ = kUpDown;
                o.turn += dy > 0 ? 1 : -1;
                y_ -= dy > 0 ? kMove : -kMove;
            } else if (abs(dx) >= kSide) {
                way_ = kDone;
                o.key = dx > 0 ? 22 : 21;
            }
        }
        if (way_ == kUpDown) {
            const int n = (y_ - y) / kStep;
            o.turn += n;
            y_ -= n * kStep;
        }
    }
    bool down_;
    Way way_;
    int seq_;                // the last message's counter
    int x_, y_, side_;       // where the touch began, then where the next turn is counted from; how far right it is
    long long start_, last_;   // the touch's first and last position
};

}   // namespace nbt
#endif
