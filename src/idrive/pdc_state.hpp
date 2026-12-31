// The parking assistant over CarPlay / Android Auto: when its display is coming, when it is over, and the hold page's
// lines meanwhile (aa_entry_plugin.cpp; host test test_pdc_state_host.cpp).
//
// Car 2026-12-13 (F10, 6WB, two reverses in one drive, plugin log):
// - first reverse: iDrive opened the park display (activateMacroApplication(app=10, open=1)) 0.37 s BEFORE CDS
//   driving.gear said R (it said N first), and the CarPlay picture went only with the gear ("hidden at once
//   (reverse)"), so it was still drawn while the camera's picture started; that once the car showed "park systems
//   unavailable" (the cause is not proven: the system log no longer covered it). The other two reverses came with the
//   gear first and the display 30 ms later, without a warning. Now the display's opening hides the picture at once.
// - second reverse: R, N, P; neither PDCStatus 2 nor the display's close (open=0) came, so "on" never ended. The
//   hidden flag stayed: CarPlay sent no pictures, nbt_knob dropped every key as "page not on screen", and the
//   full-screen hold page kept MENU from iDrive until the engine went off. Now our page getting the focus ends it when
//   it has been on for a while: iDrive is showing our page, so its park display is not.
#ifndef PDC_STATE_HPP
#define PDC_STATE_HPP

#include <string.h>
#include "oe_probe.hpp"

enum {
    kGearReverse = 2,        // CDS driving.gear '{"gear":2}' (car 2026-12-13: 1 N, 2 R, 3 P, 5 and up D)
    kPdcFocusMinMs = 2000    // our focus this soon after "on" does not end it (the display may still be coming up)
};

// the first number in a CDS value ('{"gear":2}', '{"PDCStatus":1}'), -1 if there is none
inline int carNumber(const char* text)
{
    if (!text)
        return -1;
    while (*text && (*text < '0' || *text > '9'))
        ++text;
    if (!*text)
        return -1;
    int n = 0;
    while (*text >= '0' && *text <= '9' && n < 100000)
        n = n * 10 + (*text++ - '0');
    return n;
}

// iDrive opening one of its camera displays: the picture has to go now, before the camera's picture starts. The park
// display always counts; the side view and night vision (the other two macro applications) when they open over our
// page. Car 2026-12-17: the side view opened over CarPlay at 942.631 and the picture stayed until 943.223 (the
// page-left check after 150 ms, then nbt_decoder's 400 ms), the cameras' picture cut out. (The applications are 10,
// 11, 12 on newer NBT builds and 12 to 14 on older ones such as B13322A: read from HmiMain3D, oe_probe.hpp.)
inline bool cameraDisplayOpening(int macroApp, bool open, const int apps[3], bool overOurPage)
{
    return open && (macroApp == apps[0] || (overOurPage && oeIsMacroApp(macroApp, apps)));
}

// iDrive opening its park display again, or another camera display, while it still counts as on: the return to our page
// saved by the first open stays. Car F06 (discussion 151, three of four cycles): a second open=1 2.6 to 2.9 s after the
// first, with holdFocused=0 (the first had taken the focus), saved no return, and at the close iDrive did not bring our
// page back within 6 s. From pawel20let-jpg's F06-001 patch; the other displays since discussion 230 (F11).
inline bool preserveParkReturn(bool pdcOn, bool savedHold)
{
    return pdcOn && savedHold;
}

// The parking display closes: back to our page? saved: our page was under it, or a phone connected meanwhile and "Bring
// session to front" asked for the screen (car 2026-12-22: the picture was ready at 58.965, 0.7 s after the display opened,
// the request was dropped and CarPlay was opened by hand 25 s later). Then only while the session runs, and not when the
// driver chose another page with a key.
enum { kParkOurs = 1, kParkAsked = 2 };
inline bool parkCloseToOurs(int saved, bool running, bool driverKey)
{
    return saved == kParkOurs || (saved == kParkAsked && running && !driverKey);
}

// whether a camera display's open=1 decides the return to our page: when iDrive's active application is none of them,
// or our page is in front (then no camera display is, whatever that application says). After our straight return,
// which skips iDrive's own close, it can still say the park display: car F06 build 117 (discussion 151), 3 of 5 cycles
// came back, the two closes with savedHold=0 (259.800, 287.207) each in the cycle after a return (250.819, 275.563);
// after a second open the close had come with curApp=10 (cycles 1, 3, 4 of 2026-12-19).
inline bool parkOpenCounts(bool inMacro, bool ourPageFocused)
{
    return !inMacro || ourPageFocused;
}

// after the parking display's off: iDrive shows our page but leaves it without the focus, so the picture does not come. 2012
// software (MrMobbss's F10, NBT_A12201I, issue 348): visible 0.04 s before the off and no focus for 54 s, until a show request;
// with one after 0.5 s it was there 0.16 s later. On the 2014 F10 the two come 2 to 4 ms apart.
// Or iDrive shows its own menu and our page not at all (the same F10 on 210; NBT_D12505I, discussion 479). With a camera that may be
// the camera still up in R. onlyDisplay: the car has none and the driver pressed no key of iDrive's while the display was up. Then
// at once, as in that F10 (3 of 3, the picture back after 0.2 to 0.3 s).
inline bool parkReturnWithoutFocus(bool ourPageVisible, bool ourPageFocused, long long msSinceOff, bool onlyDisplay)
{
    return !ourPageFocused && (onlyDisplay || (ourPageVisible && msSinceOff >= 500));
}

