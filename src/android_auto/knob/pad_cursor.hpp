// pad_cursor.hpp - the pad on top of the iDrive Touch controller as a laptop's touchpad for Android Auto (nbt_knob): a
// cursor over the picture, and what is done with it as fingers on the phone's touch screen. Pure, host-tested
// (test_pad_cursor_host.cpp).
// SPDX-License-Identifier: GPL-3.0-only
//
// CAR-INPUT(touch-cursor): two fingers not tried in a car yet; the letters (C45) are known from an i3 only.
// The pad's messages: touchpad.hpp (C44: two samples of one finger every 80 ms; the lift comes late or not at all, so
// kSilenceMs without a sample is one).
//   finger moving           the cursor comes in the middle of the picture and moves by as much as the finger does
//                           (faster = further); gone after kHideMs without moving, then in the middle again
//   a tap on the pad        a tap on the phone at the cursor, while one is there; kTapWaitMs after it, for the hand that takes
//                           hold of the knob touches the pad too: turned, tilted or pushed by then, it was no tap
//   push                    a finger on the phone at the cursor while the knob is held; moved meanwhile: a drag
//   a tap, then a finger    the finger on the phone goes down at the cursor and is dragged along with it, until the pad's
//   that comes at once and  finger is lifted; the tap itself is not sent then
//   moves
//   two fingers             the cursor stays. Together / apart: zoom; both the same way, whichever: one finger dragged at the
//                           cursor. Which of the two is settled once in a touch
//   turn, tilt, BACK        the cursor goes, the key does what it always does; never a finger on the screen
// C44 has the place of one finger only. How many there are is in C43, the controller's own gesture recognition (as recorded
// in an F10 by bralex3399, nbt-aacp discussion 207), 11 bytes: type (1 tap, 3 drag, 5 / 6 pinch over / up to 100 %), X, Y,
// phase (1 start, 2 move, 4 end; a second finger that comes later
// ends the first one's drag, and that end arrives up to 0.2 s into the two: F36 2026-12-29), ?, the pinch's scale in percent of its start (up to 254), 0, 0, number of fingers.
// "focus" (a test, off): the cursor's place also goes to the phone as a finger on its touch pad (absolute positions), for
// the phone's own highlight to follow it. Car 2026-12-29: it takes them as swipes, the highlight runs from button to
// button, and Waze's keyboard went away.
// The phone gets what was put down lifted again in every case: finish().
#ifndef NBT_PAD_CURSOR_HPP
#define NBT_PAD_CURSOR_HPP
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>

namespace nbt {

class PadCursor {
public:
    enum { kW = 1280, kH = 480 };              // the picture, and the part of the phone's touch screen it shows (1:1)
    enum { kHideMs = 5000, kSilenceMs = 250 };
    enum { kBar = 115, kBarCarPlay = 145 };
    enum Surface { kScreen = 3, kPad = 7 };    // InputEventIndication's fields
    enum Action { kDown = 0, kUp = 1, kMove = 2, kDown2 = 5, kUp2 = 6 };

    PadCursor() : speed_(100), focus_(false), barRight_(false), bar_(kBar) { clear(); }

    // speed in percent; focus: see above; barRight: Android Auto's bar is on the right (right-hand drive)
    // bar: how wide it is, or CarPlay's
    void setup(int speed, bool focus, bool barRight, int bar = kBar) {
        bar_ = bar;
        speed_ = speed < 20 ? 20 : speed > 500 ? 500 : speed;
        focus_ = focus;
        barRight_ = barRight;
    }
    bool visible() const { return visible_; }
    bool pressed() const { return push_ || pan_ || pinch_; }
    int x() const { return (int)(cx_ + 0.5); }
    int y() const { return (int)(cy_ + 0.5); }

    // one C44; what the phone gets is added to out, a line each ("T <surface> <action> <index> <n> <x> <y> [<x> <y>]")
    void feed(const uint8_t* d, size_t n, long long ms, std::string& out) {
        if (n < 13 || d[0] == seq_) return;    // the same message again
        seq_ = d[0];
        sample(d + 1, ms - 40, out);
        sample(d + 7, ms, out);
    }

