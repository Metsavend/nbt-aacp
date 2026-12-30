// pad_cursor.hpp - the pad on top of the iDrive Touch controller as a laptop's touchpad for Android Auto (nbt_knob): a
// cursor over the picture, and what is done with it as fingers on the phone's touch screen. Pure, host-tested
// (test_pad_cursor_host.cpp).
// SPDX-License-Identifier: GPL-3.0-only
//
// CAR-INPUT(touch-cursor): CarPlay not tried in a car yet. The letters (C45) come from an NBT's controller too (F10, F31: discussions 207, 16).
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
// The pad tells of two places every 80 ms, both at once. Sent on like that, the phone got one step in 80 ms (its session
// keeps the last of two moves): every finger on the screen goes the way in four steps of 20 ms instead (part()).
// On the screen all is 1:1: a finger dragged over half the picture's height takes the content along by as much.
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
    // "Touchpad sensitivity" in Settings, 0 .. 100 %: half as far at 0, as it was at 50, twice as far at 100
    static int speedOf(int percent) { return (int)(100 * pow(2.0, (clamp(percent, 0, 100) - 50) / 50) + 0.5); }
    bool visible() const { return visible_; }
    bool pressed() const { return push_ || pan_ || pinch_; }
    // while it holds something: where the phone has the finger
    int x() const { return (int)((push_ && !tapUntil_ ? sx_ : cx_) + 0.5); }
    int y() const { return (int)((push_ && !tapUntil_ ? sy_ : cy_) + 0.5); }

    // one C44; what the phone gets is added to out, a line each ("T <surface> <action> <index> <n> <x> <y> [<x> <y>]")
    void feed(const uint8_t* d, size_t n, long long ms, std::string& out) {
        if (n < 13 || d[0] == seq_) return;    // the same message again
        seq_ = d[0];
        now_ = ms;
        sample(d + 1, ms - 40, out);
        sample(d + 7, ms, out);
    }

    // one C43
    void gesture(const uint8_t* d, size_t n, long long ms, std::string& out) {
        if (n < 11) return;
        now_ = ms;
        const bool end = d[5] == 4;
        if (grab_ == kHeld) {                  // a drag is one until its finger is lifted
            if (d[10] < 2 && end && ms - start_ >= 200) { lift(ms, out); spent_ = true; }
            return;
        }
        if (d[10] < 2) {                       // an end while there are two: the first finger's own drag, before the second
            if (d[5] != 1) return;
            if (two_) endTwo();
            if (tapAt_ && tapAt_ < ms + 120) tapAt_ = ms + 120;    // a finger again: its place comes in a moment
            return;
        }
        gestAt_ = ms;
        if (end) { if (two_) endTwo(); return; }
        if (!two_ || d[5] == 1) {              // a second finger is there, or both came anew
            settle(out);
            if (!two_) {
                padUp(out);
                if (down_ && moving_ && !push_ && ms - start_ < kLateSecond) { cx_ = tx_; cy_ = ty_; }   // the first one's slip
            }
            two_ = true;
            twoAt_ = ms;
            told_ = 0;                         // this message is no news of the scale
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
        if (ms > twoAt_ + 40) ++told_;         // each comes twice
        if (mode_ == kOpen && (scale_ >= kApart || scale_ <= kTogether)) {
            mode_ = kZoom;
            if (!visible_) show();
            endPan(out);
            endPinch(out);
            had_ = 1;
        }
        else if (down_ && last_ >= twoAt_ && !spent_) slide(ms, out);
        if (mode_ == kZoom) zoomTo(pow(scale_ / 100.0, 1.42), ms, out);   // 1.25 for each 1.17 on the small pad (car 2026-12-29)
    }
    bool twoFingers() const { return two_; }

    // the knob pushed / let go: true = it was the cursor's, not the phone's select key
    bool push(bool down, long long ms, std::string& out) {
        tap_ = false;                          // the finger is on the pad for the knob
        tapAt_ = 0;
        mode_ = kNothing;
        knob_ = ms;
        settle(out);
        if (tapUntil_) {                       // pushed while a tap is still down: the knob's from now on
            tapUntil_ = 0;
            cx_ = ax_; cy_ = ay_;
            if (down) return true;
        }
        grab_ = kNoGrab;                       // a drag's finger is the knob's from now on
        if (!down) {
            if (!push_) return false;
            pushUp(out);
            moved_ = ms;
            return true;
        }
        if (!visible_) { quiet_ = ms + kQuietMs; return false; }
        if (push_) return true;
        endPinch(out);
        endPan(out);
        padUp(out);        // a finger on both at once is nothing a car sends
        push_ = true;
        sx_ = cx_; sy_ = cy_;
        slop_ = kDragFrom;
        bx_ = lx_; by_ = ly_;
        line(out, kScreen, kDown, 0, 1, x(), y());
        moved_ = ms;
        return true;
    }

    // turned: the phone's turn, never a finger on the screen (it was the zoom, and clicked: car 2026-12-29); true = swallowed
    bool turn(int delta, long long ms, std::string& out) {
        tap_ = false;
        settle(out);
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
        now_ = ms;
        if (pinch_ || again_) stepPinch(ms, out);
        stepPan(ms, out);
        stepPush(ms, out);
        if (tapUntil_ && ms >= tapUntil_) {
            pushUp(out);
        }
        if (tapAt_ && ms >= tapAt_ && !push_ && grab_ == kNoGrab) {
            tapAt_ = 0;
            if (visible_ && !pinch_) tapDown(ms, out);
        }
        if (down_ && ms - last_ >= (grab_ == kHeld ? (int)kGrabSilenceMs : tap_ ? (int)kTapSilenceMs : (int)kSilenceMs)) lift(ms, out);
        if (two_ && ms - (last_ > gestAt_ ? last_ : gestAt_) >= kTwoSilenceMs) endTwo();   // its end was lost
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
    enum { kStepMs = 20, kGlideMs = 60, kPinchHoldMs = 60,
           kNear = 110, kFar = 235,   // each finger from the middle. Android zooms only while they are 25 to 27 mm apart
                                      // or more (ScaleGestureDetector), 150 px at 140 dpi: 80 px was a tap (car
                                      // 2026-12-29); a pinch that worked in a Supra began at 276 (NBT-AAD's test_touch)
           kSlop = 10 };              // more on a gesture's first step: what Android waits for before it zooms
    // Two fingers that slide do not keep their distance: in the F10's recording it changed by 19 % over a slide of 450 units
    // and more, while a pinch had 24 % after 300 and 35 % after 530
    enum { kApart = 128, kTogether = 76,   // percent: zoom
           kSlideSoon = 280, kSlideFrom = 450,          // pad units, and 20 for each percent: a slide (F10 25 and more, its pinches 15 at most)
           kApartMs = 500,            // so soon after two fingers no tap: they are not lifted at once
           kPanJump = 45,             // picture: a drag is never shorter. 24 and an end after 40 ms may be a tap to the phone
           // a click is what an app makes of a short way (car 2026-12-30, the app menu, mostly at the edges):
           kPanLeast = 90,            // so far at least before it is lifted
           kPanRoom = 200,            // so far it can go from where it comes down
           kPanInX = 110, kPanInY = 100,   // it comes down so far off the edges, where the buttons are
           kPanSide = 28,             // aside with the first step, more than Android's slop
           kPanHoldMs = 60,           // still before it is lifted: Android takes 40 ms for a stop
           kPanAgain = 50,            // so much is left to go, or it does not come down again from the other side
           kPinchLeast = 37,          // each of the zoom's two; 22 px of it up or down
           kJump = 900,               // more in 40 ms is the other finger's place
           kLateSecond = 400, kTwoSilenceMs = 800 };
    enum Mode { kNothing, kOpen, kZoom, kSlide };   // two fingers: ignored, not settled, settled
    enum Grab { kNoGrab, kArmed, kHeld };           // the finger after a tap: there, dragging

    void clear() {
        visible_ = down_ = moving_ = push_ = tap_ = pinch_ = again_ = padDown_ = false;
        two_ = spent_ = false;
        mode_ = kNothing; scale_ = 100; had_ = ratio_ = 1; gestAt_ = -kApartMs;
        pan_ = wrap_ = panEnd_ = letGo_ = panEdge_ = false; sideX_ = sideY_ = 0; now_ = panStill_ = sideEnd_ = 0; fx_ = fy_ = ox_ = oy_ = gx_ = gy_ = ux_ = uy_ = sx_ = sy_ = 0; grab_ = kNoGrab; grabEnd_ = -kApartMs;
        seq_ = -1; told_ = 0;
        lx_ = ly_ = bx_ = by_ = slop_ = padX_ = padY_ = 0;
        cx_ = tx_ = kW / 2; cy_ = ty_ = kH / 2; half_ = goal_ = from_ = reach_ = px_ = py_ = 0;
        tapAt_ = 0; ax_ = ay_ = 0; base_ = 100;
        twoAt_ = glide_ = zoomGlide_ = last_ = moved_ = pinchStill_ = quiet_ = start_ = tapUntil_ = 0;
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
            settle(out);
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
            {   // a first step of kPanJump, from further back where the edge is too near
                const double ex = x - bx_, ey = by_ - y, n = sqrt(ex * ex + ey * ey), jx = ex / n * kPanJump, jy = ey / n * kPanJump;
                cx_ = clamp(ax_ + jx, 4, kW - 5); cy_ = clamp(ay_ + jy, 4, kH - 5);
                sx_ = clamp(cx_ - jx, 4, kW - 5); sy_ = clamp(cy_ - jy, 4, kH - 5);
            }
            line(out, kScreen, kDown, 0, 1, this->x(), this->y());
            glide_ = ms + kGlideMs;
            stepPush(ms, out);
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
        if (push_) { glide_ = ms + kGlideMs; stepPush(ms, out); }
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
        if (slide(ms, out)) return;
        if (mode_ != kSlide || push_ || pinch_ || (abs(dx) < kNoise && abs(dy) < kNoise)) return;
        moved_ = ms;
        const double g = panGain(sqrt((double)dx * dx + (double)dy * dy) * 40 / dt);
        ox_ += dx * g; oy_ += dy * g;
        glide_ = ms + kGlideMs;
        stepPan(ms, out);
    }
    // is it one? The F10's and the F36's: 30 units and more for a percent, pinches 27 at most by then; a pinch may show in
    // C44 first, so early only with news of the scale
    bool slide(long long ms, std::string& out) {
        const int x = lx_, y = ly_, off = abs(scale_ - 100);
        const double way = sqrt((double)(x - bx_) * (x - bx_) + (double)(y - by_) * (y - by_));
        if (mode_ != kOpen || push_ || !((way >= kSlideFrom && way > 20 * off) || (told_ > 0 && way >= kSlideSoon && way > 30 * off))) return false;
        mode_ = kSlide;
        wrap_ = false;
        if (!visible_) show();
        endPinch(out);                         // a zoom just before, not at its end yet
        endPan(out);
        const double g = panGain(way * 40 / (ms > twoAt_ + 40 ? (double)(ms - twoAt_) : 40));
        ox_ = (x - bx_) * g; oy_ = (by_ - y) * g;          // the way so far counts
        const double n = sqrt(ox_ * ox_ + oy_ * oy_);
        if (n < kPanJump) { ox_ *= kPanJump / n; oy_ *= kPanJump / n; }
        glide_ = ms + kGlideMs;
        stepPan(ms, out);
        moved_ = ms;
        return true;
    }
    // picture pixels for a pad unit, by the units in 40 ms: half the pad's height, slowly, is half the picture's
    double panGain(double v) const { return (0.12 + 0.20 * clamp((v - 60) / 300, 0, 1)) * speed_ / 100; }
    enum { kTop = 12 };
    double left() const { return 20 + (barRight_ ? 0 : bar_); }
    double right() const { return kW - 20 - (barRight_ ? bar_ : 0); }
    // how much of the way left to go now, so that all of it is gone at the glide's end
    static double part(long long end, long long ms) { return end - ms < kStepMs / 2 ? 1 : (double)kStepMs / (end - ms + kStepMs); }

    // the finger of two that slide: on by its part of ox_, oy_, the way still to go. At the picture's edge it is lifted and
    // comes down where it began, nothing of the way is lost. Always there, by the cursor and off the edges: from the other
    // edge it came down on Waze's buttons and the map stood still (car 2026-12-30). It is still for a moment before it is
    // lifted: let go while it moves, a list runs on for more than a screen (the app menu, the same day)
    void stepPan(long long ms, std::string& out) {
        const double n = sqrt(ox_ * ox_ + oy_ * oy_);
        const bool wide = fabs(ox_) > fabs(oy_);
        bool first = false;
        if (!pan_) {
            if (n < (wrap_ ? kPanAgain : kPanJump - 1)) { if (panEnd_) endPan(out); return; }
            ux_ = ox_ / n; uy_ = oy_ / n;
            fx_ = clamp(cx_, left() + kPanInX, right() - kPanInX); fy_ = clamp(cy_, kPanInY, kH - kPanInY);
            if (wide) fx_ = ox_ > 0 ? clamp(fx_, 0, right() - kPanRoom) : clamp(fx_, left() + kPanRoom, kW);
            else fy_ = oy_ > 0 ? clamp(fy_, 0, kH - kTop - kPanRoom) : clamp(fy_, kTop + kPanRoom, kH);
            gx_ = fx_; gy_ = fy_;
            // the first step goes aside too, the next ones back: over a list that scrolls the other way only, a finger that
            // stays in the row was a click on it, however far it went (car 2026-12-30)
            sideX_ = wide ? 0 : fx_ < kW / 2 ? kPanSide : -kPanSide;
            sideY_ = !wide ? 0 : fy_ < kH / 2 ? kPanSide : -kPanSide;
            sideEnd_ = ms + kGlideMs + kStepMs;
            pan_ = first = true;
            panEdge_ = false;
            if (wrap_) glide_ = ms + kGlideMs;
            line(out, kScreen, kDown, 0, 1, (int)(fx_ + 0.5), (int)(fy_ + 0.5));
        }
        const int x0 = panX(), y0 = panY();
        if (!first && (sideX_ || sideY_)) {
            const double p = part(sideEnd_, ms);
            sideX_ = p == 1 ? 0 : sideX_ * (1 - p);
            sideY_ = p == 1 ? 0 : sideY_ * (1 - p);
        }
        if (!panEdge_ && n >= 0.5) {
            double p = part(glide_, ms);
            if (first && p * n < kPanJump) p = clamp(kPanJump / n, 0, 1);      // a drag at once, no finger that rests
            const double mx = ox_ * p, my = oy_ * p;
            const double tx = clamp(fx_ + mx, left(), right()), ty = clamp(fy_ + my, kTop, kH - kTop);
            panEdge_ = wide ? tx != fx_ + mx : ty != fy_ + my;
            if (wide) { ox_ -= tx - fx_; oy_ -= my; } else { oy_ -= ty - fy_; ox_ -= mx; }
            fx_ = tx; fy_ = ty;
        } else if (!panEdge_) {
            ox_ = oy_ = 0;
            if (panEnd_ && ms >= glide_) panLeast();
        }
        if (first || panX() != x0 || panY() != y0) {
            line(out, kScreen, kMove, 0, 1, panX(), panY());
            panStill_ = now_;                  // not ms: of the pad's two samples the first is 40 ms old
            return;
        }
        if (sideX_ || sideY_ || ms - panStill_ < kPanHoldMs) return;
        if (panEdge_) { panUp(out); wrap_ = true; }
        else if (panEnd_ && ms >= glide_ && n < 0.5) endPan(out);
    }
    int panX() const { return (int)(fx_ + sideX_ + 0.5); }
    int panY() const { return (int)(fy_ + sideY_ + 0.5); }
    bool panLeast() {
        const double n = sqrt((fx_ - gx_) * (fx_ - gx_) + (fy_ - gy_) * (fy_ - gy_));
        if (n >= kPanLeast - 1) return false;
        fx_ = clamp(gx_ + ux_ * kPanLeast, left(), right()); fy_ = clamp(gy_ + uy_ * kPanLeast, kTop, kH - kTop);
        return true;
    }
    void panUp(std::string& out) {
        if (!pan_) return;
        pan_ = false;
        if (panLeast()) line(out, kScreen, kMove, 0, 1, panX(), panY());
        line(out, kScreen, kUp, 0, 1, panX(), panY());
    }
    void endPan(std::string& out) {
        panUp(out);
        ox_ = oy_ = 0;
        panEnd_ = false;
    }
    // the finger that is held down (the knob pushed, a tap and drag): on to the cursor
    void stepPush(long long ms, std::string& out) {
        if (!push_ || tapUntil_) return;
        if (sx_ != cx_ || sy_ != cy_) {
            const int x0 = x(), y0 = y();
            const double p = part(glide_, ms);
            sx_ = p == 1 ? cx_ : sx_ + (cx_ - sx_) * p;
            sy_ = p == 1 ? cy_ : sy_ + (cy_ - sy_) * p;
            if (x() != x0 || y() != y0) line(out, kScreen, kMove, 0, 1, x(), y());
        }
        if (letGo_ && sx_ == cx_ && sy_ == cy_) pushUp(out);
    }
    void settle(std::string& out) { if (letGo_) pushUp(out); }   // something new: a drag's end does not wait any more
    void pushUp(std::string& out) {            // a tap's finger where it was put down, whatever the cursor did since
        if (!tapUntil_ && ((int)(cx_ + 0.5) != x() || (int)(cy_ + 0.5) != y())) {
            sx_ = cx_; sy_ = cy_;
            line(out, kScreen, kMove, 0, 1, x(), y());
        }
        line(out, kScreen, kUp, 0, 1, tapUntil_ ? (int)(ax_ + 0.5) : x(), tapUntil_ ? (int)(ay_ + 0.5) : y());
        push_ = letGo_ = false;
        tapUntil_ = 0;
    }
    void endTwo() {
        two_ = false;
        mode_ = kNothing;
        spent_ = down_;                        // a finger left on the pad moves nothing until it is lifted
        panEnd_ = pan_ || ox_ || oy_;          // the last of the way first, then lifted: tick()
        if (!panEnd_) wrap_ = false;
    }
    void lift(long long ms, std::string& out) {
        const bool tap = down_ && tap_;
        const Grab was = grab_;
        grab_ = kNoGrab;
        down_ = moving_ = tap_ = spent_ = false;
        padUp(out);
        if (was == kHeld) {
            grabEnd_ = ms;
            letGo_ = push_;                    // at the end of its way: tick()
            stepPush(ms, out);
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
    // the zoom since the two fingers came: the phone's two follow it, as far apart as that makes them. had_: what earlier
    // pairs of fingers did of it; one pair can do kFar / kNear
    void zoomTo(double ratio, long long ms, std::string& out) {
        if (ratio == ratio_ && (pinch_ || again_)) return;
        ratio_ = ratio;
        moved_ = ms;
        padUp(out);
        zoomGlide_ = ms + kGlideMs;
        if (!pinch_) beginPinch(ms, out);
        else aim();
        stepPinch(ms, out);
    }
    void aim() {
        const double w = from_ * ratio_ / had_;
        goal_ = clamp(w > from_ ? w + kSlop : w < from_ ? w - kSlop : w, kNear, kFar);
    }
    void beginPinch(long long ms, std::string& out) {
        const double w = kFar * 0.8 + 5, h = kFar * 0.6 + 5;
        again_ = false;
        px_ = clamp(cx_, w + (barRight_ ? 0 : bar_), kW - w - (barRight_ ? bar_ : 0));
        py_ = clamp(cy_, h, kH - h);
        half_ = from_ = ratio_ > had_ ? kNear : kFar;
        pinch_ = true;
        reach_ = 0;
        pinchLine(out, kDown, 0, 1);
        pinchLine(out, kDown2, 1, 2);
        pinchStill_ = ms;
        aim();
    }
    void stepPinch(long long ms, std::string& out) {
        if (!pinch_) { beginPinch(ms, out); zoomGlide_ = ms + kGlideMs; return; }     // again_: the next pair
        if (half_ != goal_) {
            const double p = part(zoomGlide_, ms);
            half_ = p == 1 ? goal_ : half_ + (goal_ - half_) * p;
            if (fabs(half_ - from_) > reach_) reach_ = fabs(half_ - from_);
            pinchStill_ = ms;
            pinchLine(out, kMove, 0, 2);
            return;
        }
        if (ms - pinchStill_ < kPinchHoldMs) return;       // still for a moment first: no fling
        const double did = had_ * (half_ > from_ ? (half_ - kSlop) / from_ : half_ < from_ ? (half_ + kSlop) / from_ : 1);
        const double more = ratio_ / did;
        const bool full = (more > 1.25 && half_ == kFar) || (more < 1 / 1.25 && half_ == kNear);
        if (!full && two_ && mode_ == kZoom) return;       // the fingers are still there, they may go on
        endPinch(out);
        had_ = did;
        again_ = full;
    }
    void endPinch(std::string& out) {
        again_ = false;
        if (!pinch_) return;
        pinch_ = false;
        if (reach_ < kPinchLeast) {
            half_ = from_ + (from_ == kNear ? kPinchLeast : -kPinchLeast);
            pinchLine(out, kMove, 0, 2);
        }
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
    bool visible_, down_, moving_, push_, tap_, pinch_, again_, padDown_;   // tap_: the touch may still be a tap
    bool two_, spent_;       // two fingers on the pad; one is left of them
    Mode mode_;
    int scale_, base_;       // the pinch now, as its two fingers came: percent
    long long tapAt_;        // when a tap that waits is one
    double ax_, ay_;         // and where
    double ratio_, had_, from_, reach_;    // zoomTo(); reach_: the farthest the two went
    long long gestAt_, twoAt_, glide_, zoomGlide_;
    bool pan_, wrap_;        // the finger of two that slide is on the screen; it came to the edge
    bool panEdge_;           // it is at the edge, still for a moment, then it is lifted
    double sideX_, sideY_;   // aside of its way
    long long now_, panStill_, sideEnd_;   // since when it is still; back on its way then
    bool panEnd_, letGo_;    // both off the pad, the last of the way is still to go
    double fx_, fy_, ox_, oy_, gx_, gy_, ux_, uy_;   // where it is, the way to go, where it came down and which way
    double sx_, sy_;         // the held finger as the phone has it
    Grab grab_;
    long long grabEnd_;
    int told_;               // C43 since the two came
    int seq_, lx_, ly_, bx_, by_, slop_, padX_, padY_;   // l: the last sample, b: where the touch began
    double cx_, cy_, tx_, ty_, half_, goal_, px_, py_;
    long long last_, moved_, pinchStill_, quiet_, start_, tapUntil_, knob_;
};

}   // namespace nbt
#endif
