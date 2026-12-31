// Host test of pdc_state.hpp with the event order of the car log of 2026-12-13 (F10, two reverses in one drive):
//   g++ -Wall -Wextra -Isrc/idrive src/idrive/test_pdc_state_host.cpp && ./a.out
// The model below is the plugin's use of it: the picture hidden by the park display's opening, PDCStatus 1 / 2, the
// decoder's own rule (gear R hides at once), our page getting the focus, and the hold page's lines.
#include <stdio.h>
#include "pdc_state.hpp"

static int g_fail = 0, g_checks = 0;
static void check(bool ok, const char* what)
{
    ++g_checks;
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        ++g_fail;
}

static const int kApps[3] = {10, 11, 12};   // the park display, side view, night vision (newer NBT builds)

struct Car {
    bool early;            // the park display's opening counts (the fix); false = the code before 2026-12-13
    bool cameras;          // so do the side view and night vision over our page (2026-12-17); false = the code before
    bool focusEnds;        // our focus can end it (the fix)
    bool pollEnds;         // TargetPoll can end it while our page keeps the focus (2026-12-16)
    bool focusCounts;      // an open over our page counts whatever iDrive's active application says (2026-12-21)
    int active;            // iDrive's active application at the hook (curApp; 9 as in the F06 log's opens)
    bool focused;          // our page has the focus (holdFocused)
    long long focusAt;     // its last focus change (Entry::lastFocusMs), -1: never opened
    bool savedHold;        // a camera display opened over our page (g_oeMacroSavedHold)
    bool on;               // the plugin's g_pdcActive
    bool sideOnly;         // g_sideOnly
    long long onMs;
    int gear;
    bool hidden;           // picture hidden / keys not forwarded
    long long hiddenAt;
    int linesRule;         // the hold page's lines: 0 as before 2026-12-17, 1 that day's rule (de34ccad: off at R, with
                           // a camera display, our page away or just back), 2 today's
    bool session;          // a CarPlay / Android Auto session runs
    bool linesOff;         // the hold page's lines are off
    bool flash;            // the picture went from our page with the lines still on it
    explicit Car(bool fixed)
        : early(fixed), cameras(fixed), focusEnds(fixed), pollEnds(fixed), focusCounts(fixed), active(9),
          focused(false), focusAt(-1), savedHold(false), on(false), sideOnly(false), onMs(0), gear(-1), hidden(false), hiddenAt(-1),
          linesRule(fixed ? 2 : 0), session(true), linesOff(false), flash(false) {}
    void hide(long long t)
    {
        if (hidden) return;
        hidden = true;
        hiddenAt = t;
        if (session && focused && !linesOff) flash = true;
    }
    void pdcOn(long long t) { if (!on) onMs = t; on = true; sideOnly = false; hide(t); }
    // a show request: Entry::hold() is refused while a camera counts as on
    void button(long long t, const char* why) { if (buttonEndsCamera(on, sideOnly, why)) on = false; if (!on) focus(t); }
    // MENU: iDrive's menu comes, nbt_knob writes the key, TargetPoll reads it (menuLeftCamera)
    void menu(long long t, bool fixed)
    {
        if (fixed && menuLeftCamera(on, focused, "MENU", (long)(t / 1000), (long)(onMs / 1000)))
            on = savedHold = false;
    }
    void lines(long long t)   // Entry::holdLines
    {
        if (linesRule == 1 && focusAt >= 0)
            linesOff = session && (on || gear == kGearReverse || !focused || t - focusAt < 1000);
        else if (linesRule == 2)
            linesOff = holdLinesOff(session, focusAt >= 0, true);
    }
    void gearIs(long long t, int g)   // nbt_decoder: R hides at once
    {
        if (g >= 0) gear = g;
        if (g == kGearReverse) { hide(t); lines(t); }
    }
    void blur(long long t) { focused = false; focusAt = t; lines(t); }
    // the hook: opening, then iDrive's own call (its display takes the focus from our page), then the lines; closing
    // after it opened over our page: straight back to our page
    void display(long long t, int app, bool open)
    {
        if (open) {
            const bool inMacro = oeIsMacroApp(active, kApps);
            if ((focusCounts ? parkOpenCounts(inMacro, focused) : !inMacro) &&
                !preserveParkReturn(on, savedHold))
                savedHold = focused;
            if (early && cameraDisplayOpening(app, open, kApps, cameras && savedHold)) {
                const bool side = app != kApps[0] && (!on || sideOnly);
                pdcOn(t);
                sideOnly = side;
            }
            if (focused) blur(t);
            lines(t);
        } else if (savedHold) {
            savedHold = on = false;
            focus(t);
        }
    }
    void pdc(long long t, int st) { if (st == 1) pdcOn(t); else if (st == 2) on = false; }
    void focus(long long t)
    {
        focused = true;
        focusAt = t;
        if (focusEnds && pdcOverOnOurFocus(on, t - onMs))
            on = false;
        lines(t);
        if (!on)
            hidden = false;   // holdView: the hidden flag goes unless the parking assistant is on
    }
    void poll(long long t)   // TargetPoll, every 250 ms
    {
        if (pollEnds && pdcOverInFront(on, focused, t - onMs))
            on = hidden = false;
        lines(t);
    }
};

