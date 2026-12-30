// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu. GNU GPL version 3 with the additional permission in NOTICE.md (GPLv3 parts).
// Host test of the cluster's overlay menu and the audio source (harryberlin, discussion 319: with the radio on, a long
// push of the steering wheel's roller opened the menu, and every turn in it changed the station too, as iDrive gets the
// roller itself). nbt_knob.cpp runs here as it is, against a stub MOST client and a clock the test moves: the long push
// goes in as the wheel's own messages do.
//   g++ -std=gnu++11 -Wall -Isrc/android_auto/knob -Isrc/android_auto/knob/ref src/android_auto/knob/test_overlay_menu_source_host.cpp -o /tmp/toms && /tmp/toms
// Another version of nbt_knob.cpp: -DKNOB_SRC='"/path/to/nbt_knob.cpp"'
#include <dirent.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <string>
#include <vector>

#define MOST_CLIENT_HPP   // the car's client is not compiled here: the stub below
#include "most/ids.hpp"
#include "most/msg.hpp"
#include "most/router.hpp"
#include "dsi_client.cpp"   // only linked: main() does not run here, so nothing is opened

namespace host {
long long g_ms = 100000;
bool g_session = true;
int g_sent = 0;                      // messages to the cluster's lists (FBlock CA)
int fakeClock(clockid_t, struct timespec* t) { t->tv_sec = g_ms / 1000; t->tv_nsec = (g_ms % 1000) * 1000000L; return 0; }
int fakeUsleep(unsigned) { return 0; }
// of the car's files only the session's state is there; what is written goes nowhere
FILE* fakeFopen(const char* p, const char* m) {
    if (m[0] == 'w' || m[0] == 'a') return ::fopen("/dev/null", "w");
    if (strcmp(p, "/fs/ram3/nbt-aa-state") != 0) return 0;
    FILE* f = tmpfile();
    if (f) { fputs(g_session ? "state=running\nkind=androidauto\n" : "state=idle\n", f); rewind(f); }
    return f;
}
int fakeRename(const char*, const char*) { return 0; }
}  // namespace host

namespace nbt {
namespace most {
enum LinkState { kDetached, kRegistering, kRefused, kCommNotOk, kUp };
inline const char* linkStateName(LinkState) { return "up"; }
typedef void (*LinkCb)(LinkState s, void* user);
typedef void (*TapCb)(const View& m, MsgClass c, void* user);
typedef void (*InfoTapCb)(uint32_t id, const uint8_t* p, uint32_t len, void* user);
class Client {
public:
    bool addRoute(uint8_t, int, int, int, Handler, void*) { return true; }
    bool addDevCtrl(uint16_t) { return true; }
    bool addLinkListener(LinkCb, void*) { return true; }
    bool setTap(TapCb, void*) { return true; }
    bool setInfoTap(InfoTapCb, void*) { return true; }
    void setRawLog(bool) {}
    bool start(const char*) { return true; }
    void logHealth() {}
    LinkState state() const { return kUp; }
    unsigned deviceId() const { return 0x0162; }
    bool send(const Msg& m) { if (m.fblock == 0xCA && m.fkt != 0x001) ++host::g_sent; return true; }
};
}  // namespace most
}  // namespace nbt
#include "car/ccs_input.cpp"

#ifndef KNOB_SRC
#define KNOB_SRC "nbt_knob.cpp"
#endif
#define clock_gettime(c, t) host::fakeClock(c, t)
#define usleep(us) host::fakeUsleep(us)
#define fopen(p, m) host::fakeFopen(p, m)
#define rename(a, b) host::fakeRename(a, b)
#define main knob_main
#include KNOB_SRC
#undef main
#undef clock_gettime
#undef usleep
#undef fopen
#undef rename
#undef printf

static int g_bad = 0;
static void check(bool ok, const char* what) {
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++g_bad;
}