    // one C43
    void gesture(const uint8_t* d, size_t n, long long ms, std::string& out) {
        if (n < 11) return;
        const bool end = d[5] == 4;
        if (grab_ == kHeld) {                  // a drag is one until its finger is lifted
            if (d[10] < 2 && end && ms - start_ >= 200) { lift(ms, out); spent_ = true; }
            return;
        }
        if (d[10] < 2) {                       // an end while there are two: the first finger's own drag, before the second
            if (d[5] != 1) return;
            if (two_) endTwo(out);
            if (tapAt_ && tapAt_ < ms + 120) tapAt_ = ms + 120;    // a finger again: its place comes in a moment
            return;
        }
        gestAt_ = ms;
        if (end) { if (two_) endTwo(out); return; }
        if (!two_ || d[5] == 1) {              // a second finger is there, or both came anew
            if (!two_) {
                padUp(out);
                if (down_ && moving_ && !push_ && ms - start_ < kLateSecond) { cx_ = tx_; cy_ = ty_; }   // the first one's slip
            }
            two_ = true;
            spent_ = tap_ = moving_ = false;
            tapAt_ = 0;
            grab_ = kNoGrab;
            bx_ = lx_; by_ = ly_;
            base_ = d[5] == 1 || !d[7] ? 100 : d[7];
            scale_ = 100;
            mode_ = push_ || ms - knob_ < kAfterKnobMs || ms < quiet_ || ms - grabEnd_ < kApartMs ? kNothing : kOpen;   // the hand on the knob
        }
        if (d[0] != 5 && d[0] != 6) return;
        scale_ = (d[7] ? d[7] : 1) * 100 / base_;
        if (mode_ == kOpen && (scale_ >= kApart || scale_ <= kTogether)) {
            mode_ = kZoom;
            if (!visible_) show();
            zoomed_ = 100;
        }
        if (mode_ == kZoom) {                  // 1.25 on the phone for each 1.17 on the small pad (1.12 was a little too much: car 2026-12-29)
            for (; scale_ >= zoomed_ * 1.17; zoomed_ *= 1.17) zoom(true, 1, ms, out);
            for (; scale_ <= zoomed_ / 1.17; zoomed_ /= 1.17) zoom(false, 1, ms, out);
        }
    }
    bool twoFingers() const { return two_; }

    // the knob pushed / let go: true = it was the cursor's, not the phone's select key
    bool push(bool down, long long ms, std::string& out) {
        tap_ = false;                          // the finger is on the pad for the knob
        tapAt_ = 0;
        mode_ = kNothing;
        knob_ = ms;
        if (tapUntil_) {                       // pushed while a tap is still down: the knob's from now on
            tapUntil_ = 0;
            cx_ = ax_; cy_ = ay_;
            if (down) return true;
        }
        grab_ = kNoGrab;                       // a drag's finger is the knob's from now on
        if (!down) {
            if (!push_) return false;
            push_ = false;
            line(out, kScreen, kUp, 0, 1, x(), y());
            moved_ = ms;
            return true;
        }
        if (!visible_) { quiet_ = ms + kQuietMs; return false; }
        if (push_) return true;
        endPinch(out);
        endPan(out);
        padUp(out);        // a finger on both at once is nothing a car sends
        steps_ = 0;
        push_ = true;
        slop_ = kDragFrom;
        bx_ = lx_; by_ = ly_;
        line(out, kScreen, kDown, 0, 1, x(), y());
        moved_ = ms;
        return true;
    }

    // turned: the phone's turn, never a finger on the screen (it was the zoom, and clicked: car 2026-12-29); true = swallowed
    bool turn(int delta, long long ms, std::string& out) {
        tap_ = false;
        if (!delta || (push_ && !tapUntil_)) { knob_ = ms; tapAt_ = 0; mode_ = kNothing; return true; }   // turned while pushed
        otherKey(ms, out);
        return false;
    }