// a button asks for our page (nbt_knob's show request: a redirected MEDIA / TEL / NAV, a long BACK) while the side view or
// night vision counts as on: over. Neither says so when the driver leaves it with MENU, and every press was dropped until our
// page came up another way (harryberlin's F11, discussion 293: 355.231 to 374.913). Never the rear camera's display.
inline bool buttonEndsCamera(bool pdcOn, bool sideOnly, const char* why)
{
    return pdcOn && sideOnly && (!strncmp(why, "redirec", 7) || !strncmp(why, "back", 4));   // why: 7 characters are read
}

// MENU while a camera display counts as on and our page is not in front: the driver left it for iDrive's menu, the rear
// camera too. Car F11 (discussion 230, build 174): MENU at 305.730, BMW's video closed at 305.792, but PDCStatus stayed 1
// until 316.949 and three NAV presses did nothing (308.827, 313.442, 315.421); and after MENU at 484.255 and 508.152 the
// close of the next camera brought our page although iDrive's menu had been under it. So the camera is over and so is the
// way back. key: what nbt_knob wrote; pressedAt, openedAt: seconds (a MENU from before the display opened, or in the
// same second, does not count).
inline bool menuLeftCamera(bool pdcOn, bool ourPageFocused, const char* key, long pressedAt, long openedAt)
{
    return pdcOn && !ourPageFocused && !strncmp(key, "MENU", 4) && pressedAt > openedAt;
}

// the side view or night vision opens while the rear camera, itself opened over our page, is in front: iDrive still says the
// application of our page then (the rear camera's is not set over it), so it is told the rear camera's first. Car F11
// (discussion 230, build 174): side view at 449.128 with curApp=14, the rear camera's video closed at 449.193 and the next one
// came only at 461.762, after the car had opened it again; with a camera's application active it took 0.6 and 1.0 s (495.023,
// 512.300). Seen once: the cause is likely, not proven.
inline bool rearUnderNext(bool isPark, bool pdcOn, bool sideOnly, bool savedHold, bool inMacro, bool ourPageFocused)
{
    return !isPark && pdcOn && !sideOnly && savedHold && !inMacro && !ourPageFocused;
}

// our page got the focus while the parking assistant counts as on: over when it has been on for kPdcFocusMinMs, in R
// too. Car 2026-12-18 (f10test33): BACK in R brought our page back at 210.410 and the car stayed in R until 267.181;
// with R keeping it on, that was 56.8 s of the hold page without the picture, every key dropped. BMW's camera stream
// ends within a second of BACK (car 2026-12-16, system log 00:06:46), and our picture coming back while it closes is
// the usual return (car 2026-12-17, f10test31: window 1024 shown before the capture thread stopped).
inline bool pdcOverOnOurFocus(bool pdcOn, long long msSinceOn)
{
    return pdcOn && msSinceOn >= kPdcFocusMinMs;
}

// the same while our page keeps the focus (TargetPoll, every 250 ms): a focus that came within kPdcFocusMinMs. Our page
// in front: the park display is not.
inline bool pdcOverInFront(bool pdcOn, bool ourPageFocused, long long msSinceOn)
{
    return ourPageFocused && pdcOverOnOurFocus(pdcOn, msSinceOn);
}

// The hold page's lines (user 2026-12-17: "Device connected" flashed at R and at every return from the park display
// and the side view). nbt_decoder takes the picture off at R and as a camera display opens (docs/DECODER.md); what
// shows until iDrive has drawn its own display is the hold page as iDrive last drew it, and it draws about 10 frames
// a second (system log, "#hmi = 10"). Taking the lines off at those events came too late twice. Car 2026-12-17,
// f10test31: the park display opened at 337.960 (CDS said N; R came 0.37 s later), the picture went at 337.972, the
// lines were taken off at 337.971: the page under the picture still had them. No event comes early enough, so with a
// session they are off from the page's first frame on (not before it was opened once). No session: as they are.
// While the session still waits for its first picture (pictureUp: its stage is "ready") they stay: without them nothing on
// the page said how to get to the settings while wireless waited for the iPhone (car 2026-12-17).
inline bool holdLinesOff(bool session, bool pageOpened, bool pictureUp)
{
    return session && pageOpened && pictureUp;
}

// iDrive's drive-mode popup (Comfort / Sport / Eco Pro) over our page: the picture stays (owner 2026-12-22). The popup
// takes the focus and our page stays visible under it, so the picture gave way to an empty page with the popup on it
// for 7.5 s and more, 8 times in the logs of 2026-12-22. CDS driving.mode changes 53 ms before to 32 ms after the focus goes,
// and the focus is back 8.0 s after the last change. Every other popup (Check Control) is shown as before.
enum { kModeNearMs = 1000, kModePopupMs = 9500 };
inline bool drivePopup(bool pageVisible, long long focusLostMs, long long modeMs, long long now)
{
    return pageVisible && modeMs >= focusLostMs - kModeNearMs && now - modeMs < kModePopupMs;
}

#endif