static nbt::most::Client g_most;
static void loop(int ms) { host::g_ms += ms; wheelLongIfNeeded(); kl::step(g_most); }
static void longPush() { wheelValue(0xC31, 1); loop(800); wheelValue(0xC31, 0); loop(100); }
static bool menu() { return kl::g_cur.kind == kl::kMenu; }
static void reset(int source, bool session) {
    host::g_session = session;
    g_lastSource = source;
    loop(200);
    if (kl::g_cur.kind != kl::kNone) kl::close(g_most, "test");
    host::g_sent = 0;
}

// the car's table of sound connections (100E C03), as its messages come: id, state
static void table(const char* hex) {
    uint8_t d[64] = { 0, 0 };
    unsigned n = 2, v;
    for (int used; sscanf(hex, "%x%n", &v, &used) == 1; hex += used) d[n++] = (uint8_t)v;
    nbt::most::View m = nbt::most::View();
    m.fkt = 0xC03; m.data = d; m.len = n;
    onSource(m, 0);
}
static void wait(int ms) { for (; ms > 0; ms -= 100) { loop(100); callIfNeeded(); } }

int main() {
    const int ours = (int)g_auxSource, radio = 0x01;   // as in the cars' C03 tables

    reset(ours, true);
    longPush();
    check(menu() && host::g_sent > 0, "our source: a long push opens the overlay menu");
    const unsigned was = kl::g_cur.focus;
    wheelValue(0xC30, 0x7e);
    loop(100);
    check(menu() && kl::g_cur.focus == was + 1, "our source: a turn moves in it");
    longPush();
    check(!menu(), "our source: a second long push closes it");

    reset(radio, true);
    longPush();
    check(!menu() && host::g_sent == 0, "the radio plays: a long push opens nothing, the cluster gets nothing of ours");

    reset(ours, true);
    longPush();
    g_lastSource = radio;
    loop(100);
    check(!menu(), "the radio chosen while the menu is open: it closes");
    host::g_sent = 0;
    loop(100);
    check(host::g_sent == 0, "... once, and nothing more is sent");

    reset(-1, true);
    longPush();
    check(menu(), "the source not known yet: opens, as the roller's other keys work then");

    g_wheelAuxOnly = false;
    reset(radio, true);
    longPush();
    check(menu(), "NBT_WHEEL_AUX_ONLY=0: opens with any source, as before");
    g_wheelAuxOnly = true;

    reset(ours, false);
    longPush();
    check(!menu(), "no session: opens nothing");

    // a quick turn comes as one message with its steps (samcastello-png's F11, discussion 480: 7d, 81..83 in knob.log)
    reset(ours, true);
    longPush();
    const unsigned top = kl::g_cur.focus;
    wheelValue(0xC30, 0x7c);
    loop(100);
    check(menu() && kl::g_cur.focus == top + 3, "7c: three steps down");
    wheelValue(0xC30, 0x81);
    loop(100);
    check(menu() && kl::g_cur.focus == top + 1, "81: two steps up");
    wheelValue(0xC30, 0xff);
    loop(100);
    check(menu() && kl::g_cur.focus == top + 1, "ff (the status after start): no step");

    // the same car's tables: 014, 08d, 013 and 120 are in it from the start and stay
    table("00 14 00 00 8d 01 00 13 00 01 20 01 00 f3 00");
    check(!g_callActive, "that car's table without a call: none");
    table("00 14 00 00 8d 01 00 13 00 01 20 01 00 f3 01 01 c1 00 00 90 00");
    wait(5000);
    check(g_callActive, "090 in it: a call");
    table("00 14 00 00 8d 01 00 13 00 01 20 01 00 f3 01 01 c1 00");
    wait(5000);
    check(g_callActive, "090 gone, 1c1 still there: not over yet");
    table("00 14 00 00 8d 01 00 13 00 01 20 01 00 f3 00 01 c1 00");
    wait(5000);
    check(g_callActive, "... nor with our source at 00 (a call does not mute it in every car)");
    table("00 14 00 00 8d 01 00 13 00 01 20 01 00 f3 00");
    wait(1000);
    check(g_callActive, "only what was there before it: over once that stays for 2 s");
    wait(1500);
    check(!g_callActive, "... and then it is over, the roller ours again");

    printf(g_bad ? "%d FAILED\n" : "all passed\n", g_bad);
    return g_bad ? 1 : 0;
}