    // a tilt, BACK: the cursor goes, the key is the phone's
    void otherKey(long long ms, std::string& out) {
        tap_ = false;
        tapAt_ = 0;
        mode_ = kNothing;
        knob_ = ms;
        quiet_ = ms + kQuietMs;
        if (visible_) hide(out);
    }

    // every ~20 ms: the zoom's fingers, a finger that left the pad, the 5 s
    void tick(long long ms, std::string& out) {
        if (pinch_ && ms - pinchAt_ >= kPinchMs) {
            pinchAt_ = ms;
            stepPinch(ms, out);
        }
        if (tapUntil_ && ms >= tapUntil_) {
            pushUp(out);
        }
        if (tapAt_ && ms >= tapAt_ && !push_ && grab_ == kNoGrab) {
            tapAt_ = 0;
            if (visible_ && !pinch_) tapDown(ms, out);
        }
        if (down_ && ms - last_ >= (grab_ == kHeld ? (int)kGrabSilenceMs : tap_ ? (int)kTapSilenceMs : (int)kSilenceMs)) lift(ms, out);
        if (two_ && ms - (last_ > gestAt_ ? last_ : gestAt_) >= kTwoSilenceMs) endTwo(out);   // its end was lost
        if (visible_ && !push_ && !pinch_ && ms - moved_ >= kHideMs) hide(out);
    }

    // the cursor gone, everything it holds down let go
    void hide(std::string& out) {
        finish(out);
        visible_ = moving_ = false;
        bx_ = lx_; by_ = ly_;                  // a finger still on the pad has to move again for a new one
    }
    void finish(std::string& out) {
        endPinch(out);
        endPan(out);
        padUp(out);
        if (push_) pushUp(out);
        tap_ = false;
        tapAt_ = 0;
        grab_ = kNoGrab;
        steps_ = 0;
    }

    // C45, the controller's own handwriting recognition: up to 6 letters, the best first, two in a message (as recorded
    // in an i3 by karoldob, Supra-iDrive6-Android-Auto pull request 1: number of letters, then twice its index, how sure
    // the controller is of it and the letter in UTF-16, then a counter). Text for the log; false: not such a message.
    static bool letters(const uint8_t* d, size_t n, char* text, size_t size) {
        if (n < 9 || size < 8) return false;
        size_t at = 0;
        text[0] = 0;
        for (int i = 0; i < 2; ++i) {
            const uint8_t* p = d + 1 + 4 * i;
            const unsigned c = (unsigned)p[2] << 8 | p[3];
            if (p[0] >= 6 || p[0] >= d[0]) continue;
            const int k = c > 32 && c < 127
                ? snprintf(text + at, size - at, "%s%u: '%c' (%u)", at ? ", " : "", p[0] + 1u, (char)c, (unsigned)p[1])
                : snprintf(text + at, size - at, "%s%u: U+%04X (%u)", at ? ", " : "", p[0] + 1u, c, (unsigned)p[1]);
            if (k < 0 || (size_t)k >= size - at) break;
            at += (size_t)k;
        }
        return at != 0;
    }

private:
    enum { kStart = 60,          // pad units (4064 across) a finger moves before it counts: one that only rests does not
           kDragFrom = 400,      // while the knob is pushed: pushing moves the finger on it
           kNoise = 12,          // less than this in 40 ms is a finger lying still
           kTapMove = 160, kTapMs = 350,   // a tap: taps moved 128 at most in cars (touchpad.hpp)
           kGrabSilenceMs = 600, // a finger that drags and lies still: the pad pauses for up to 240 ms
           kSplitMs = 100,       // a touch this soon after one's start is the same one
           kTapSilenceMs = 200, kTapHoldMs = 60, kTapWaitMs = 300,
           kAfterKnobMs = 1000,   // a finger coming down or going so soon after the knob was used is the hand on it
           kRawMax = 4095,
           kQuietMs = 800 };     // so long after the knob was turned, tilted or pushed without a cursor, a finger that
                                 // slides over the pad while the hand works the knob brings none up
    enum { kPinchMs = 20, kPinchHoldMs = 160, kMaxSteps = 12,
           kNear = 110, kFar = 235,   // each finger from the middle. Android zooms only while they are 25 to 27 mm apart
                                      // or more (ScaleGestureDetector), 150 px at 140 dpi: 80 px was a tap (car
                                      // 2026-12-29); a pinch that worked in a Supra began at 276 (NBT-AAD's test_touch)
           kSlop = 10 };              // more on a gesture's first step: what Android waits for before it zooms
    // Two fingers that slide do not keep their distance: in the F10's recording it changed by 19 % over a slide of 450 units
    // and more, while a pinch had 24 % after 300 and 35 % after 530
    enum { kApart = 128, kTogether = 76,   // percent: zoom
           kSlideFrom = 450,          // pad units, and 20 for each percent: a slide (F10 25 and more, its pinches 15 at most)
           kApartMs = 500,            // so soon after two fingers no tap: they are not lifted at once
           kPanJump = 45,             // picture: a drag's first step. 24 and an end after 40 ms may be a tap to the phone
           kJump = 900,               // more in 40 ms is the other finger's place
           kLateSecond = 400, kTwoSilenceMs = 800 };
    enum Mode { kNothing, kOpen, kZoom, kSlide };   // two fingers: ignored, not settled, settled
    enum Grab { kNoGrab, kArmed, kHeld };           // the finger after a tap: there, dragging