int main()
{
    check(parkReturnWithoutFocus(true, false, 500, false) && !parkReturnWithoutFocus(true, false, 250, false) &&
          !parkReturnWithoutFocus(true, true, 500, false) && !parkReturnWithoutFocus(false, false, 5000, false),
          "our page back without the focus: asked for after 0.5 s, not when it has it or is not there");
    check(parkReturnWithoutFocus(false, false, 0, true) && !parkReturnWithoutFocus(true, true, 0, true),
          "a car without a camera: asked for at once, not when it has the focus");
    check(carNumber("{\"gear\":2}") == 2 && carNumber("{\"PDCStatus\":1}") == 1 && carNumber("{\"gear\":15}") == 15,
          "carNumber reads the CDS values");
    check(carNumber("") == -1 && carNumber("{\"error\":}") == -1 && carNumber(0) == -1, "carNumber: no number = -1");
    const int old[3] = {12, 13, 14};
    check(cameraDisplayOpening(10, true, kApps, false) && !cameraDisplayOpening(10, false, kApps, true),
          "the park display (app 10) opening counts wherever it opens, closing not");
    check(cameraDisplayOpening(11, true, kApps, true) && cameraDisplayOpening(12, true, kApps, true) &&
          !cameraDisplayOpening(11, true, kApps, false) && !cameraDisplayOpening(12, true, kApps, false) &&
          !cameraDisplayOpening(1, true, kApps, true),
          "the side view (11) and night vision (12) count over our page only, multimedia (1) never");
    check(cameraDisplayOpening(12, true, old, false) && cameraDisplayOpening(13, true, old, true) &&
          !cameraDisplayOpening(13, true, old, false) && !cameraDisplayOpening(10, true, old, true),
          "older firmware (B13322A): park display 12, side view 13 over our page; app 10 is none of them");

    // first reverse, plugin log 3041.631 ff.: N, the park display opens, then R, then PDCStatus 1 after 1.1 s
    for (int fixed = 0; fixed <= 1; ++fixed) {
        Car c(fixed != 0);
        c.gearIs(3041631, 1);
        c.display(3041765, 10, true);
        c.gearIs(3042132, kGearReverse);
        c.pdc(3042857, 1);
        if (fixed)
            check(c.hiddenAt == 3041765, "first reverse: the picture goes when the park display opens (3041.765), 0.37 s before the car says R");
        else
            check(c.hiddenAt == 3042132, "first reverse, code before: the picture went only with R (3042.132), after the display had opened");
    }

    // second reverse, 3395.315 ff.: R, display, PDCStatus 1; N, P; no PDCStatus 2, no close; our page's focus at 3667.007
    for (int fixed = 0; fixed <= 1; ++fixed) {
        Car c(fixed != 0);
        c.gearIs(3395315, kGearReverse);
        c.display(3395351, 10, true);
        c.pdc(3395449, 1);
        c.gearIs(3419709, 1);
        c.gearIs(3420509, 3);
        c.focus(3667007);
        if (fixed)
            check(!c.on && !c.hidden, "R, N, P without an off: our page's focus in P ends it, picture and keys back");
        else
            check(c.on && c.hidden, "R, N, P without an off, code before: still on after 4 minutes, picture and keys blocked (the freeze)");
    }

    // car 2026-12-16 (plugin log 401.789 ff.): N, the park display opens, R; BACK in R brings our page back at 405.966,
    // and BMW's camera stream ended within that second (system log 00:06:46: capture thread stopped, window 1052 gone).
    // Until 2026-12-21 the gear R kept it on: the hold page without the picture until N and the next poll (411.216)
    {
        Car c(true);
        c.gearIs(401789, 1);
        c.display(401934, 10, true);
        c.pdc(402022, 1);
        c.gearIs(402283, kGearReverse);
        c.focus(405966);
        check(!c.on && !c.hidden, "BACK in R (2026-12-16): the picture back with our page's focus at 405.966, still in R");
    }
    // car 2026-12-18 (f10test33, plugin log 194.586 ff.; the sensors broken: no PDCStatus at all): CarPlay in front, N,
    // the park display opens over our page (194.664), R (195.090); BACK in R brings our page back (210.410) and the
    // car stays in R until 267.181. With R keeping it on that was 56.8 s of the hold page without the picture or its
    // lines, every key dropped as "page not on screen"
    {
        Car c(true);
        c.focus(190000);
        c.gearIs(194586, 1);
        c.display(194664, 10, true);
        c.gearIs(195090, kGearReverse);
        c.focus(210410);
        const bool back = !c.on && !c.hidden;
        c.poll(210660);
        c.gearIs(267181, 1);
        c.poll(267431);
        check(back && !c.hidden, "BACK in R, no PDCStatus (2026-12-18): the picture back at 210.410, not at N 56.8 s later");
    }
    // the same day, f10test34 (plugin log 158.986 ff.): the park display opens over an iDrive page (159.084), R, BACK
    // (192.470; the camera's window gone at 00:03:14); the driver opens our page in R (202.173) and CarPlay's first
    // picture comes at 223.694: hidden "at once (parking assistant)", a blank page until P at 477.187
    {
        Car c(true);
        c.gearIs(158986, 1);
        c.display(159084, 10, true);
        c.gearIs(159486, kGearReverse);
        c.focus(202173);
        check(!c.on && !c.hidden, "our page opened in R after BACK (2026-12-18, f10test34): the picture shown, not 4.6 min later in P");
    }
    {   // R, then forward with the park display still in front (our page not focused): stays on
        Car c(true);
        c.gearIs(1000, kGearReverse);
        c.display(1030, 10, true);
        c.pdc(1100, 1);
        c.gearIs(5000, 5);
        c.poll(9000);
        check(c.on && c.hidden, "R then D with the park display in front: the poll leaves it on");
    }
    {   // in R as in N: a focus within 2 s of on (the display still coming up) does not end it, one after 2 s does
        Car c(true);
        c.gearIs(1000, kGearReverse);
        c.display(1030, 10, true);
        c.pdc(1100, 1);
        c.focus(1030 + kPdcFocusMinMs - 1);
        const bool early = c.on && c.hidden;
        c.focus(1030 + kPdcFocusMinMs);
        check(early && !c.on && !c.hidden, "focus in R: within 2 s of on it stays on, 2 s after on it is over");
    }
    {   // a focus right after the display opened (the display still coming up) does not end it
        Car c(true);
        c.gearIs(1000, 1);
        c.display(1100, 10, true);
        c.focus(1100 + kPdcFocusMinMs - 1);
        check(c.on && c.hidden, "focus within 2 s of on, gear N: stays on");
        c.focus(1100 + kPdcFocusMinMs);
        check(!c.on && !c.hidden, "focus 2 s after on, gear N: over");
    }
    {   // gear never reported: a focus after 2 s ends it (iDrive is showing our page)
        Car c(true);
        c.pdc(500, 1);
        c.focus(10000);
        check(!c.on && !c.hidden, "gear not known: our focus after 2 s ends it");
    }
    {   // the normal end: PDCStatus 2, then our focus (3117.741 ff.)
        Car c(true);
        c.gearIs(3071831, kGearReverse);
        c.display(3071900, 10, true);
        c.pdc(3072000, 1);
        c.gearIs(3087276, 5);
        c.pdc(3117793, 2);
        c.focus(3117800);
        check(!c.on && !c.hidden, "PDCStatus 2 then our focus: picture back as before");
    }
    {   // no parking assistant at all: the focus shows the picture, nothing else changes
        Car c(true);
        c.gearIs(100, 5);
        c.focus(200);
        check(!c.on && !c.hidden, "no parking assistant: focus shows the picture");
    }

    // The hold page's lines (2026-12-17). Car 2026-12-16, plugin log 422.085 ff.: our page in front with the picture, P,
    // N, R without the park display; nbt_decoder hid the picture 424.534 to 425.537 and the system log has no camera
    // window then: "Device connected" was what showed for that second (the flash at R)
    long long hiddenAt[2];
    for (int fixed = 0; fixed <= 1; ++fixed) {
        Car c(true);
        c.linesRule = fixed ? 2 : 0;
        c.gearIs(412030, 3);
        c.focus(422085);
        c.gearIs(424030, 1);
        c.gearIs(424531, kGearReverse);
        hiddenAt[fixed] = c.hiddenAt;
        if (!fixed) {
            check(!c.linesOff, "R, our page in front, code before: its lines over the second without the picture");
            continue;
        }
        c.gearIs(428881, 1);
        c.poll(429131);
        check(!c.flash && c.linesOff, "R, our page in front: no lines under the picture as it goes, none when it is back");
    }
    check(hiddenAt[0] == 424531 && hiddenAt[1] == 424531, "the picture goes at R as before: the lines change nothing in it");
    {   // first reverse, plugin log 401.789 ff.: the park display opens with our page in front (picture off 401.953, BMW's
        // camera window visible only at 00:06:43 in the system log), R, BACK in R (405.966), N (411.175)
        Car c(true);
        c.focus(400000);
        c.gearIs(401789, 1);
        c.display(401934, 10, true);
        const bool atDisplay = !c.flash && c.hiddenAt == 401934;
        c.pdc(402022, 1);
        c.gearIs(402283, kGearReverse);
        c.focus(405966);
        c.poll(406216);
        const bool backInR = c.linesOff;
        c.gearIs(411175, 1);
        c.poll(411216);
        check(atDisplay && backInR && c.linesOff && !c.hidden,
              "park display opening: no lines under the picture as it goes, none with BACK in R nor at N");
    }
    {   // later reverse from D (plugin log of 2026-12-15, 2938.183 ff.): R first, the display 37 ms later
        Car c(true);
        c.focus(2900000);
        c.gearIs(2937000, 5);
        c.gearIs(2938183, kGearReverse);
        c.display(2938220, 10, true);
        check(!c.flash && c.linesOff, "R from D: no lines under the picture as it goes, the display changes nothing more");
    }
    {   // no session: no picture to lose, the page ("Connect phone via USB") stays as it is
        Car c(true);
        c.session = false;
        c.focus(100);
        c.gearIs(200, kGearReverse);
        c.display(230, 10, true);
        c.poll(450);
        check(!c.linesOff, "no session: R and the park display leave the hold page's lines");
    }
    {   // our page never opened: nothing of it is touched
        Car c(true);
        c.gearIs(100, 5);
        c.gearIs(200, kGearReverse);
        c.poll(450);
        check(!c.linesOff, "our page never opened: its lines are left alone");
    }

    // Car 2026-12-17 (f10test31, plugin log 337.812 ff.): our page in front with the picture since 41.101; N, the park
    // display opens (337.960) and the picture goes (nbt_decoder 337.972); the lines were taken off at 337.971 and R
    // came at 338.326: "it still shows the CarPlay connection screen". The display closes at 356.299, our page is back
    for (int rule = 1; rule <= 2; ++rule) {
        Car c(true);
        c.linesRule = rule;
        c.gearIs(16606, 3);
        c.focus(41101);
        c.poll(42252);
        c.gearIs(337812, 1);
        c.display(337960, 10, true);
        c.pdc(338052, 1);
        c.gearIs(338326, kGearReverse);
        c.gearIs(341412, 1);
        c.gearIs(344973, 3);
        c.display(356299, 10, false);
        c.poll(357510);
        if (rule == 1)
            check(c.flash && !c.linesOff, "park display over our page, the rule before: the lines still on as the picture went, and back after the return");
        else
            check(!c.flash && c.linesOff && !c.hidden, "park display over our page: no lines under the picture as it goes, none when it is back");
    }
    // the same day, 942.631 ff.: the side view opens over our page; the picture went only at 943.223 (page-left check,
    // then nbt_decoder's 400 ms) and the cameras' picture cut out. BACK at 953.486, our page back at 953.646
    for (int fixed = 0; fixed <= 1; ++fixed) {
        Car c(true);
        c.cameras = fixed != 0;
        c.focus(900000);
        c.poll(905000);
        c.display(942631, 11, true);
        const long long at = c.hiddenAt;
        c.focus(953646);
        const bool back = !c.on && !c.hidden && c.linesOff;
        c.poll(954700);
        if (fixed)
            check(at == 942631 && back && !c.flash && c.linesOff, "side view over our page: the picture goes as it opens, no lines under it; BACK: picture back, still none");
        else
            check(at == -1, "side view over our page, code before: its opening hides nothing (the picture stayed 0.59 s)");
    }
    // car F06 (discussion 151, cycle 1): the park display opens over our page, PDCStatus 1, a second open=1 2.765 s
    // later with our page already left (holdFocused=0), the close at 6.392 s, PDCStatus 2. Before: no return saved,
    // and iDrive did not bring our page back within 6 s (cycles 1, 3, 4; cycle 2 had one open and came back)
    {
        Car c(true);
        c.focus(1000);
        c.display(10000, 10, true);
        c.pdc(10090, 1);
        c.display(12765, 10, true);
        c.display(16392, 10, false);
        const bool back = c.focused && !c.hidden;
        c.pdc(16443, 2);
        check(back, "park display opened twice (F06, discussion 151): its close brings our page back, picture shown");
    }
    // F06 build 117 (discussion 151): after that return iDrive still says the park display (curApp=10, as at the closes
    // after a second open on 2026-12-19; our return skips its close), so the next cycle's open over our page saved no
    // return and its close came with savedHold=0 (259.800, 287.207)
    for (int fixed = 0; fixed <= 1; ++fixed) {
        Car c(true);
        c.focusCounts = fixed != 0;
        c.focus(1000);
        c.display(10000, 10, true);
        c.pdc(10090, 1);
        c.display(12765, 10, true);
        c.active = 10;
        c.display(16392, 10, false);
        c.pdc(16443, 2);
        const bool first = c.focused && !c.hidden;
        c.display(30000, 10, true);
        c.pdc(30090, 1);
        c.display(35000, 10, false);
        c.pdc(35050, 2);
        const bool second = c.focused && !c.hidden;
        if (fixed)
            check(first && second, "park display again after that return, iDrive still saying app 10: its close brings our page back too");
        else
            check(first && !second, "park display again after that return, code before: no return saved, our page not back (F06 build 117)");
    }
    // from one camera to the next (harryberlin's F11, discussion 230): the rear view over our page, the side view, the rear
    // view again, its close: iDrive's page came. iDrive goes on saying the application of the page before (24 of 25 closes
    // in the F10's and other logs), so the side view saved a return of its own: none
    for (int last = 10; last <= 11; ++last) {
        Car c(true);
        c.focus(1000);
        c.display(10000, 10, true);
        c.display(15000, 11, true);
        if (last == 10) c.display(20000, 10, true);
        c.display(25000, last, false);
        check(c.focused && !c.hidden, last == 10 ? "rear view, side view, rear view: its close brings our page back"
                                                 : "rear view, side view: its close brings our page back");
    }
    {   // once it is over (our page's focus after 2 s), a new open over another iDrive page saves no return to ours
        Car c(true);
        c.focus(1000);
        c.display(10000, 10, true);
        c.focus(15000);
        c.blur(20000);
        c.display(30000, 10, true);
        c.display(35000, 10, false);
        check(!c.focused, "park display over another page after it was over: its close does not bring our page");
    }
    {   // the side view opened and left again within 2 s: over at the poll after 2 s (as the park display)
        Car c(true);
        c.focus(1000);
        c.display(5000, 11, true);
        c.focus(5800);
        const bool early = c.on && c.hidden;
        c.poll(6050);
        const bool still = c.on && c.hidden;
        c.poll(5000 + kPdcFocusMinMs);
        check(early && still && !c.on && !c.hidden, "side view left within 2 s: the picture back at the poll 2 s after it opened");
    }
    {   // harryberlin's F11 (discussion 293): night vision over our page, MENU, then the redirected NAV button. The rear camera
        // stays whatever is pressed, and a session's own request ends nothing
        Car c(true);
        c.focus(1000);
        c.display(355231, 12, true);
        c.button(357000, "session");
        const bool waits = c.on && !c.focused;
        c.button(362240, "redirec");
        check(waits && c.focused && !c.on && !c.hidden, "night vision left with MENU: the redirected NAV button brings our page");
        c.display(400000, 10, true);
        c.button(405000, "redirec");
        c.display(407000, 11, true);
        c.button(410000, "back");
        check(c.on && c.hidden && !c.focused, "rear camera, side view over it: no button brings our page");
    }
    for (int fixed = 0; fixed <= 1; ++fixed) {   // the same car on build 174 (discussion 230), its log's times
        Car c(true);
        c.focus(290000);
        c.display(299435, 11, true);
        c.active = 11;
        c.display(302316, 10, true);
        c.pdc(302396, 1);
        c.active = 14;
        c.menu(305730, fixed != 0);
        c.button(308827, "redirec");
        check(c.focused == (fixed != 0), fixed ? "rear camera left with MENU: the first NAV press brings our page (308.827)"
                                               : "the code before: that NAV press did nothing");
        Car n(true);
        n.focus(477323);
        n.display(479984, 12, true);
        n.menu(484255, fixed != 0);
        n.display(487626, 12, true);
        n.display(499770, 12, false);
        check(n.focused == !fixed, fixed ? "night vision, MENU, night vision again: its close leaves iDrive's page (499.770)"
                                         : "the code before: our page came although iDrive's was under it");
        Car r(true);
        r.focus(369000);
        r.display(370215, 10, true);
        r.button(374440, "redirec");
        check(!r.focused && r.on, "rear camera on screen, no MENU: NAV still does not go over it (374.440)");
    }
    check(rearUnderNext(false, true, false, true, false, false) && !rearUnderNext(false, true, true, true, false, false) &&
          !rearUnderNext(false, true, false, true, true, false) && !rearUnderNext(true, true, false, true, false, false) &&
          !rearUnderNext(false, false, false, true, false, true) && !rearUnderNext(false, true, false, false, false, false),
          "the side view over the rear camera over our page (449.128): iDrive is told of the rear camera first, else never");
    check(!menuLeftCamera(true, false, "MENU", 100, 100) && !menuLeftCamera(true, false, "MENU", 99, 100) &&
          !menuLeftCamera(true, false, "OPTIONS", 105, 100) && !menuLeftCamera(true, false, "", 105, 100) &&
          !menuLeftCamera(true, true, "MENU", 105, 100) && !menuLeftCamera(false, false, "MENU", 105, 100),
          "a MENU from before the camera opened, another key, our page in front or no camera: nothing ends");
    {   // the side view over one of iDrive's own pages: our picture is not up, nothing to do
        Car c(true);
        c.focus(1000);
        c.blur(2000);
        c.hide(2150);
        c.display(5000, 11, true);
        check(!c.on && c.hiddenAt == 2150, "side view over iDrive's own page: nothing changes");
    }
    {   // the lines follow the session, not the page's comings and goings
        Car c(true);
        c.session = false;
        c.focus(1000);
        const bool before = !c.linesOff;
        c.session = true;
        c.poll(1250);
        const bool during = c.linesOff;
        c.blur(3000);
        c.focus(9000);
        const bool back = c.linesOff;
        c.session = false;
        c.poll(9250);
        check(before && during && back && !c.linesOff, "the lines: there without a session, off with one from the next poll on, back when it is over");
    }

    // iDrive's popups over our page (drivePopup). Car 2026-12-22, plugin logs: {focus lost, driving.mode's changes, focus
    // back}; the Checker looks 150 ms after the loss, then every 100 ms
    {
        static const struct { const char* what; long long lost, mode[2], back; bool stays; } p[] = {
            {"mode 53 ms before the focus went (2803.677)", 2803677, {2803624, 0}, 2811685, true},
            {"mode 32 ms after it (2966.999)", 2966999, {2967031, 0}, 2975020, true},
            {"two changes in one popup, 12.2 s (816.772)", 816772, {816769, 820929}, 828934, true},
            {"Check Control, no change near it (1007.912)", 1007912, {17455, 0}, 1011536, false},
            {"Check Control, a change 8 min before (1368.638)", 1368638, {874289, 0}, 1371137, false},
        };
        for (unsigned i = 0; i < sizeof(p) / sizeof(p[0]); ++i) {
            bool shown = true;
            for (long long t = p[i].lost + 150; t < p[i].back && shown; t += 100)
                shown = drivePopup(true, p[i].lost, p[i].mode[1] && t >= p[i].mode[1] ? p[i].mode[1] : p[i].mode[0], t);
            check(shown == p[i].stays, p[i].what);
        }
        check(!drivePopup(false, 854703, 854694, 859900), "\"Configure Sport\" opened from the popup (859.806): our page gone, the picture goes");
        check(!drivePopup(true, 854703, 854694, 854694 + kModePopupMs), "the focus not back after 9.5 s: the picture goes");
    }
    printf("%d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
