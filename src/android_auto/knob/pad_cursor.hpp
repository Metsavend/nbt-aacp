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
//                           cursor. Taken for the second, it still turns into the first once their distance says so.
//                           "both" (Settings, for a trial): a zoom goes where the fingers go too, stepBoth()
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

    PadCursor() : speed_(100), focus_(false), barRight_(false), both_(false), bar_(kBar) { clear(); }

    // speed in percent; focus: see above; barRight: Android Auto's bar is on the right (right-hand drive)
    // bar: how wide it is, or CarPlay's
    // both: a zoom goes where the fingers go too
    void setup(int speed, bool focus, bool barRight, int bar = kBar, bool both = false) {
        bar_ = bar;
        both_ = both;
        speed_ = speed < 20 ? 20 : speed > 500 ? 500 : speed;
        focus_ = focus;
        barRight_ = barRight;
    }
    // "Touchpad sensitivity" in Settings, 0 .. 100 %: half as far at 0, as it was at 50, twice as far at 100
    static int speedOf(int percent) { return (int)(100 * pow(2.0, (clamp(percent, 0, 100) - 50) / 50) + 0.5); }
    bool visible() const { return visible_; }
    // shown pressed: a finger is on the phone, or two on the pad scroll or zoom, also while the phone's are put down anew
    bool pressed() const { return push_ || pan_ || pinch_ || pair_ || panEnd_ || again_ || busy(); }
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
            if (d[10] < 2 && end && ms - start_ >= 200) { lift(ms, out); spent_ = stuck_ = true; }
            return;
        }
        if (d[10] < 2) {                       // an end while there are two: the first finger's own drag, before the second
            // some 80 ms before the end of the two: the first of them is off (F36). Early in a gesture it is the drag before it
            if (end && two_ && ms - twoAt_ >= kLeaveMs) leave(ms);
            if (d[5] != 1) return;
            if (two_ && !lostAt_) lose(ms);        // the second one may be back in a moment
            if (tapAt_ && tapAt_ < ms + 120) tapAt_ = ms + 120;    // a finger again: its place comes in a moment
            return;
        }
        gestAt_ = ms;
        if (!end) leaves_ = false;
        if (end) {
            // over before it could be told: far apart or together in one step
            if (two_ && !lostAt_ && mode_ == kOpen && (scale_ >= kApart || scale_ <= kTogether) &&
                !(seenAt_ && toldAt_ - seenAt_ >= 40 && 100 * fabs(log((double)scale_ / seen_)) < 9) &&      // a leap, then nothing
                gone() <= 12 * 100 * fabs(log(scale_ / 100.0))) beginZoom(ms, out);
            if (two_) leave(ms);
            if (two_ && !lostAt_) lose(ms);
            return;
        }
        if (lostAt_ && two_ && d[5] != 1) found(d[0] == 5 || d[0] == 6 ? d[7] : 0, ms, out);     // 0: no distance in it
        if (!two_ || d[5] == 1) {              // a second finger is there, or both came anew
            if (busy()) noPush_ = ms + kNoPushMs;  // the two before
            settle(out);
            if (!two_) {
                padUp(out);
                if (down_ && moving_ && !push_ && ms - start_ < kLateSecond) { cx_ = tx_; cy_ = ty_; }   // the first one's slip
            }
            two_ = true;
            leaves_ = false;
            lostAt_ = 0; hx_ = hy_ = 0;
            twoAt_ = ms;
            vx_ = vy_ = 0;
            told_ = 0;                         // this message is no news of the scale
            spent_ = tap_ = moving_ = false;
            tapAt_ = 0;
            grab_ = kNoGrab;
            bx_ = zx_ = lx_; by_ = zy_ = ly_;
            base_ = d[5] == 1 || !d[7] ? 100 : d[7];
            scale_ = 100;
            mode_ = (push_ && !tapUntil_) || ms - knob_ < kAfterKnobMs || ms < quiet_ || ms - grabEnd_ < kApartMs ? kNothing : kOpen;   // the hand on the knob
            if (duo_) endPan(out);
            else if (pan_) panEnd_ = true;         // the finger of the scroll before
            seen_ = d[5] == 1 ? 0 : 100;
            seenAt_ = sureAt_ = 0;
        }
        if ((d[0] != 5 && d[0] != 6) || !d[7]) return;     // no distance in it
        scale_ = percent(d[7]);
        if (!seen_ && d[5] != 1) {             // the first it measured, see zooms()
            seen_ = scale_;
            zx_ = lx_; zy_ = ly_;
            seenAt_ = ms;
        }
        if (ms > twoAt_ + 40) ++told_;         // each comes twice
        toldOff_ = apart(); toldWay_ = wayNow(); toldAt_ = ms;
        if (mode_ == kBoth) {
            const double r = pow(scale_ / 100.0, 1.42);
            if (same(r, ratio_)) return;
            ratio_ = r;
            moved_ = ms;
            zoomGlide_ = ms + kGlideMs;
            stepBoth(ms, out);
            return;
        }
        // out of a slide too: one finger that stays and one that goes away from it look like one at first (discussion 207)
        // One message is not enough then: as the fingers are lifted the distance leaps once more (116, 95, the end)
        const bool zoom = (mode_ == kOpen || mode_ == kSlide) && zooms(ms);
        if (!zoom) sureAt_ = 0;
        else if (mode_ == kSlide && !sureAt_) sureAt_ = ms;
        if (zoom && (mode_ == kOpen || ms - sureAt_ >= 40)) { beginZoom(ms, out); return; }
        else if (down_ && last_ >= twoAt_ && !spent_) slide(ms, out, true);
        if (mode_ == kZoom) zoomTo(pow(scale_ / 100.0, 1.42), ms, out);   // 1.25 for each 1.17 on the small pad (car 2026-12-29)
    }
    bool twoFingers() const { return two_; }
    bool busy() const { return two_ && (mode_ == kZoom || mode_ == kSlide || (mode_ == kBoth && (pair_ || wrap_))); }

    // the knob pushed / let go: true = it was the cursor's, not the phone's select key
    bool push(bool down, long long ms, std::string& out) {
        // two fingers scroll or zoom, or did a moment ago: no click (user 2026-12-30). Two that only rest there are the hand
        if (down && (busy() || ms < noPush_)) { eaten_ = true; return true; }
        if (down) eaten_ = false;              // its end never came: the page was gone
        if (!down && eaten_) { eaten_ = false; return true; }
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
        if (down_ && ms - last_ >= (grab_ == kHeld ? (int)kGrabSilenceMs : tap_ && grab_ == kNoGrab ? (int)kTapSilenceMs : (int)kSilenceMs)) {
            const bool tap = tap_ && grab_ == kNoGrab;
            lift(ms, out);
            silent_ = tap && tapAt_;
        }
        if (lostAt_ && ms - lostAt_ >= kLostMs) endTwo(ms, out);
        if (two_ && ms - (last_ > gestAt_ ? last_ : gestAt_) >= kTwoSilenceMs) endTwo(last_ > gestAt_ ? last_ : gestAt_, out);   // its end was lost
        if (visible_ && !push_ && !pinch_ && !pair_ && !(two_ && mode_ > kOpen) && ms - moved_ >= kHideMs) hide(out);
    }

    // the cursor gone, everything it holds down let go
    void hide(std::string& out) {
        finish(out);
        visible_ = moving_ = false;
        if (mode_ > kOpen) mode_ = kNothing;   // what two fingers did is over, they begin anew
        hx_ = hy_ = 0;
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
           kZoomSure = 25,           // percent: a zoom, however far the two went
           kSlideSoon = 280, kSlideFrom = 450,          // pad units, and 20 for each percent: a slide (F10 25 and more, its pinches 15 at most)
           kNoPushMs = 250,           // after two fingers: a push is nothing, a finger is the other of the two
           kLostMs = 180,             // one of two fingers gone for less is still there
           kApartMs = 500,            // so soon after a drag two fingers are nothing: they are the hand that lets go
           kLeaveMs = 300, kRestMs = 80, kSilentMs = 130, kLastMs = 200,
           kNoTapMs = 250,            // so soon after two fingers no tap: they are not lifted at once (500 before; in the car's
                                      // logs no touch between the two would have been one, user 2026-12-30)
           kFreeMs = 150, kFreeWay = 120,   // one finger left of the two, or down too soon: it moves the cursor once it goes
           kPanJump = 45,             // picture: a drag is never shorter. 24 and an end after 40 ms may be a tap to the phone
           // a click is what an app makes of a short way (car 2026-12-30, the app menu, mostly at the edges):
           kPanLeast = 90,            // so far at least before it is lifted
           kPanRoom = 200,            // so far it can go from where it comes down
           kPanRoomY = 300,           // up and down: each time it is lifted at the edge a list halts and lights up a row
           kPanGlideMs = 90,          // its way takes until the pad's next message (80 ms), or it halts before each
           kPanInX = 110, kPanInY = 100,   // it comes down so far off the edges, where the buttons are
           kPanSide = 28,             // aside with the first step, more than Android's slop
           kPanHoldMs = 60,           // still before it is lifted: Android takes 40 ms for a stop
           kPanAgain = 50,            // so much is left to go, or it does not come down again from the other side
           kPinchLeast = 37,          // each of the zoom's two; 22 px of it up or down
           kJump = 900,               // more in 40 ms is the other finger's place
           kLateSecond = 400, kTwoSilenceMs = 800 };
    // two fingers that slide: so far from its start their distance is no zoom; so much more zoom is worth another pair
    static double most() { return 1.15; }
    static double soon() { return 1.04; }      // the first pair: 8 % of the fingers' own (car 2026-12-30: 20 % were felt as a delay)
    enum { kBothFrom = 30, kMiddle = 150, kPairUp = 24 };   // stepBoth(): it begins; half their distance when no zoom has begun;
                                                            // up or down at least, or a list has a click
    enum Mode { kNothing, kOpen, kZoom, kSlide, kBoth };   // two fingers: ignored, not settled, settled; a zoom that moves too
    enum Grab { kNoGrab, kArmed, kHeld };           // the finger after a tap: there, dragging

    void clear() {
        visible_ = down_ = moving_ = push_ = tap_ = pinch_ = again_ = padDown_ = pair_ = pairFull_ = pairMade_ = eaten_ = duo_ = false;
        seen_ = 100; zx_ = zy_ = 0; seenAt_ = sureAt_ = toldAt_ = panAt_ = 0; rx_ = ry_ = 0; rt_ = vx_ = vy_ = 0; offAt_ = 0; silent_ = false; panFar_ = toldWay_ = 0; toldOff_ = 0;
        pairY_ = pairUp_ = 0; pairY2_ = pairUp2_ = 0; noPush_ = lostAt_ = 0; hx_ = hy_ = 0;
        two_ = spent_ = stuck_ = leaves_ = panOn_ = false; wx_ = wy_ = 0;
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
        if (s[4]) { if (lostAt_) endTwo(ms, out); else if (two_ && ms - twoAt_ >= kLeaveMs) leave(ms); lift(ms, out); return; }
        const int x = s[0] << 8 | s[1], y = s[2] << 8 | s[3];
        if (x > kRawMax || y > kRawMax) return;
        if (lostAt_ && s[5]) endTwo(ms, out);       // a new touch
        if (two_ || (spent_ && !s[5])) { twoSample(x, y, s[5] != 0, ms, out); return; }
        spent_ = false;
        if (down_ && s[5] && ms - start_ < kSplitMs) {      // still the same touch
            lx_ = bx_ = x; ly_ = by_ = y;
            last_ = ms;
            return;
        }
        if (silent_ && !down_ && !s[5] && tapAt_) {         // the pad only paused, the finger was never lifted: no tap yet
            down_ = tap_ = true;
            tapAt_ = 0;
            last_ = ms - 40;
        }
        silent_ = false;
        if (!down_ || s[5] || ms - last_ >= (grab_ == kHeld ? (int)kGrabSilenceMs : (int)kSilenceMs)) {   // a touch begins
            lift(ms, out);
            settle(out);
            down_ = true;
            start_ = ms;
            tap_ = s[5] && visible_ && (!push_ || tapUntil_) && !pinch_ && ms - knob_ >= kAfterKnobMs && ms - gestAt_ >= kNoTapMs;
            grab_ = tap_ && tapAt_ ? kArmed : kNoGrab;
            spent_ = ms - gestAt_ < kNoPushMs; // the other finger of the two
            stuck_ = false;
            wx_ = x; wy_ = y;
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
            endPinch(out);
            endPan(out);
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
    // one finger after two: until it clearly goes its way it may be the one that is lifted last. Then the cursor's, from here
    // on; no tap. Not the one that ended a drag, nor a hand on the knob
    void free(bool anew, long long ms) {
        if (anew) { wx_ = lx_; wy_ = ly_; return; }
        if (stuck_ || push_ || ms - gestAt_ < kFreeMs || ms - knob_ < kAfterKnobMs || ms < quiet_) return;
        if (abs(lx_ - wx_) < kFreeWay && abs(ly_ - wy_) < kFreeWay) return;
        spent_ = tap_ = false;
        moving_ = true;
        if (!visible_) show();
        start_ = moved_ = ms;                  // a second one right after: the cursor goes back
        tx_ = cx_; ty_ = cy_;
    }
    void twoSample(int x, int y, bool first, long long ms, std::string& out) {
        const bool anew = !down_ || first || ms - last_ >= kSilenceMs || abs(x - lx_) > kJump || abs(y - ly_) > kJump;
        const int dx = x - lx_, dy = ly_ - y;  // on the screen: right, down
        const double dt = ms > last_ ? (double)(ms - last_) : 40;
        if (anew) {
            if (!down_) start_ = ms;
            down_ = true;
            bx_ = zx_ = x; by_ = zy_ = y;      // not where a finger was the last time (car 2026-12-30: zooms began as a scroll)
        }
        tap_ = moving_ = false;
        if (!anew && lostAt_ && mode_ == kOpen && (abs(dx) > kJump / 4 || abs(dy) > kJump / 4)) {   // the other one's place, no way
            bx_ += dx; by_ -= dy; zx_ += dx; zy_ -= dy;
        }
        lx_ = x; ly_ = y;
        last_ = ms;
        if (spent_ && !two_) free(anew, ms);
        if (anew || spent_) return;
        if (lostAt_) {
            if ((mode_ == kSlide || mode_ == kBoth) && abs(dx) < kJump / 2 && abs(dy) < kJump / 2) {
                const double b = panGain(sqrt((double)dx * dx + (double)dy * dy) * 40 / dt);
                hx_ += dx * b; hy_ += dy * b;
            }
            return;
        }
        {
            const double a = panGain(sqrt((double)dx * dx + (double)dy * dy) * 40 / dt) / dt;
            vx_ = (vx_ + dx * a) / 2; vy_ = (vy_ + dy * a) / 2;
        }
        if (mode_ == kBoth) {
            if (abs(dx) < kNoise && abs(dy) < kNoise) return;
            const double b = panGain(sqrt((double)dx * dx + (double)dy * dy) * 40 / dt);
            ox_ += dx * b; oy_ += dy * b;
            moved_ = ms;
            glide_ = ms + kGlideMs;
            stepBoth(ms, out);
            return;
        }
        if (slide(ms, out)) return;
        if (mode_ != kSlide || push_ || pinch_ || (leaves_ && !pan_)) return;     // let go already: no other finger for what is left of the two
        rx_ += dx; ry_ += dy; rt_ += dt;       // a slow finger's short ways add up, or the list goes by fits and starts
        if (abs(rx_) < kNoise && abs(ry_) < kNoise) return;
        moved_ = ms;
        const double g = panGain(sqrt((double)rx_ * rx_ + (double)ry_ * ry_) * 40 / rt_);
        ox_ += rx_ * g; oy_ += ry_ * g;
        rx_ = ry_ = 0; rt_ = 0;
        glide_ = now_ + kPanGlideMs;
        stepPan(ms, out);
    }
    // is it one? The F10's and the F36's: 30 units and more for a percent, pinches 27 at most by then; a pinch may show in
    // C44 first, so early only with news of the scale
    // A zoom, or two fingers that slide? From 55 gestures of the F10 and the F36 (2026-12-30): the first distance the pad
    // tells after their start is often a leap (100, 165, 166, 168: a slide), so the change counts from there; then a zoom
    // goes at most 15 units on the pad for each percent, a slide 23 and more, and a slide's percents end at 25
    bool zooms(long long ms) const {
        if (!seen_ || (seenAt_ && ms - seenAt_ < 40)) return false;
        const double off = 100 * fabs(log((double)scale_ / seen_));
        if (off >= kZoomSure) return true;
        if (mode_ != kOpen) return false;
        const double way = gone();
        return (off >= 9 && way <= 12 * off) || (off >= 15 && way <= 20 * off);
    }
    // on the pad, since the distance is measured; the place may be lifted already, that comes before the gesture's end
    double gone() const {
        return last_ >= twoAt_ ? sqrt((double)(lx_ - zx_) * (lx_ - zx_) + (double)(ly_ - zy_) * (ly_ - zy_)) : 0;
    }
    void beginZoom(long long ms, std::string& out) {
        // the leap at the start was the fingers' own if it goes the same way
        if (seen_ && seen_ != 100 && scale_ != seen_ && (seen_ > 100) != (scale_ > seen_)) {
            const int s = scale_ * base_ / 100;
            base_ = seen_ * base_ / 100 > 0 ? seen_ * base_ / 100 : 1;
            scale_ = percent(s);
        }
        if (!visible_) show();
        if (push_ && tapUntil_) pushUp(out);   // a tap just before
        endPan(out);
        endPinch(out);
        had_ = 1;
        wrap_ = false;                         // the scroll's, before it
        const double r = pow(scale_ / 100.0, 1.42);    // 1.25 for each 1.17 on the small pad (car 2026-12-29)
        if (!both_) {
            mode_ = kZoom;
            zoomTo(r, ms, out);
            return;
        }
        mode_ = kBoth;
        duo_ = true;
        ratio_ = r;
        moved_ = ms;
        zoomGlide_ = glide_ = ms + kGlideMs;
        stepBoth(ms, out);
    }
    int percent(int s) const { s = (s ? s : 1) * 100 / base_; return s ? s : 1; }     // never 0: found() divides by it
    int apart() const { return seen_ ? abs(scale_ * 100 / seen_ - 100) : 0; }      // percent
    double wayNow() const { return last_ >= twoAt_ ? sqrt((double)(lx_ - bx_) * (lx_ - bx_) + (double)(ly_ - by_) * (ly_ - by_)) : 0; }
    // told: the distance is of now. If not it may be 160 ms old, as the pad leaves one out when the second finger comes: then
    // only if it looked like a slide already (8 of 20 zooms began with 90 px of a scroll, car 2026-12-30)
    bool slide(long long ms, std::string& out, bool told = false, bool over = false) {
        const int x = lx_, y = ly_, off = apart();
        const double way = wayNow();
        if (mode_ == kOpen && lostAt_ == 0 && abs(seen_ - 100) > 30 && seenAt_ && ms - seenAt_ < 60) return false;     // 100, 162: the next one tells
        if (!told && mode_ == kOpen && (!seen_ || (toldOff_ > 2 && toldWay_ < 25 * toldOff_))) return false;
        if (mode_ != kOpen || push_ || !((way >= kSlideFrom && way > 20 * off) || ((told_ > 0 || over) && way >= kSlideSoon && way > 30 * off))) return false;
        mode_ = kSlide;
        rx_ = ry_ = 0; rt_ = 0;
        wrap_ = false;
        if (!visible_) show();
        endPinch(out);                         // a zoom just before, not at its end yet
        endPan(out);
        const double g = panGain(way * 40 / (ms > twoAt_ + 40 ? (double)(ms - twoAt_) : 40));
        ox_ = (x - bx_) * g; oy_ = (by_ - y) * g;          // the way so far counts
        const double n = sqrt(ox_ * ox_ + oy_ * oy_);
        if (n < kPanJump) { ox_ *= kPanJump / n; oy_ *= kPanJump / n; }
        glide_ = now_ + kPanGlideMs;
        stepPan(ms, out);
        moved_ = ms;
        return true;
    }
    // picture pixels for a pad unit, by the units in 40 ms: half the pad's height, slowly, is half the picture's
    // equal, for places and ratios. Never == : the car counts in the x87's 80 bits, there a value differs from itself once it is
    // stored, and a scroll was "at the edge" with every step (car 2026-12-30: lifted and put down again every 170 ms)
    static bool same(double a, double b) { return fabs(a - b) < 1e-4; }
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
        if (duo_) { stepBoth(ms, out); return; }
        // even steps: by the time since the last one, and none that a message squeezes in between two ticks
        const long long since = now_ - panAt_;
        if (pan_ && since >= 0 && since < kStepMs - 4) return;
        const double n = sqrt(ox_ * ox_ + oy_ * oy_);
        const bool wide = fabs(ox_) > fabs(oy_);
        bool first = false;
        if (!pan_) {
            if (n < (wrap_ ? kPanAgain : kPanJump - 1)) { if (panEnd_) endPan(out); return; }
            ux_ = ox_ / n; uy_ = oy_ / n;
            fx_ = clamp(cx_, left() + kPanInX, right() - kPanInX); fy_ = clamp(cy_, kPanInY, kH - kPanInY);
            if (wide) fx_ = ox_ > 0 ? clamp(fx_, 0, right() - kPanRoom) : clamp(fx_, left() + kPanRoom, kW);
            else fy_ = oy_ > 0 ? clamp(fy_, 0, kH - kTop - kPanRoomY) : clamp(fy_, kTop + kPanRoomY, kH);
            gx_ = fx_; gy_ = fy_;
            // the first step goes aside too, the next ones back: over a list that scrolls the other way only, a finger that
            // stays in the row was a click on it, however far it went (car 2026-12-30)
            sideX_ = wide ? 0 : fx_ < kW / 2 ? kPanSide : -kPanSide;
            sideY_ = !wide ? 0 : fy_ < kH / 2 ? kPanSide : -kPanSide;
            sideEnd_ = ms + kGlideMs + kStepMs;
            pan_ = first = true;
            panOn_ = false;
            panEdge_ = false;
            panFar_ = 0;
            if (wrap_) glide_ = now_ + kPanGlideMs;
            line(out, kScreen, kDown, 0, 1, (int)(fx_ + 0.5), (int)(fy_ + 0.5));
        }
        const double dt = first ? (double)kStepMs : clamp((double)since, 1, 2 * kStepMs);
        panAt_ = now_;
        const int x0 = panX(), y0 = panY();
        if (!first && (sideX_ || sideY_)) {
            const double p = part(sideEnd_, ms);
            sideX_ = p == 1 ? 0 : sideX_ * (1 - p);
            sideY_ = p == 1 ? 0 : sideY_ * (1 - p);
        }
        if (!panEdge_ && n >= 0.5) {
            double p = glide_ - now_ < kStepMs / 2 ? 1 : dt / (glide_ - now_ + dt);
            if (first && p * n < kPanJump) p = clamp(kPanJump / n, 0, 1);      // a drag at once, no finger that rests
            const double mx = ox_ * p, my = oy_ * p;
            const double tx = clamp(fx_ + mx, left(), right()), ty = clamp(fy_ + my, kTop, kH - kTop);
            panEdge_ = wide ? !same(tx, fx_ + mx) : !same(ty, fy_ + my);
            const double far = sqrt((tx - gx_) * (tx - gx_) + (ty - gy_) * (ty - gy_));
            if (far > panFar_) panFar_ = far;
            if (wide) { ox_ -= tx - fx_; oy_ -= my; } else { oy_ -= ty - fy_; ox_ -= mx; }
            fx_ = tx; fy_ = ty;
        } else if (!panEdge_) {
            ox_ = oy_ = 0;
            if (panEnd_ && ms >= glide_) panLeast();
        }
        const bool moved = first || panX() != x0 || panY() != y0;
        if (moved) {
            line(out, kScreen, kMove, 0, 1, panX(), panY());
            panStill_ = now_;                  // not ms: of the pad's two samples the first is 40 ms old
        }
        // the fingers are off the pad: let go with the last of the way, still moving, the app lets it run out by itself. It stood
        // for 60 to 320 ms before, the list stopped dead (user 2026-12-30). A short one is made longer first, see panLeast()
        // Fingers that rested before stopped it on purpose: still first, as ever
        // (rt_: so long without a way; the pad may say nothing at all of them). Not for a finger that is lost only (lostAt_)
        const bool off = !first && (panEnd_ || leaves_) && rt_ < kRestMs && offAt_ - last_ < kSilentMs;
        if (off && !panEdge_ && !panOn_ && panFar_ < kPanLeast - 1 && sqrt(ox_ * ox_ + oy_ * oy_) < 0.5) {   // too short yet: on, as fast as the fingers went
            const double v = vx_ * ux_ + vy_ * uy_, more = kPanLeast - ((fx_ - gx_) * ux_ + (fy_ - gy_) * uy_);
            if (v > 0 && v * v > 0.7 * (vx_ * vx_ + vy_ * vy_) && more >= 1 && more <= v * kLastMs) {      // and the same way
                panOn_ = true;                 // once only, or it never ends
                ox_ = ux_ * more; oy_ = uy_ * more; glide_ = now_ + (long long)(more / v);
                return;
            }
        }
        if (off && !sideX_ && !sideY_ && sqrt(ox_ * ox_ + oy_ * oy_) < (panEdge_ ? (double)kPanAgain : 0.5) && panFar_ >= kPanLeast - 1) {
            const bool end = panEnd_;
            endPan(out);
            wrap_ = !end;                      // they may be back in a moment
            return;
        }
        if (moved) return;
        if (sideX_ || sideY_ || ms - panStill_ < kPanHoldMs) return;
        if (panEdge_) { panUp(out); wrap_ = true; }
        else if (panEnd_ && ms >= glide_ && n < 0.5) endPan(out);
    }
    // "both", from beginZoom() on: two fingers on the phone, on a slant as the zoom's. Their middle goes the way of the one place the pad tells of,
    // their distance is the pad's percent, both at any time. Down as the first of it is more than nothing; at an edge, or
    // with no more room for the zoom, up and down again as stepPan's one finger; aside at first and still at the end as that
    void stepBoth(long long ms, std::string& out) {
        const double n = sqrt(ox_ * ox_ + oy_ * oy_), left = ratio_ / had_;
        const bool wide = fabs(ox_) > fabs(oy_);
        bool first = false;
        if (!pair_) {
            const double least = wrap_ ? most() : soon();
            if (left < least && left > 1 / least) {
                ox_ = oy_ = 0;                 // only a zoom puts two fingers down, a slide is one finger's
                if (panEnd_) endPan(out);
                return;
            }
            if (!visible_) show();
            from_ = half_ = left >= soon() ? (double)kNear : left <= 1 / soon() ? (double)kFar : (double)kMiddle;
            ux_ = n >= 1 ? ox_ / n : 0; uy_ = n >= 1 ? oy_ / n : 0;
            startAt(fx_, cx_, n >= 1 && wide ? ox_ : 0, lowX(), highX(), kPanInX);
            startAt(fy_, cy_, n >= 1 && !wide ? oy_ : 0, lowY(), highY(), kPanInY);
            gx_ = fx_; gy_ = fy_;
            const bool zooms = from_ != kMiddle;            // a finger's way of the zoom and of the slide may cancel out: aside both ways
            sideX_ = wide && !zooms ? 0 : fx_ < kW / 2 ? kPanSide : -kPanSide;
            sideY_ = !wide && !zooms ? 0 : fy_ < kH / 2 ? kPanSide : -kPanSide;
            sideEnd_ = ms + kGlideMs + kStepMs;
            pair_ = first = true;
            panEdge_ = pairFull_ = pairMade_ = false;
            pairY_ = pairY2_ = -1; pairUp_ = pairUp2_ = 0; panFar_ = 0;
            if (wrap_) glide_ = zoomGlide_ = ms + kGlideMs;
            const double sx = sideX_, sy = sideY_;
            sideX_ = sideY_ = 0;
            pairLine(out, kDown, 0, 1);
            pairLine(out, kDown2, 1, 2);
            sideX_ = sx; sideY_ = sy;
        }
        const int x0 = panX(), y0 = panY(), h0 = (int)(half_ * 4);
        if (!first && (sideX_ || sideY_)) {
            const double p = part(sideEnd_, ms);
            sideX_ = p == 1 ? 0 : sideX_ * (1 - p);
            sideY_ = p == 1 ? 0 : sideY_ * (1 - p);
        }
        if (!panEdge_ && !pairFull_ && !pairMade_) {
            const double d = from_ * left - from_, w = from_ + d + clamp(d, -kSlop, kSlop);
            goal_ = clamp(w, kNear, kFar);
            const double z = part(zoomGlide_, ms);
            half_ = z == 1 ? goal_ : half_ + (goal_ - half_) * z;
            pairFull_ = same(half_, goal_) && (w > kFar * most() || w < kNear / most());
            double p = part(glide_, ms);
            if (first && n >= kBothFrom && p * n < kPanJump) p = clamp(kPanJump / n, 0, 1);
            const double mx = ox_ * p, my = oy_ * p;
            const double tx = clamp(fx_ + mx, lowX(), highX()), ty = clamp(fy_ + my, lowY(), highY());
            ox_ -= mx; oy_ -= my;              // at the edge the zoom goes on, the slide does not
            fx_ = tx; fy_ = ty;
            const double far = pairGone(fx_ - gx_, fy_ - gy_);
            if (far > panFar_) panFar_ = far;
        }
        if (first || panX() != x0 || panY() != y0 || (int)(half_ * 4) != h0) {
            pairLine(out, kMove, 0, 2);
            panStill_ = now_;
            return;
        }
        const bool end = panEnd_ && ms >= glide_ && ms >= zoomGlide_;
        if ((panEdge_ || pairFull_ || end) && !sideX_ && !sideY_) {    // and still for a moment after that
            if (pairLeast()) {
                pairLine(out, kMove, 0, 2);
                panStill_ = now_;
                return;
            }
            if (pairUp_ < kPairUp || pairUp2_ < kPairUp) {   // the slide and the zoom undid each other: aside and back, once
                sideY_ = pairAside();
                pairUp_ = pairUp2_ = kPairUp;
                sideEnd_ = ms + kGlideMs;
                pairLine(out, kMove, 0, 2);
                panStill_ = now_;
                return;
            }
        }
        if (sideX_ || sideY_ || ms - panStill_ < kPanHoldMs) return;
        if (panEdge_ || pairFull_) {
            const double d = half_ - from_, far = fabs(d) <= 2 * kSlop ? d / 2 : d > 0 ? d - kSlop : d + kSlop;
            had_ *= (from_ + far) / from_;
            pairUp(out);
            wrap_ = true;
        }
        else if (end) endPan(out);
    }
    double lowX() const { return left() + half_ * 0.8; }
    double highX() const { return right() - half_ * 0.8; }
    double lowY() const { return kTop + half_ * 0.6; }
    double highY() const { return kH - kTop - half_ * 0.6; }
    // where their middle comes down: by the cursor, both fingers off the edges, with room the way it goes
    static void startAt(double& v, double at, double way, double lo, double hi, double in) {
        const double a = lo + in < hi - in ? lo + in : (lo + hi) / 2, b = lo + in < hi - in ? hi - in : a;
        v = way > 0 ? clamp(at, a, clamp(hi - kPanRoom, a, b)) : way < 0 ? clamp(at, clamp(lo + kPanRoom, a, b), b) : clamp(at, a, b);
    }
    void pairLine(std::string& out, int action, int index, int n) {
        px_ = clamp(panX(), half_ * 0.8 + 1, kW - 2 - half_ * 0.8);    // aside may be off the picture
        py_ = clamp(panY(), half_ * 0.6 + 1, kH - 2 - half_ * 0.6);
        const int first = (int)(py_ + half_ * 0.6);     // the first finger's way up or down, the most of it: a list's click
        if (pairY_ < 0) pairY_ = first;
        if (abs(first - pairY_) > pairUp_) pairUp_ = abs(first - pairY_);
        const int second = (int)(py_ - half_ * 0.6);
        if (pairY2_ < 0) pairY2_ = second;
        if (abs(second - pairY2_) > pairUp2_) pairUp2_ = abs(second - pairY2_);
        pinchLine(out, action, index, n);
    }
    // how far the nearer of the two is from where it came down
    double pairGone(double mx, double my) const {
        const double d = half_ - from_, ax = mx - d * 0.8, ay = my + d * 0.6, bx = mx + d * 0.8, by = my - d * 0.6;
        const double a = sqrt(ax * ax + ay * ay), b = sqrt(bx * bx + by * by);
        return a < b ? a : b;
    }
    // A short way is a click, see above, and each finger counts: a slide whose fingers drift apart leaves one of them almost
    // where it came down (the app menu, car 2026-12-30). A slide goes on its way till both are far enough, aside where the
    // edge is; a zoom goes on apart or together
    bool pairLeast() {
        if (pairMade_ || panFar_ >= kPanLeast - 1) return false;
        const double mx = fx_ - gx_, my = fy_ - gy_, gone = sqrt(mx * mx + my * my), d = half_ - from_;
        if (gone < 4 && (fabs(d) >= 4 || panFar_ >= kPinchLeast) && (pairGone(mx, my) >= kPinchLeast || panFar_ >= kPinchLeast)) return false;
        if (gone > fabs(d) * 0.5 || fabs(d) < 4) {
            if (pairGone(mx, my) >= kPanLeast - 1) return false;
            const double wx = gone >= 8 ? mx / gone : ux_, wy = gone >= 8 ? my / gone : uy_;
            const double cx = fx_, cy = fy_;
            for (int way = 0; way < 4; ++way) {        // on, aside, the other side, back
                const double vx = way == 0 ? wx : way == 1 ? -wy : way == 2 ? wy : -wx, vy = way == 0 ? wy : way == 1 ? wx : way == 2 ? -wx : -wy;
                if (!vx && !vy) break;
                for (int k = 6; k <= 300; k += 6) {
                    fx_ = clamp(cx + vx * k, lowX(), highX()); fy_ = clamp(cy + vy * k, lowY(), highY());
                    if (pairGone(fx_ - gx_, fy_ - gy_) >= kPanLeast) return pairMade_ = true;
                }
            }
            fx_ = cx; fy_ = cy;
        }
        else if (pairGone(mx, my) >= kPinchLeast) return false;
        const double way = (d > 0 && from_ < kFar) || same(from_, kNear) ? 1 : -1;
        for (int k = 0; k < 125 && half_ + way >= kNear && half_ + way <= kFar && pairGone(mx, my) < kPinchLeast; ++k) half_ += way;
        fx_ = clamp(fx_, lowX(), highX()); fy_ = clamp(fy_, lowY(), highY());
        return pairMade_ = true;
    }
    double pairAside() const {                 // the one that needs it further from where it came down
        const bool first = pairUp_ < kPairUp;
        return (first ? fy_ + half_ * 0.6 >= pairY_ : fy_ - half_ * 0.6 >= pairY2_) ? kPanSide : -kPanSide;
    }
    void pairUp(std::string& out) {
        if (!pair_) return;
        pair_ = false;
        if (pairLeast()) pairLine(out, kMove, 0, 2);
        if (pairUp_ < kPairUp || pairUp2_ < kPairUp) {
            sideX_ = 0; sideY_ = pairAside();
            pairLine(out, kMove, 0, 2);
            sideY_ = 0;
            pairLine(out, kMove, 0, 2);
        }
        pairLine(out, kUp2, 1, 2);
        pairLine(out, kUp, 0, 1);
    }
    int panX() const { return (int)(clamp(fx_ + sideX_, 1, kW - 2) + 0.5); }     // aside may be off the picture
    int panY() const { return (int)(clamp(fy_ + sideY_, 1, kH - 2) + 0.5); }
    bool panLeast() {
        const double n = sqrt((fx_ - gx_) * (fx_ - gx_) + (fy_ - gy_) * (fy_ - gy_));
        if (n >= kPanLeast - 1 || panFar_ >= kPanLeast - 1) return false;      // there and back: it was far enough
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
        pairUp(out);
        if (duo_) {
            had_ = ratio_ = 1;
            wrap_ = duo_ = false;
        }
        ox_ = oy_ = 0;
        panEnd_ = false;
    }
    // the finger that is held down (the knob pushed, a tap and drag): on to the cursor
    void stepPush(long long ms, std::string& out) {
        if (!push_ || tapUntil_) return;
        if (!same(sx_, cx_) || !same(sy_, cy_)) {
            const int x0 = x(), y0 = y();
            const double p = part(glide_, ms);
            sx_ = p == 1 ? cx_ : sx_ + (cx_ - sx_) * p;
            sy_ = p == 1 ? cy_ : sy_ + (cy_ - sy_) * p;
            if (x() != x0 || y() != y0) line(out, kScreen, kMove, 0, 1, x(), y());
        }
        if (letGo_ && same(sx_, cx_) && same(sy_, cy_)) pushUp(out);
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
    // The pad takes two fingers close to each other, or a light one, for one now and then (recordings: for 80 to 160 ms). Till
    // kLostMs the two are still two: nothing is lifted, the way meanwhile is kept and goes on when both are back. A finger
    // lifted, or a new touch, and it was the end
    void leave(long long ms) {
        if (!leaves_) offAt_ = ms;
        leaves_ = true;
    }
    void lose(long long ms) {
        gestAt_ = lostAt_ = ms;
        hx_ = hy_ = 0;
    }
    void found(int scale, long long ms, std::string& out) {
        lostAt_ = 0;
        const int s = scale;
        if (s && abs(s * 100 / base_ - scale_) > 20) base_ = s * 100 / scale_ > 0 ? s * 100 / scale_ : 1;   // it counts anew (from 100, or 222 and then 158)
        if ((hx_ || hy_) && (mode_ == kSlide || mode_ == kBoth)) {
            ox_ += hx_; oy_ += hy_;
            glide_ = ms + kGlideMs;
            stepPan(ms, out);
        }
        hx_ = hy_ = 0;
    }
    void endTwo(long long ms, std::string& out) {
        if (mode_ == kOpen) slide(ms, out, true, true);      // a short one, over before it could be told
        gestAt_ = lostAt_ && lostAt_ < ms ? lostAt_ : ms;    // when there were two the last time: no tap for kNoTapMs
        if (busy()) noPush_ = ms + kNoPushMs;
        two_ = false;
        mode_ = kNothing;
        if (!leaves_) offAt_ = lostAt_ && lostAt_ < ms ? lostAt_ : ms;
        lostAt_ = 0;
        spent_ = down_;                        // a finger left on the pad: see free()
        stuck_ = leaves_ = false;
        wx_ = lx_; wy_ = ly_;
        panEnd_ = pan_ || pair_ || ox_ || oy_ || (duo_ && !same(ratio_, had_));  // the last of the way first, then lifted: tick()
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
        endPinch(out);                         // the last of two fingers' way may still be going
        endPan(out);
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
        if (same(ratio, ratio_) && (pinch_ || again_)) return;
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
        if (!same(half_, goal_)) {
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
        const bool full = (more > most() && same(half_, kFar)) || (more < 1 / most() && same(half_, kNear));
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
            half_ = from_ + (same(from_, kNear) ? kPinchLeast : -kPinchLeast);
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
    bool focus_, barRight_, both_;
    int bar_;
    bool visible_, down_, moving_, push_, tap_, pinch_, again_, padDown_;   // tap_: the touch may still be a tap
    bool two_, spent_;       // two fingers on the pad; one is left of them
    bool panOn_;             // this drag was made longer already, see stepPan()
    bool leaves_;            // one of the two is off, as it seems: the scroll's finger does not wait for more
    bool stuck_;             // that one does nothing until it is lifted: it ended a drag
    int wx_, wy_;            // where it was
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
    bool pair_, pairFull_, pairMade_;   // stepBoth(): both are down; no room for more zoom; moved on as it was too little
    int pairY_, pairUp_, pairY2_, pairUp2_;   // where each came down, its most up or down
    bool duo_;               // the zoom is stepBoth()'s
    int seen_, zx_, zy_;     // zooms(): the first distance it measured, where and when
    long long seenAt_, sureAt_, toldAt_;
    int rx_, ry_;            // two fingers that slide: the way not passed on yet, and its time
    double rt_, vx_, vy_;    // vx_, vy_: of the two on the pad, as the screen's finger goes, px in 1 ms
    long long offAt_;        // when leaves_ or panEnd_ began
    long long panAt_;        // the last step of their finger on the screen
    int toldOff_;            // slide(): the distance as last told, and the way by then
    double toldWay_, panFar_;          // the farthest it was from where it came down, of two the nearer one
    bool silent_;            // the last touch ended as the pad said nothing more, not with a lift
    bool eaten_;             // a push that was none
    long long noPush_, lostAt_;
    double hx_, hy_;         // the way while one of the two is lost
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