    void clear() {
        visible_ = down_ = moving_ = push_ = tap_ = pinch_ = fresh_ = zoomIn_ = padDown_ = false;
        two_ = spent_ = false;
        mode_ = kNothing; scale_ = 100; zoomed_ = 100; gestAt_ = -kApartMs;
        pan_ = wrap_ = false; fx_ = fy_ = 0; grab_ = kNoGrab; grabEnd_ = -kApartMs;
        seq_ = -1;
        lx_ = ly_ = bx_ = by_ = slop_ = steps_ = padX_ = padY_ = 0;
        cx_ = tx_ = kW / 2; cy_ = ty_ = kH / 2; half_ = goal_ = px_ = py_ = 0;
        tapAt_ = 0; ax_ = ay_ = 0; base_ = 100;
        last_ = moved_ = pinchAt_ = pinchStill_ = quiet_ = start_ = tapUntil_ = 0;
        knob_ = -kAfterKnobMs;
    }
    static double clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }

    static void line(std::string& out, int surface, int action, int index, int n, int x0, int y0, int x1 = 0, int y1 = 0) {
        char b[80];
        if (n > 1) snprintf(b, sizeof(b), "T %d %d %d 2 %d %d %d %d\n", surface, action, index, x0, y0, x1, y1);
        else snprintf(b, sizeof(b), "T %d %d %d 1 %d %d\n", surface, action, index, x0, y0);
        out += b;
    }

    void sample(const uint8_t* s, long long ms, std::string& out) {
        if (s[4] > 1) return;                  // 0f ff 0f ff 0f 03: no position
        if (s[4]) { lift(ms, out); return; }
        const int x = s[0] << 8 | s[1], y = s[2] << 8 | s[3];
        if (x > kRawMax || y > kRawMax) return;
        if (two_ || (spent_ && !s[5])) { twoSample(x, y, s[5] != 0, ms, out); return; }
        spent_ = false;
        if (down_ && s[5] && ms - start_ < kSplitMs) {      // still the same touch
            lx_ = bx_ = x; ly_ = by_ = y;
            last_ = ms;
            return;
        }
        if (!down_ || s[5] || ms - last_ >= kSilenceMs) {   // a touch begins
            lift(ms, out);
            down_ = true;
            start_ = ms;
            tap_ = visible_ && (!push_ || tapUntil_) && !pinch_ && ms - knob_ >= kAfterKnobMs && ms - gestAt_ >= kApartMs;
            grab_ = tap_ && tapAt_ ? kArmed : kNoGrab;
            spent_ = ms - gestAt_ < 200;       // the other finger of the two
            tx_ = cx_; ty_ = cy_;
            lx_ = bx_ = x; ly_ = by_ = y;
            last_ = ms;
            return;
        }
        const int dx = x - lx_, dy = ly_ - y;   // on the screen: right, down
        if (tap_ && (abs(x - bx_) > kTapMove || abs(y - by_) > kTapMove || ms - start_ > kTapMs)) tap_ = false;
        if (!visible_ && ms < quiet_) {
            lx_ = bx_ = x; ly_ = by_ = y;
            last_ = ms;
            moving_ = false;
            return;
        }
        const double dt = ms > last_ ? (double)(ms - last_) : 40;
        lx_ = x; ly_ = y;
        last_ = ms;
        if (grab_ == kArmed) {                 // still a second tap, or the drag
            if (abs(x - bx_) <= kTapMove && abs(y - by_) <= kTapMove) return;
            grab_ = kHeld;
            tapAt_ = 0;
            tap_ = false;
            moving_ = push_ = true;
            slop_ = 0;
            cx_ = ax_; cy_ = ay_;
            jump(cx_, cy_, x - bx_, by_ - y, 4, kW - 5, 4, kH - 5, out);
            moved_ = ms;
            return;
        }
        if (!moving_) {
            if (abs(x - bx_) < kStart && abs(y - by_) < kStart) return;
            moving_ = true;
            if (!visible_) show();
            moved_ = ms;
        }
        if (push_ && slop_) {                  // pushed: only a real move is a drag
            if (abs(x - bx_) < slop_ && abs(y - by_) < slop_) return;
            slop_ = 0;
        }
        if (abs(dx) < kNoise && abs(dy) < kNoise) return;
        moved_ = ms;
        if (pinch_) return;                    // turning the knob moves the finger on it
        const double v = sqrt((double)dx * dx + (double)dy * dy) * 40 / dt;   // units in 40 ms
        const double gain = (0.15 + 0.30 * clamp((v - 20) / 300, 0, 1)) * speed_ / 100;
        cx_ = clamp(cx_ + dx * gain, 0, kW - 1);
        cy_ = clamp(cy_ + dy * gain, 0, kH - 1);
        if (push_ && tapUntil_) return;        // a tap stays where it was
        if (push_) line(out, kScreen, kMove, 0, 1, this->x(), this->y());
        else if (focus_) padMove(out);
    }
    void show() {
        visible_ = true;
        cx_ = tx_ = kW / 2; cy_ = ty_ = kH / 2;
    }
    // C44 while two fingers are there, or one is left of them: the cursor stays
    void twoSample(int x, int y, bool first, long long ms, std::string& out) {
        const bool anew = !down_ || first || ms - last_ >= kSilenceMs || abs(x - lx_) > kJump || abs(y - ly_) > kJump;
        const int dx = x - lx_, dy = ly_ - y;  // on the screen: right, down
        const double dt = ms > last_ ? (double)(ms - last_) : 40;
        if (anew) {
            if (!down_) start_ = ms;
            down_ = true;
            bx_ = x; by_ = y;
        }
        tap_ = moving_ = false;
        lx_ = x; ly_ = y;
        last_ = ms;
        if (anew || spent_) return;
        const double way = sqrt((double)(x - bx_) * (x - bx_) + (double)(y - by_) * (y - by_));
        if (mode_ == kOpen && !push_ && way >= kSlideFrom && way > 20 * abs(scale_ - 100)) {
            mode_ = kSlide;
            wrap_ = false;
            if (!visible_) show();
            endPinch(out);                     // a zoom just before, not at its end yet
            steps_ = 0;
            panBegin(x - bx_, by_ - y, out);
            moved_ = ms;
            return;
        }
        if (mode_ != kSlide || push_ || pinch_ || (abs(dx) < kNoise && abs(dy) < kNoise)) return;
        moved_ = ms;
        if (!pan_) { panBegin(dx, dy, out); return; }
        const double v = sqrt((double)dx * dx + (double)dy * dy) * 40 / dt;
        const double gain = (0.12 + 0.12 * clamp((v - 60) / 300, 0, 1)) * speed_ / 100;
        const double nx = fx_ + dx * gain, ny = fy_ + dy * gain;
        if (nx < left() || nx > right() || ny < kTop || ny > kH - kTop) {   // at the picture's edge: lifted, with the next
            endPan(out);                       // move on from the other side
            wrap_ = true;
            return;
        }
        fx_ = nx; fy_ = ny;
        line(out, kScreen, kMove, 0, 1, (int)fx_, (int)fy_);
    }
    enum { kTop = 12 };
    double left() const { return 20 + (barRight_ ? 0 : bar_); }
    double right() const { return kW - 20 - (barRight_ ? bar_ : 0); }
    // a finger down at x, y and at once kPanJump on in this direction (from further back where the edge is too near)
    static void jump(double& x, double& y, double dx, double dy, double x0, double x1, double y0, double y1, std::string& out) {
        const double n = sqrt(dx * dx + dy * dy), ux = dx / n * kPanJump, uy = dy / n * kPanJump;
        const double tx = clamp(x + ux, x0, x1), ty = clamp(y + uy, y0, y1);
        x = clamp(tx - ux, x0, x1); y = clamp(ty - uy, y0, y1);
        line(out, kScreen, kDown, 0, 1, (int)(x + 0.5), (int)(y + 0.5));
        x = tx; y = ty;
        line(out, kScreen, kMove, 0, 1, (int)(x + 0.5), (int)(y + 0.5));
    }
    void panBegin(int dx, int dy, std::string& out) {
        fx_ = clamp(cx_, left(), right()); fy_ = clamp(cy_, kTop, kH - kTop);
        if (wrap_ && abs(dx) > abs(dy)) fx_ = dx > 0 ? left() + 20 : right() - 20;
        else if (wrap_) fy_ = dy > 0 ? kTop + 20 : kH - kTop - 20;
        pan_ = true;
        jump(fx_, fy_, dx, dy, left(), right(), kTop, kH - kTop, out);
    }
    void endPan(std::string& out) {
        if (pan_) line(out, kScreen, kUp, 0, 1, (int)fx_, (int)fy_);
        pan_ = false;
    }
    void pushUp(std::string& out) {            // a tap's finger where it was put down, whatever the cursor did since
        line(out, kScreen, kUp, 0, 1, tapUntil_ ? (int)(ax_ + 0.5) : x(), tapUntil_ ? (int)(ay_ + 0.5) : y());
        push_ = false;
        tapUntil_ = 0;
    }
    void endTwo(std::string& out) {
        two_ = false;
        mode_ = kNothing;
        spent_ = down_;                        // a finger left on the pad moves nothing until it is lifted
        endPan(out);
    }
    void zoom(bool in, int steps, long long ms, std::string& out) {
        moved_ = ms;
        endPan(out);
        if (pinch_ && in != zoomIn_) endPinch(out);
        steps_ = steps_ * (zoomIn_ == in) + steps;
        if (steps_ > kMaxSteps) steps_ = kMaxSteps;
        zoomIn_ = in;
        padUp(out);
        if (!pinch_) beginPinch(ms, out);
    }
    void lift(long long ms, std::string& out) {
        const bool tap = down_ && tap_;
        const Grab was = grab_;
        grab_ = kNoGrab;
        down_ = moving_ = tap_ = spent_ = false;
        if (!two_) endPan(out);
        padUp(out);
        if (was == kHeld) {
            grabEnd_ = ms;
            if (push_) pushUp(out);
            moved_ = ms;
            return;
        }
        if (tap && visible_ && (!push_ || tapUntil_) && !pinch_) {
            if (tapAt_ && !push_) {            // the tap before it still waits: a double tap
                tapDown(ms, out);
                pushUp(out);
            }
            cx_ = tx_; cy_ = ty_;              // where it was as the finger came down
            ax_ = cx_; ay_ = cy_;
            tapAt_ = last_ + kTapWaitMs;       // the pad may tell of the lift late: from the last sample
            moved_ = ms;
        }
        // a finger off the pad does not let go of a pushed knob
    }
    void tapDown(long long ms, std::string& out) {
        cx_ = ax_; cy_ = ay_;
        push_ = true;
        slop_ = kDragFrom;
        tapUntil_ = ms + kTapHoldMs;
        line(out, kScreen, kDown, 0, 1, x(), y());
        moved_ = ms;
    }

    // the zoom: two fingers on a slant, their middle at the cursor, but clear of Android Auto's bar and the edges. Not side
    // by side: over a list the way up and down makes it scroll, sideways would be a tap on the row
    void pinchLine(std::string& out, int action, int index, int n) {
        const int dx = (int)(half_ * 0.8), dy = (int)(half_ * 0.6), px = (int)(px_ + 0.5), py = (int)(py_ + 0.5);
        line(out, kScreen, action, index, n, px - dx, py + dy, px + dx, py - dy);
    }
    void beginPinch(long long ms, std::string& out) {
        const double w = kFar * 0.8 + 5, h = kFar * 0.6 + 5;
        px_ = clamp(cx_, w + (barRight_ ? 0 : bar_), kW - w - (barRight_ ? bar_ : 0));
        py_ = clamp(cy_, h, kH - h);
        half_ = goal_ = zoomIn_ ? kNear : kFar;
        fresh_ = pinch_ = true;
        pinchLine(out, kDown, 0, 1);
        pinchLine(out, kDown2, 1, 2);
        pinchAt_ = pinchStill_ = ms;
    }
    void stepPinch(long long ms, std::string& out) {
        if (half_ == goal_) {
            const double more = fresh_ ? kSlop : 0, next = zoomIn_ ? goal_ * 1.25 + more : goal_ / 1.25 - more;
            const bool room = next >= kNear - 1 && next <= kFar + 1;
            if (steps_ && room) { goal_ = next; --steps_; fresh_ = false; }
            else if (ms - pinchStill_ >= kPinchHoldMs || (steps_ && ms - pinchStill_ >= 60)) {
                endPinch(out);                 // still for a moment first: no fling
                if (steps_) beginPinch(ms, out);
                return;
            } else { pinchLine(out, kMove, 0, 2); return; }
        }
        const double by = goal_ > half_ ? 12 : -12;
        half_ = fabs(goal_ - half_) <= 12 ? goal_ : half_ + by;
        pinchStill_ = ms;
        pinchLine(out, kMove, 0, 2);
    }
    void endPinch(std::string& out) {
        if (!pinch_) return;
        pinch_ = false;
        pinchLine(out, kUp2, 1, 2);
        pinchLine(out, kUp, 0, 1);
    }

    // the cursor's place on the 240 x 240 touch pad Android Auto is told of
    void padMove(std::string& out) {
        const int x = this->x() * 239 / (kW - 1), y = this->y() * 239 / (kH - 1);
        if (padDown_ && x == padX_ && y == padY_) return;
        padX_ = x; padY_ = y;
        line(out, kPad, padDown_ ? kMove : kDown, 0, 1, x, y);
        padDown_ = true;
    }
    void padUp(std::string& out) {
        if (padDown_) line(out, kPad, kUp, 0, 1, padX_, padY_);
        padDown_ = false;
    }

    int speed_;
    bool focus_, barRight_;
    int bar_;
    bool visible_, down_, moving_, push_, tap_, pinch_, fresh_, zoomIn_, padDown_;   // tap_: the touch may still be a tap
    bool two_, spent_;       // two fingers on the pad; one is left of them
    Mode mode_;
    int scale_, base_;       // the pinch now, as its two fingers came: percent
    long long tapAt_;        // when a tap that waits is one
    double ax_, ay_;         // and where
    double zoomed_;          // the scale the zoom has followed so far
    long long gestAt_;
    bool pan_, wrap_;        // the finger of two that slide is on the screen; it came to the edge
    double fx_, fy_;
    Grab grab_;
    long long grabEnd_;
    int seq_, lx_, ly_, bx_, by_, slop_, steps_, padX_, padY_;   // l: the last sample, b: where the touch began
    double cx_, cy_, tx_, ty_, half_, goal_, px_, py_;
    long long last_, moved_, pinchAt_, pinchStill_, quiet_, start_, tapUntil_, knob_;
};

}   // namespace nbt
#endif
