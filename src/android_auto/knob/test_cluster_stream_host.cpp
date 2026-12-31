// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu. GNU GPL version 3 with the additional permission in NOTICE.md (GPLv3 parts).
// Host test of nbt_cluster.cpp as a whole: the program runs here against a stub MOST client, a clock that only its main
// loop's 100 ms sleep moves and a folder that stands for /fs and /var, through a script of nav.state contents (every
// manoeuvre type far and near, roundabouts with their exits, lanes, streets, units, the speed sign, no guidance, a
// stale file, the iDrive navigation taking over). Every message it sends is written out in order.
//   g++ -std=gnu++11 -Wall -Isrc/android_auto/knob -Isrc/android_auto/knob/ref src/android_auto/knob/test_cluster_stream_host.cpp -o /tmp/tcst -lm && /tmp/tcst
// Without arguments: every setup runs (in a child each) and its stream is checked for what must hold with and without
// the navigation's shape files; those are BMW's and not in the repository: taken from $NBT_ARROWS or local/arrows (a
// navigation bin folder: gvStyleDB/...) when there.
// To compare two versions of nbt_cluster.cpp (a refactoring must leave a setup's stream as it is):
//   /tmp/tcst SETUP SHAPES_DIR|- OUT_FILE     one setup's stream; SETUP: see kSetups
// and the same from a build with -DCLUSTER_SRC='"/path/to/the/other/nbt_cluster.cpp"', then diff the two files.
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

#define MOST_CLIENT_HPP   // the car's client is not compiled here: the stub below
#include "most/ids.hpp"
#include "most/msg.hpp"

namespace host {
// kind: a car of the discussions that nbt_cluster has to find out by itself
enum Kind { kUsual,
            kSilent,     // a plain 6WA that answers nothing until its third question (287)
            kRefuses,    // the colour layout's kind: no list, refuses area 0x15 and a plain 6WA's fields (102, 287)
            kIs6wb,      // answers as a 6WB, and the iDrive navigation builds a 6WA's areas (156, 42)
            kMoves,      // a 6WA with a HUD: switched on, the guidance moved to the cluster (M view), the HUD switched off (268)
            kNavSays,    // a 6WA without a HUD whose navigation (not the cluster) names the HUD's size
            kFound,      // a plain 6WA found by its answers, its list as a car's with a HUD (C01-C0A)
            kOnHud,      // a 6WA with its guidance on the HUD from the start: only the state word tells, when asked (mecombat, 268)
            kInCluster,  // ... with the HUD on and the guidance in the cluster (the F82's M view)
            kHudOff,     // ... with the HUD off
            kOldSize,    // ... on the HUD, but the last size it named was the cluster's
            kSizeOnly,   // ... on the HUD, to the cluster and back: only the size says so, the word is not sent and stays
                         // the old one when asked for (mecombat's F33, 268)
            kSizeStays,  // ... the same, left in the cluster
            kSizeAsked,  // ... the same, but the word is the new one when asked for
            kNoHud,      // ... as one without (C03-C0A): never asked where the guidance shows
            kWide,       // the colour layout's list (C00-C07), but area 0x15 refused every time (tofandao-stack, 102)
            kElsewhere,  // the colour layout's kind at 0102; 0101 has no such block (T3GGS' F26, GeorJon4's F25, 287)
            kRouted,     // ... and what goes to 0101 on transmission type 4 reaches it all the same (T3GGS)
            kType4,      // a 6WB's answers, coded for a 6WA; draws on transmission type 4 only (41 on 0), its state word FFFF,
                         // and area 0x17 refused on type 0 (383, 336, 428)
            kType4Quiet, // ... and that never sends the word
            kMoody };    // a plain 6WA by its list (C03-C0A) that refuses its fields all the same (denisvmedia, PR 304)
struct Setup { const char* name; const char* args[4]; const char* files[4]; bool hud, f15; int later; Kind kind; };
// files: "name=content" in the package folder. hud: a HUD terminal 82/02 answers; f15: area 0x15 answers 286 x 150;
// later: ... after that many refusals with an ErrorAck (9)
const Setup kSetups[] = {
    { "6wb", { "--6wb", 0 }, { 0 }, false, false, 0 },
    { "6wb-hud", { "--6wb", 0 }, { "hud.on=", 0 }, true, false, 0 },
    { "6wb-hud-auto", { "--6wb", 0 }, { "hud.on=0101 02 1 auto\n", 0 }, true, false, 0 },
    { "6wb-hud-found", { "--6wb", 0 }, { 0 }, true, false, 0 },            // no hud.on: the HUD found by its answer
    { "6wa", { "--6wa", 0 }, { 0 }, false, false, 0 },
    { "6wa-f15", { "--6wa", "--f15-hud", 0 }, { 0 }, false, true, 0 },
    { "6wa-f15-found", { "--6wa", 0 }, { 0 }, false, true, 0 },            // no --f15-hud: the layout found by its answer
    { "6wa-f15-later", { "--6wa", 0 }, { 0 }, false, true, 9 },         // refused at first, found during a route
    { "6wa-f15-never", { "--6wa", 0 }, { 0 }, false, true, 1000000 },   // refused every time: the plain layout stays
    { "6wa-hud05", { "--6wa", 0 }, { "hud-6wa-05=", 0 }, false, false, 0 },
    { "6wa-silent", { "--seconds", "99999", 0 }, { 0 }, false, false, 0, kSilent },
    { "6wa-refuses", { "--seconds", "99999", 0 }, { 0 }, false, false, 0, kRefuses },
    { "6wb-found", { "--seconds", "99999", 0 }, { 0 }, false, false, 0, kIs6wb },   // stays a 6WB
    { "6wb-forced6wa", { "--6wa", 0 }, { 0 }, false, false, 0, kIs6wb },
    { "6wb-forced6wa-hud", { "--6wa", 0 }, { 0 }, false, false, 0, kIs6wb },   // ... with its HUD on
    { "6wb-forced-later", { "--6wa", 0 }, { 0 }, false, false, 4, kIs6wb },   // 0x17 refused at first (383)
    { "6wa-found", { "--seconds", "99999", 0 }, { 0 }, false, false, 0, kFound },
    { "6wa-onhud", { "--seconds", "99999", 0 }, { 0 }, false, false, 0, kOnHud },
    { "6wa-incluster", { "--seconds", "99999", 0 }, { 0 }, false, false, 0, kInCluster },
    { "6wa-hudoff", { "--seconds", "99999", 0 }, { 0 }, false, false, 0, kHudOff },
    { "6wa-oldsize", { "--seconds", "99999", 0 }, { 0 }, false, false, 0, kOldSize },
    { "6wa-sizeonly", { "--seconds", "99999", 0 }, { 0 }, false, false, 0, kSizeOnly },
    { "6wa-sizestays", { "--seconds", "99999", 0 }, { 0 }, false, false, 0, kSizeStays },
    { "6wa-sizeasked", { "--seconds", "99999", 0 }, { 0 }, false, false, 0, kSizeAsked },
    { "6wa-nohud", { "--seconds", "99999", 0 }, { 0 }, false, false, 0, kNoHud },
    { "6wa-wide", { "--seconds", "99999", 0 }, { 0 }, false, true, 1000000, kWide },
    { "6wa-wide-forced", { "--6wa", 0 }, { 0 }, false, true, 1000000, kWide },
    { "6wa-wide-off", { "--seconds", "99999", 0 }, { "cluster-f15-hud-off=", 0 }, false, true, 1000000, kWide },
    { "6wa-wide-forced-off", { "--6wa", 0 }, { "cluster-f15-hud-off=", 0 }, false, true, 1000000, kWide },
    { "6wa-f15-off", { "--6wa", 0 }, { "cluster-f15-hud-off=", 0 }, false, true, 0 },
    { "6wa-refuses-off", { "--seconds", "99999", 0 }, { "cluster-f15-hud-off=", 0 }, false, false, 0, kRefuses },
    { "at0102", { "--seconds", "99999", 0 }, { 0 }, false, true, 0, kElsewhere },
    { "at0102-routed", { "--seconds", "99999", 0 }, { 0 }, false, true, 0, kRouted },
    { "at0102-6wa", { "--6wa", 0 }, { 0 }, false, true, 0, kElsewhere },
    { "at0102-f15", { "--6wa", "--f15-hud", 0 }, { 0 }, false, true, 0, kElsewhere },
    { "at0102-6wb", { "--6wb", 0 }, { 0 }, false, false, 0, kElsewhere },
    { "type4", { "--seconds", "99999", 0 }, { 0 }, false, false, 0, kType4 },
    { "type4-forced", { "--6wa", 0 }, { 0 }, false, false, 0, kType4 },
    { "type4-quiet", { "--seconds", "99999", 0 }, { 0 }, false, false, 0, kType4Quiet },
    { "type4-quiet-forced", { "--6wa", 0 }, { 0 }, false, false, 0, kType4Quiet },
    { "6wa-moody", { "--seconds", "99999", 0 }, { 0 }, false, false, 0, kMoody },
    { "6wa-moves", { "--6wa", 0 }, { 0 }, false, false, 0, kMoves },
    { "6wa-navsays", { "--seconds", "99999", 0 }, { 0 }, false, false, 0, kNavSays },
};
// by their names alone: the speed sign that keeps its colours, and the same script without its file
const Setup kKeep[] = {
    { "keep", { "--6wa", 0 }, { 0 }, false, false, 0 },
    { "keep-off", { "--6wa", 0 }, { "cluster-sign-old=", 0 }, false, false, 0 },
    { "keep-dark", { "--6wa", 0 }, { 0 }, false, false, 0 },
    { "keep-dark-off", { "--6wa", 0 }, { "cluster-sign-old=", 0 }, false, false, 0 },
};
const size_t kSetupCount = sizeof(kSetups) / sizeof(kSetups[0]);
const Setup* g_setup = 0;
std::string g_root;                 // stands for "/"
FILE* g_out = 0;                    // the stream
long long g_ms = 1000000;           // the clock
long g_iter = 0;                    // the main loop's sleeps so far
int g_asked15 = 0;                  // the questions for area 0x15 so far
int g_asked17 = 0;                  // ... and for area 0x17
std::map<std::string, long> g_mtime;   // files the script wrote: when, in the clock's seconds
long nowS() { return (long)(1700000000 + g_ms / 1000); }

std::string real(const char* p) {
    return !strncmp(p, "/fs/", 4) || !strncmp(p, "/var/", 5) ? g_root + p : std::string(p);
}
void mkdirs(const std::string& path) {
    for (size_t i = 1; i < path.size(); ++i)
        if (path[i] == '/') mkdir(path.substr(0, i).c_str(), 0755);
}
void put(const std::string& path, const std::string& content) {
    const std::string r = real(path.c_str());
    mkdirs(r);
    FILE* f = ::fopen(r.c_str(), "w");
    if (!f) { fprintf(stderr, "cannot write %s\n", r.c_str()); exit(2); }
    fwrite(content.data(), 1, content.size(), f);
    fclose(f);
    g_mtime[path] = nowS();
}
void drop(const std::string& path) { unlink(real(path.c_str()).c_str()); g_mtime.erase(path); }

// ---- the script: what the files hold from which loop iteration on ----------------------------------------------------
const char* const kPkg = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/";
const char* const kNavFile = "/fs/ram3/nbt-aa-native/nav.state";
const char* const kSpeedFile = "/fs/ram3/nbt-aa-speedlimit";
struct Step { long at; std::string label, nav, speed, speedWord, head, park; bool keepNav, foreign, lights, stale; };
std::vector<Step> g_script;
size_t g_next = 0;
long g_end = 0;
void (*g_inject)(long iter) = 0;    // what a Kind's car sends by itself, by the loop's iteration
int g_askedIds = 0;                 // the questions for FktIDs so far
void (*g_foreign)() = 0;            // injects results the program did not ask for (set after the stub exists)

void runScript() {
    while (g_next < g_script.size() && g_script[g_next].at <= g_iter) {
        const Step& s = g_script[g_next++];
        fprintf(g_out, "# %s\n", s.label.c_str());
        if (s.nav == "-") drop(kNavFile);
        else if (!s.keepNav) put(kNavFile, s.nav);
        if (s.speedWord == "-") drop(std::string(kPkg) + "decoder.speedlimit");
        else if (!s.speedWord.empty()) put(std::string(kPkg) + "decoder.speedlimit", s.speedWord);
        if (s.speed == "-") drop(kSpeedFile);
        else if (!s.speed.empty()) put(kSpeedFile, s.speed);
        if (s.lights) put("/fs/ram3/nbt-aa-headlights", "on\n");
        if (!s.head.empty()) put("/fs/ram3/nbt-aa-headlights", s.head);
        if (!s.park.empty()) put("/fs/ram3/nbt-aa-parkinglights", s.park);
        if (s.stale) g_mtime[kNavFile] = -1;   // an hour old from here on
        if (s.foreign && g_foreign) g_foreign();
    }
    if (g_inject) g_inject(g_iter);
    // a guiding phone rewrites nav.state about every second, and the sign's reader its file
    if (g_iter % 10 == 0) {
        if (g_mtime.count(kNavFile) && g_mtime[kNavFile] >= 0) g_mtime[kNavFile] = nowS();
        if (g_mtime.count(kSpeedFile)) g_mtime[kSpeedFile] = nowS();
    }
    if (g_iter >= g_end) raise(SIGTERM);
}
std::string nav(int type, long long dist, const char* extra = "", int unit = 1, const char* road = "Hauptstrasse") {
    char b[600];
    char d[32] = "";
    if (dist >= 0) snprintf(d, sizeof(d), "dist_m=%lld\ndist_text=%lld\n", dist, unit == 3 ? dist / 1000 : dist);
    snprintf(b, sizeof(b), "status=1\ntype=%d\n%sunit=%d\nroad=%s\ntype2=7\nroad2=Nebenweg\n%s", type, d, unit, road, extra);
    return b;
}
void step(long len, const std::string& label, const std::string& navText, const char* speed = "", const char* word = "") {
    Step s; s.at = g_end; s.label = label; s.nav = navText; s.speed = speed; s.speedWord = word;
    s.keepNav = s.foreign = s.lights = s.stale = false;
    g_script.push_back(s);
    g_end += len;
}
void buildScript(bool brief) {
    static const long long kDist[] = { 1500, 500, 200, 40 };   // far, PREPARE, MAIN, NOW
    static const char* const kRoads[] = { "Hauptstrasse", "A 66 Frankfurt", "B 40 Fulda", "Road 45 / P\xc3\xa4rnu mnt",
                                          "Calea V\xc4\x83" "c\xc4\x83" "re\xc8\x99" "ti", "Str. A \xe2\x80\xa2 Str. B",
                                          "", "Avenue de la R\xc3\xa9publique Prolong\xc3\xa9" "e Nord" };
    static const char* const kLanes[] = { "", "lanes=1o,1h,1h\n", "lanes=8h,1o,1o\n", "lanes=4h,1o\n",
                                          "lanes=1o,1o,1o,1h,1o,1o,1o\n", "lanes=1o,2o,1o,1h,1h,3o,1o,1o,5o\n" };
    char label[160], extra[200];
    int k = 0;
    step(12, "nothing yet", "-");
    for (int type = -1; type <= 50; ++type) {
        if (brief && type > 12 && type != 34 && type != 39 && type != 42) continue;
        for (int di = 0; di < 4; ++di, ++k) {
            const bool ring = type == 32 || type == 33 || type == 34 || type == 35 || (type >= 43 && type <= 46);
            snprintf(extra, sizeof(extra), "%s%s", kLanes[di == 2 ? k % 6 : 0], ring ? "exitno=2\n" : "");
            snprintf(label, sizeof(label), "type %d, %lld m", type, kDist[di]);
            step(8, label, nav(type, kDist[di], extra, 1, kRoads[k % 8]));
        }
    }
    // roundabouts: both directions, each exit by its angle, the other exits named, far and near
    for (int cw = 0; cw < 2 && !brief; ++cw)
        for (int exitNo = 1; exitNo <= 8; ++exitNo)
            for (int di = 1; di < 4; ++di) {
                const int angle = (exitNo * 45) % 360;
                snprintf(extra, sizeof(extra), "angle=%d\nhas_angle=1\nexits=90,180,270\nexitno=%d\n", angle, exitNo);
                snprintf(label, sizeof(label), "ring %s, exit %d at %d, %lld m", cw ? "clockwise" : "counter-clockwise", exitNo,
                         angle, kDist[di]);
                step(8, label, nav(cw ? 32 : 34, kDist[di], extra));
            }
    // a roundabout as Waze's picture has it: the way out, no number
    for (int angle = 90; angle <= 270; angle += 90)
        for (int di = brief ? 2 : 1; di < (brief ? 3 : 4); ++di) {   // the short run: near only
            snprintf(extra, sizeof(extra), "angle=%d\nhas_angle=1\n", angle);
            snprintf(label, sizeof(label), "ring's picture, out at %d, %lld m", angle, kDist[di]);
            step(8, label, nav(34, kDist[di], extra));
        }
    // units and a missing distance
    step(8, "km", nav(7, 5400, "", 3));
    step(8, "miles before feet", "status=1\ntype=8\ndist_m=3200\ndist_text=2,0\nunit=5\nroad=Main St\n");
    step(8, "feet", "status=1\ntype=8\ndist_m=150\ndist_text=500\nunit=6\nroad=Main St\n");
    step(8, "miles after feet", "status=1\ntype=8\ndist_m=3200\ndist_text=2.0\nunit=5\nroad=Main St\n");
    step(8, "yards", "status=1\ntype=7\ndist_m=90\ndist_text=100\nunit=7\nroad=High St\n");
    step(8, "no distance", nav(7, -1));
    // the phone map's speed sign and alert: only the Waze reader's (src=screen), by decoder.speedlimit's word
    step(8, "sign 50, word both", nav(8, 250, "src=screen\nlanes=1o,1h\n"), "limit=50\nalert=0\n", "both\n");
    step(8, "sign 50 and alert", nav(8, 240, "src=screen\nlanes=1o,1h\n"), "limit=50\nalert=1\n");
    step(8, "sign 120, far", nav(7, 900, "src=screen\n"), "limit=120\nalert=0\n");
    step(8, "alert alone", nav(7, 800, "src=screen\n"), "limit=0\nalert=1\n");
    step(8, "sign 30, word cluster", nav(34, 150, "src=screen\nexitno=3\n"), "limit=30\nalert=0\n", "cluster\n");
    step(8, "sign 30, word hud", nav(34, 140, "src=screen\nexitno=3\n"), "limit=30\nalert=1\n", "hud\n");
    step(8, "sign at the destination", nav(39, 300, "src=screen\nlanes=1h,1o\n"), "limit=70\nalert=0\n", "both\n");
    step(8, "the phone's own guidance: no sign", nav(8, 250), "limit=50\nalert=1\n");
    step(8, "word gone", nav(8, 240, "src=screen\n"), "limit=50\nalert=1\n", "-");
    // a destination reached (BMW's view for kArrivedMs), then the next manoeuvre
    step(8, "destination, 200 m", nav(39, 200), "-");
    step(90, "destination reached", nav(39, 10));
    step(8, "on the right, reached", nav(42, 10));
    step(8, "next manoeuvre", nav(7, 400));
    // day / night, no guidance, a stale file, the iDrive navigation drawing
    { step(8, "lights on", nav(7, 390)); g_script.back().keepNav = true; g_script.back().lights = true; }
    step(12, "guidance ended (status 0)", "status=0\ntype=0\n");
    step(8, "guidance again", nav(34, 150, "angle=90\nhas_angle=1\nexitno=1\n"));
    { step(170, "nav.state no longer written", nav(8, 100)); g_script.back().stale = true; }
    step(8, "written again", nav(8, 90));
    { step(230, "the iDrive navigation draws", nav(8, 80)); g_script.back().foreign = true; }
    step(8, "the end", nav(11, 500));
}

// the speed sign in its own areas through a drive, the lights going on and off ("light" in a label: 1 on, 0 off)
void lights(int head, int park) {
    char b[64];
    snprintf(b, sizeof(b), "{\"headlights\":%d}\n", head); g_script.back().head = b;
    snprintf(b, sizeof(b), "{\"parking\":%d}\n", park); g_script.back().park = b;
}
void buildKeepScript(bool darkStart) {
    static const char* const kAt[] = { "src=screen\n", "src=screen\nlanes=1o,1h\n", "src=screen\nlanes=1o,1o,1o,1h,1o,1o,1o\n" };
    step(60, darkStart ? "start light1" : "start light0", "-", "", "both\n"); lights(darkStart, darkStart);
    for (int round = 0; round < 3; ++round) {   // by day, by night, by day again
        const int on = round == 1;
        const bool plain = darkStart && !round;
        if (round) { step(60, on ? "lights light1" : "lights light0", nav(8, 900, kAt[0]), "limit=80\nalert=0\n"); lights(on && round != 1, on); }
        (void)plain;
        static const int kTypes[] = { 7, 8, 13, 34, 39, 11, 17, 45 };
        static const int kLimits[] = { 50, 50, 120, 0, 30, 0, 100, 5 };
        for (int k = 0; k < 8; ++k)
            for (int far = 0; far < 2; ++far) {
                char l[80], sp[60];
                snprintf(l, sizeof(l), "r%d type %d %s limit %d alert %d", round, kTypes[k], far ? "far" : "near", kLimits[k], (k + far) % 3 == 0);
                snprintf(sp, sizeof(sp), "limit=%d\nalert=%d\n", kLimits[k], (k + far) % 3 == 0);
                step(8, l, nav(kTypes[k], far ? 900 : 60, (std::string(kAt[k % 3]) + (kTypes[k] == 34 || kTypes[k] == 45 ? "exitno=2\n" : "")).c_str()), sp);
            }
        step(12, "guidance ended (status 0)", "status=0\ntype=0\n", "limit=0\nalert=0\n");
        step(8, "again limit 70 alert 0", nav(8, 300, kAt[1]), "limit=70\nalert=0\n");
    }
    { step(230, "the iDrive navigation draws", nav(8, 80)); g_script.back().foreign = true; }
    step(8, "after it limit 60 alert 0", nav(11, 500, kAt[0]), "limit=60\nalert=0\n");
    step(80, "lights light1", nav(11, 480, kAt[0]), "limit=60\nalert=0\n"); lights(1, 1);
    step(8, "the end", nav(11, 400, kAt[0]), "limit=90\nalert=0\n");
}

// ---- the clock, the files -------------------------------------------------------------------------------------------
int fakeClock(clockid_t, struct timespec* t) { t->tv_sec = g_ms / 1000; t->tv_nsec = (g_ms % 1000) * 1000000L; return 0; }
time_t fakeTime(time_t* out) { const time_t t = nowS(); if (out) *out = t; return t; }
// the main loop's sleep is 100 ms and moves the clock and the script; the 15 ms after each message do not (a version
// that sends more must not run later), other waits (the start's) move the clock alone
int fakeUsleep(unsigned us) {
    if (us == 15000) return 0;
    g_ms += us / 1000;
    if (us == 100000) { ++g_iter; runScript(); }
    return 0;
}
FILE* fakeFopen(const char* p, const char* m) { return ::fopen(real(p).c_str(), m); }
int fakeAccess(const char* p, int m) { return ::access(real(p).c_str(), m); }
DIR* fakeOpendir(const char* p) { return ::opendir(real(p).c_str()); }
int fakeRename(const char* a, const char* b) { return ::rename(real(a).c_str(), real(b).c_str()); }
int fakeStat(const char* p, struct stat* st) {
    const int r = ::stat(real(p).c_str(), st);
    if (r == 0) {
        const std::map<std::string, long>::const_iterator it = g_mtime.find(p);
        st->st_mtime = it == g_mtime.end() ? nowS() : it->second < 0 ? nowS() - 3600 : it->second;
    }
    return r;
}
void fakeExit(int code) {
    if (g_out) fclose(g_out);
    fflush(stdout);
    if (g_root.compare(0, 5, "/tmp/") == 0 && system(("rm -rf '" + g_root + "'").c_str()) != 0) code = code ? code : 2;
    exit(code);
}
}  // namespace host

// ---- the MOST client: every message written out, a command answered as the cluster answers it -------------------------
namespace nbt {
namespace most {
enum LinkState { kDetached, kRegistering, kRefused, kCommNotOk, kUp };
typedef void (*TapCb)(const View& m, MsgClass c, void* user);
typedef void (*InfoTapCb)(uint32_t id, const uint8_t* p, uint32_t len, void* user);
class Client {
public:
    Client() : tap_(0), user_(0) {}
    bool setTap(TapCb cb, void* user) { tap_ = cb; user_ = user; return true; }
    bool setInfoTap(InfoTapCb, void*) { return true; }
    bool start(const char*) { return true; }
    LinkState state() const { return kUp; }
    uint16_t deviceId() const { return 0x0162; }
    void answer(const Msg& q, uint8_t op, const std::vector<uint8_t>& data) {
        View v;
        v.txType = q.txType; v.varTag = 2; v.varVal = 0; v.dst = 0x0162; v.src = q.dst; v.fblock = q.fblock; v.inst = q.inst;
        v.fkt = q.fkt; v.op = op; v.hdrTag = 0xFFFF; v.data = data.empty() ? (const uint8_t*)"" : &data[0]; v.len = data.size();
        v.rxMs = 0;
        if (tap_) tap_(v, kNormal, user_);
    }
    bool send(const Msg& sent) {
        Msg m = sent;
        fprintf(host::g_out, "%03X op%X tx%u %04X %02X/%02X:", m.fkt, m.opType, (unsigned)m.txType, m.dst, m.fblock, m.inst);
        for (size_t i = 0; i < m.data.size(); ++i) fprintf(host::g_out, " %02X", m.data[i]);
        fputc('\n', host::g_out);
        const host::Kind kind = host::g_setup->kind;
        if (kind == host::kElsewhere || kind == host::kRouted) {
            if (m.fblock != 0x82) return true;
            if (kind == host::kRouted && m.txType == 4 && m.dst == 0x0101) m.dst = 0x0102;
            if (m.dst != 0x0102) {   // "no such block"
                std::vector<uint8_t> e;
                if (m.opType == 6) e.assign(m.data.begin(), m.data.begin() + (m.data.size() < 2 ? m.data.size() : 2));
                e.push_back(0x01);
                answer(m, m.opType == 6 ? 0x9 : 0xF, e);
                return true;
            }
        }
        if (m.fblock == 0x82 && m.inst == 0 && m.fkt == 0x000 && m.opType == 1) ++host::g_askedIds;
        if (kind == host::kSilent && host::g_askedIds < 3) return true;
        if (m.fblock == 0x82 && m.inst == 0 && m.fkt == 0x000 && m.opType == 1 && kind != host::kUsual) {
            if (kind == host::kRefuses) return true;
            uint8_t ids[] = { 0x00, 0x3C, 0x01, 0xC0, 0xA0 };   // 000..003, C01..C0A: a 6WB, a plain 6WA with a HUD
            if (kind == host::kNoHud || kind == host::kMoody) ids[2] = 0x03;   // C03..C0A
            if (kind == host::kWide || kind == host::kElsewhere || kind == host::kRouted) { ids[2] = 0x00; ids[4] = 0x70; }   // C00..C07
            answer(m, 0xC, std::vector<uint8_t>(ids, ids + 5));
            return true;
        }
        if (m.fblock == 0x82 && m.inst == 0 && m.fkt == 0xC01 && m.opType == 1 &&
            (kind == host::kOnHud || kind == host::kInCluster || kind == host::kHudOff || kind == host::kOldSize ||
             kind == host::kSizeOnly || kind == host::kSizeStays || kind == host::kSizeAsked)) {
            const bool inCluster = kind == host::kInCluster || (kind == host::kSizeAsked && host::g_iter >= 100);
            const uint8_t word[] = { (uint8_t)(kind == host::kHudOff ? 0x1C : 0x5C), (uint8_t)(inCluster ? 0x7C : 0x78) };
            answer(m, 0xC, std::vector<uint8_t>(word, word + 2));
            return true;
        }
        const bool type4 = kind == host::kType4 || kind == host::kType4Quiet;
        if (kind == host::kType4 && m.fblock == 0x82 && m.inst == 0 && m.fkt == 0xC01 && m.opType == 1) {
            answer(m, 0xC, std::vector<uint8_t>(2, 0xFF));
            return true;
        }
        if (m.fblock != 0x82 || m.opType != 6) return true;   // a Get, a Start, another block's: no answer here
        const bool hud = m.inst == 2;
        if (hud && !host::g_setup->hud) return true;          // no such terminal: nothing comes back
        std::vector<uint8_t> d(m.data.begin(), m.data.begin() + (m.data.size() < 2 ? m.data.size() : 2));
        if (type4 && !hud && m.txType != 4) {
            d.push_back(m.fkt == 0xC04 ? 0x05 : 0x41);
            if (m.fkt != 0xC04) fprintf(host::g_out, "# 41\n");
            answer(m, 0x9, d);
            return true;
        }
        if ((kind == host::kRefuses || kind == host::kMoody) && !hud && m.data.size() >= 2 && m.data[0] == 0 &&   // the areas both kinds of logs show
            (m.fkt == 0x210 || m.fkt == 0x204 || m.fkt == 0x220) && (m.data[1] == 2 || m.data[1] == 3 || (m.data[1] == 5 && m.fkt == 0x220))) {
            answer(m, 0x9, d);
            return true;
        }
        if (m.fkt == 0xC04 && m.data.size() >= 2) {   // ImageGetSize: [inst][w][h], or refused (a 6WA: Error 05)
            const unsigned area = (m.data[0] << 8) | m.data[1];
            int w = 0, h = 0;
            if (hud) { w = area == 0x1F ? 176 : area == 0x23 ? 208 : area == 0x18 || area == 0x19 ? 286 : 176;
                       h = area == 0x1F ? 116 : area == 0x23 ? 32 : area == 0x18 || area == 0x19 ? 42 : 150; }
            else if (host::g_setup->f15 && area == 0x15 && ++host::g_asked15 <= host::g_setup->later) {
                answer(m, 0x9, d);   // [00 15 ..] as the F10s of discussion 102
                return true;
            }
            else if (host::g_setup->f15 && (area == 0x15 || area == 0x16)) { w = 286; h = 150; }
            else if (kind == host::kIs6wb && host::g_setup->later && (area != 0x17 || ++host::g_asked17 <= host::g_setup->later)) {
                d.push_back(0x05);   // [00 17 05] as r56jar's F11 (383)
                answer(m, 0x9, d);
                return true;
            }
            else if (type4) { if (area == 0x17) w = h = 39; }   // pienaarkoot's
            else if (!strcmp(host::g_setup->args[0], "--6wb") || kind == host::kIs6wb) { w = 309; h = 330; }
            if (!w) { answer(m, 0xF, std::vector<uint8_t>(1, 0x05)); return true; }
            d.push_back((uint8_t)(w >> 8)); d.push_back((uint8_t)w); d.push_back((uint8_t)(h >> 8)); d.push_back((uint8_t)h);
        }
        answer(m, 0xD, d);
        return true;
    }
    // the drawing area's size: the cluster's SetGet to the navigation (op 2), or the navigation's Status (C)
    void size(uint16_t from, uint8_t op, int w, int h) {
        Msg q; q.txType = 0; q.dst = from; q.fblock = 0x52; q.inst = 0; q.fkt = 0xCFF;
        const uint8_t b[] = { 0x01, (uint8_t)(h >> 8), (uint8_t)h, (uint8_t)(w >> 8), (uint8_t)w, 0x03 };
        answer(q, op, std::vector<uint8_t>(b, b + 6));
    }
    void says(uint16_t from, uint8_t fblock, uint16_t fkt, uint8_t op, unsigned a, unsigned b) {
        Msg q; q.txType = 0; q.dst = from; q.fblock = fblock; q.inst = 0; q.fkt = fkt;
        std::vector<uint8_t> d; d.push_back((uint8_t)(a >> 8)); d.push_back((uint8_t)a); d.push_back((uint8_t)(b >> 8)); d.push_back((uint8_t)b);
        answer(q, op, d);
    }
    // results nobody here asked for: the iDrive navigation drawing (a cursor, C06)
    void foreign() {
        const host::Kind k = host::g_setup->kind;
        Msg q; q.txType = 0; q.dst = k == host::kElsewhere || k == host::kRouted ? 0x0102 : 0x0101; q.fblock = 0x82; q.inst = 0; q.fkt = 0xC06;
        std::vector<uint8_t> d; d.push_back(0); d.push_back(0x1F);
        for (int i = 0; i < 5; ++i) answer(q, 0xD, d);
    }
private:
    TapCb tap_; void* user_;
};
}  // namespace most
}  // namespace nbt

#ifndef CLUSTER_SRC
#define CLUSTER_SRC "nbt_cluster.cpp"
#endif
#define clock_gettime(c, t) host::fakeClock(c, t)
#define time(p) host::fakeTime(p)
#define usleep(us) host::fakeUsleep(us)
#define fopen(p, m) host::fakeFopen(p, m)
#define access(p, m) host::fakeAccess(p, m)
#define opendir(p) host::fakeOpendir(p)
#define rename(a, b) host::fakeRename(a, b)
#define stat(p, s) host::fakeStat(p, s)
#define _exit(c) host::fakeExit(c)
#define main cluster_main
#include CLUSTER_SRC
#undef main
#undef clock_gettime
#undef time
#undef usleep
#undef fopen
#undef access
#undef opendir
#undef rename
#undef stat
#undef _exit

static void foreignResults() { g_most.foreign(); }
// as in the cars' traces: 268 (C01 5C7C / 5C78, then CFF), 156 (22B 00 01 00 05)
static void injected(long iter) {
    const host::Kind k = host::g_setup->kind;
    if (k == host::kIs6wb && iter == 3) g_most.says(0x0101, 0x82, 0x22B, 0xD, 0x0001, 0x0005);
    if (k == host::kNavSays && (iter == 2 || iter == 100)) g_most.size(0x202A, 0xC, 184, 94);
    if (iter == 2 && !strcmp(host::g_setup->name, "6wb-forced6wa-hud")) g_most.says(0x0101, 0x82, 0xC01, 0xC, 0x5C79, 0);
    if (k == host::kOldSize && iter == 2) g_most.size(0x0101, 0x2, 226, 160);
    if ((k == host::kSizeOnly || k == host::kSizeStays || k == host::kSizeAsked) && iter == 100) g_most.size(0x0101, 0x2, 226, 160);
    if (k == host::kSizeOnly && iter == 200) g_most.size(0x0101, 0x2, 184, 94);
    if (k != host::kMoves) return;
    if (iter == 2) g_most.says(0x0101, 0x82, 0xC01, 0xC, 0x1C78, 0);
    if (iter == 100) { g_most.says(0x0101, 0x82, 0xC01, 0xC, 0x5C78, 0); g_most.size(0x0101, 0x2, 184, 94); }
    if (iter == 200) { g_most.says(0x0101, 0x82, 0xC01, 0xC, 0x5C7C, 0); g_most.size(0x0101, 0x2, 226, 160); }
    if (iter == 300) g_most.says(0x0101, 0x82, 0xC01, 0xC, 0x1C78, 0);
}

// one setup's stream into out; shapes: the navigation's bin folder, or "-" for a head unit without the files
static int runSetup(const host::Setup& s, const std::string& shapes, const std::string& out, bool brief) {
    char tmp[] = "/tmp/nbt-cluster-stream-XXXXXX";
    if (!mkdtemp(tmp)) { perror("mkdtemp"); return 2; }
    host::g_root = tmp;
    host::g_setup = &s;
    host::g_foreign = &foreignResults;
    host::g_inject = &injected;
    host::mkdirs(host::g_root + "/fs/ram3/nbt-aa-native/x");
    host::mkdirs(host::g_root + host::kPkg + "x");
    host::mkdirs(host::g_root + "/fs/sda0/opt/nav/region/x");
    if (shapes != "-" && symlink(shapes.c_str(), (host::g_root + "/fs/sda0/opt/nav/region/bin").c_str()) != 0) { perror("symlink"); return 2; }
    host::put("/fs/ram3/nbt-aa-state", "state=running kind=carplay\n");
    if (s.kind == host::kType4 || s.kind == host::kType4Quiet) host::put("/fs/ram3/nbt-aa-kombi-6wa", "");
    // the options a version before 2026-12-21 asked for, which are always on since
    static const char* const kOn[] = { "hud-lanes", "nav-street-name", "decoder.screennav" };
    for (size_t i = 0; i < 3; ++i) host::put(std::string(host::kPkg) + kOn[i], "");
    for (size_t i = 0; s.files[i]; ++i) {
        const std::string f = s.files[i];
        host::put(host::kPkg + f.substr(0, f.find('=')), f.substr(f.find('=') + 1));
    }
    host::g_out = fopen(out.c_str(), "w");
    if (!host::g_out) { perror(out.c_str()); return 2; }
    if (!strncmp(s.name, "keep", 4)) host::buildKeepScript(strstr(s.name, "dark") != 0);
    else { host::buildScript(brief); host::put(std::string(host::kPkg) + "cluster-sign-old", ""); }   // these check the sign in the picture
    std::vector<char*> argv;
    argv.push_back((char*)"nbt_cluster");
    for (size_t i = 0; s.args[i]; ++i) argv.push_back((char*)s.args[i]);
    return cluster_main((int)argv.size(), &argv[0]);   // ends in host::fakeExit
}

static int g_n, g_bad;
static void check(const std::string& what, bool ok) { ++g_n; if (!ok) { ++g_bad; printf("FAIL %s\n", what.c_str()); } }

// what must hold for a setup's stream: it ran to its end and showed, then hid, the guidance; polygons are well formed;
// without the shape files no manoeuvre is drawn (the only polygons are the speed sign's steps')
static void checkStream(const host::Setup& s, const std::string& path, bool shapes) {
    FILE* f = fopen(path.c_str(), "r");
    const std::string who = std::string(s.name) + (shapes ? "" : ", no shapes");
    check(who + ": a stream", f != 0);
    if (!f) return;
    char* line = 0; size_t cap = 0;   // a road sign picture's line is some 10 KB
    std::string label;
    long lines = 0, polys = 0, badPolys = 0, texts = 0, shows = 0, hides = 0, strayPolys = 0, factoryArrows = 0;
    bool sawEnd = false;
    // a plain 6WA's near roundabout: BMW's own (its ring's red, fill colour 02) for Waze's picture with the way out,
    // ours (grey arcs, the number in the middle: no red) for one with its exit's number
    std::set<std::string> redPicture, redNumbered;
    const unsigned area = !strcmp(s.args[0], "--6wb") || !strcmp(s.name, "6wb-found") ? 0x17 : 0x01;
    while (getline(&line, &cap, f) > 0) {
        if (line[0] == '#') { label = line + 2; sawEnd = sawEnd || !strncmp(line, "# the end", 9); continue; }
        ++lines;
        unsigned fkt = 0, op = 0, tx = 0, dst = 0, fb = 0, inst = 0; int at = 0;
        if (sscanf(line, "%x op%x tx%u %x %x/%x:%n", &fkt, &op, &tx, &dst, &fb, &inst, &at) < 6) { ++badPolys; continue; }
        std::vector<unsigned> d;
        for (char* p = line + at; *p; ) { char* e; const unsigned long v = strtoul(p, &e, 16); if (e == p) break; d.push_back((unsigned)v); p = e; }
        if (fkt == 0x21D) {
            ++polys;
            if (d.size() < 6 || d.size() != 6 + 4 * d[5] || (d[4] != 2 && d[4] != 3) || !d[5]) ++badPolys;
            if (label.find("sign") == std::string::npos && label.find("alert") == std::string::npos) ++strayPolys;
            // the seven points of BMW's own arrow in the cluster of a 6WA with a HUD (F34, factory navigation, discussion 69)
            if (d.size() > 1 && (d[1] == 0x05 || d[1] == 0x06) &&
                strstr(line, "00 57 00 23 00 72 00 3E 00 63 00 3E 00 63 00 70 00 4B 00 70 00 4B 00 3E 00 3C 00 3E")) ++factoryArrows;
        }
        if (fkt == 0x21B && d.size() == 3 && d[2] == 0x02) {
            if (label.find("ring's picture") == 0) redPicture.insert(label);
            if (label.find("ring c") == 0 || label.find("type 34,") == 0) redNumbered.insert(label);
        }
        if (fkt == 0x210) ++texts;
        // the guidance area, on the cluster or (a HUD in auto mode leaves the cluster free) its HUD
        if (fkt == 0x204 && (inst == 0 || inst == 2) && d.size() == 3 && ((d[0] << 8) | d[1]) == area) (d[2] ? shows : hides)++;
    }
    free(line);
    fclose(f);
    check(who + ": ran to the script's end", sawEnd);
    check(who + ": polygons well formed", badPolys == 0);
    check(who + ": distance and street texts", texts > 100);
    check(who + ": shown 4 times or more (the start, after no guidance, a stale file and the iDrive navigation), hidden 3 times",
          shows >= 4 && hides >= 3);
    if (shapes) check(who + ": manoeuvres drawn", polys > 100);
    else check(who + ": without the shape files no manoeuvre is drawn", strayPolys == 0);
    if (shapes && (s.kind == host::kInCluster || s.kind == host::kSizeOnly || s.kind == host::kSizeStays || s.kind == host::kSizeAsked)) check(who + ": BMW's arrow where its own navigation draws it", factoryArrows > 0);
    if (shapes && (!strcmp(s.name, "6wa") || !strcmp(s.name, "6wa-hud05"))) {
        check(who + ": near, a roundabout's picture with the way out is BMW's, for each of the three ways", redPicture.size() == 3);
        check(who + ": near, a roundabout with its exit's number stays our ring", redNumbered.empty());
    }
}

// area 0x15 of a 6WA: how often it was asked, which layout's distance field was written, and the stream from "guidance
// again" on (a layout found late must draw what one found at the start draws)
// badges: the sign's and the alert's points of the colour layout (without the shape files nothing else is drawn there),
// left and right: how far they reach
struct Area15 { int asked, asked17, plainDist, colourDist, plainAfterColour, wrongAt, badges, left, right; std::string tail; };
static Area15 area15(const std::string& path) {
    Area15 r; r.asked = r.asked17 = r.plainDist = r.colourDist = r.plainAfterColour = r.wrongAt = r.badges = r.right = 0; r.left = 999;
    FILE* f = fopen(path.c_str(), "r");
    if (!f) return r;
    char* line = 0; size_t cap = 0; bool tail = false;
    while (getline(&line, &cap, f) > 0) {
        if (!strncmp(line, "# guidance again", 16)) tail = true;
        const bool q15 = !strncmp(line, "C04 ", 4) && strstr(line, "82/00: 00 15 01");
        if (q15) ++r.asked;
        const bool q17 = !strncmp(line, "C04 ", 4) && strstr(line, "82/00: 00 17 01");
        if (q17) ++r.asked17;
        if (!strncmp(line, "210 ", 4) && strstr(line, "82/00: 00 03 ")) { ++r.plainDist; if (r.colourDist) ++r.plainAfterColour; }
        if (!strncmp(line, "210 ", 4) && strstr(line, "82/00: 00 10 ")) ++r.colourDist;
        const char* poly = !strncmp(line, "21D ", 4) ? strstr(line, "82/00: 00 0") : 0;
        if (poly && (poly[11] == '4' || poly[11] == '5')) {
            std::vector<unsigned> d;
            for (char* p = (char*)poly + 7; *p; ) { char* e; const unsigned long v = strtoul(p, &e, 16); if (e == p) break; d.push_back((unsigned)v); p = e; }
            for (size_t i = 6; i + 3 < d.size(); i += 4) {
                const int x = (int)(d[i] << 8 | d[i + 1]);
                ++r.badges; r.left = std::min(r.left, x); r.right = std::max(r.right, x);
            }
        }
        // asked together with it while the function list is not known
        const bool qList = !strncmp(line, "000 op1", 7) && strstr(line, "82/00:");
        if (tail && strstr(line, " 0101 82/")) ++r.wrongAt;          // of interest for a cluster at 0102
        if (char* at = strstr(line, " 0102 82/")) at[4] = '1';       // the same stream, whatever its address
        if (tail && !q15 && !q17 && !qList) r.tail += line;
    }
    free(line);
    fclose(f);
    return r;
}

// which pairs of a 6WA the arrows went into, in their order: w the wide 0x09 / 0x0A, s the small 0x05 / 0x06, c the colour
// layout's 0x04 / 0x05; B a 6WB's area shown; how often "guidance active" (52/00 fkt 276) went out; and BMW's bar 0x16
// sent while the arrows went into the wide pair, and into the small one
// shown: how often the guidance area was shown (everything drawn again)
struct Pairs { std::string order; int active, asked01, barWide, barSmall, over, overBmw, shown; };
static Pairs pairs(const std::string& path) {
    Pairs r; r.active = r.asked01 = r.barWide = r.barSmall = r.over = r.overBmw = r.shown = 0;
    bool bmw = false;
    FILE* f = fopen(path.c_str(), "r");
    if (!f) return r;
    char* line = 0; size_t cap = 0;
    while (getline(&line, &cap, f) > 0) {
        char c = 0;
        if (!strncmp(line, "# the iDrive navigation draws", 29)) bmw = true;
        if (!strncmp(line, "276 ", 4) && strstr(line, "52/00: 01")) ++r.active;
        if (!strncmp(line, "276 ", 4) && strstr(line, "52/00: 00")) ++(bmw ? r.overBmw : r.over);
        if (!strncmp(line, "C01 op1", 7)) ++r.asked01;
        if (!strncmp(line, "204 ", 4) && strstr(line, "82/00: 00 01 01")) ++r.shown;
        if (!strncmp(line, "227 ", 4) && strstr(line, "82/00: 00 16 ") && !r.order.empty())
            ++(r.order[r.order.size() - 1] == 's' ? r.barSmall : r.barWide);
        if (!strncmp(line, "204 ", 4) && strstr(line, "82/00: 00 17 01")) c = 'B';
        if (!strncmp(line, "20E ", 4)) {
            const char* p = strstr(line, "82/00: ");
            c = !p ? 0 : strstr(p, "00 04") ? 'c' : strstr(p, "00 06") ? 's' : strstr(p, "00 09") ? 'w' : 0;
        }
        if (c && (r.order.empty() || r.order[r.order.size() - 1] != c)) r.order += c;
    }
    free(line);
    fclose(f);
    return r;
}

// a 6WA-full (the colour layout) at each new picture (20E on 0x04 / 0x05): the arrow's own pair 0x08 / 0x09, black behind,
// shown; the lane pair 0x0A / 0x0B; BMW's bar 0x13 hidden and shown; lines, which it does not draw (219 with a width)
// (discussion 102, 2026-12-26)
struct Full { int pictures, ownPair, barOff, barOn, lines, fills; bool firstBar; };
static Full full6wa(const std::string& path) {
    Full r; r.pictures = r.ownPair = r.barOff = r.barOn = r.lines = r.fills = 0; r.firstBar = false;
    bool on[0x40] = { false };
    FILE* f = fopen(path.c_str(), "r");
    if (!f) return r;
    char* line = 0; size_t cap = 0;
    while (getline(&line, &cap, f) > 0) {
        const char* p = strstr(line, "82/00: ");
        unsigned hi = 0, inst = 0, v = 0;
        if (!p || sscanf(p + 7, "%x %x %x", &hi, &inst, &v) != 3 || hi || inst >= 0x40) continue;
        if (!strncmp(line, "204 ", 4)) on[inst] = v == 1;
        if (!strncmp(line, "219 ", 4) && (inst == 4 || inst == 5) && v) ++r.lines;
        if (!strncmp(line, "21D ", 4) && (inst == 4 || inst == 5)) ++r.fills;
        if (!strncmp(line, "20E ", 4) && (inst == 4 || inst == 5)) {
            if (!r.pictures++) r.firstBar = on[0x13];
            r.ownPair += on[0x08] || on[0x09];
            ++(on[0x13] ? r.barOn : r.barOff);
        }
    }
    free(line);
    fclose(f);
    return r;
}

// a cluster that draws on transmission type 4 only: its refusals, how often the guidance area was shown after the last of
// them, and what still went out on type 0 then
struct Type4 { int refused, shownAfter, fastAfter, slow; };
static Type4 type4(const std::string& path) {
    Type4 r; r.refused = r.shownAfter = r.fastAfter = r.slow = 0;
    FILE* f = fopen(path.c_str(), "r");
    if (!f) return r;
    char* line = 0; size_t cap = 0;
    std::string before;
    while (true) {
        const bool more = getline(&line, &cap, f) > 0;
        if (more && !strncmp(line, "# 41", 4)) { ++r.refused; r.shownAfter = r.fastAfter = r.slow = 0; before.clear(); continue; }
        if (before.compare(0, 3, "C04") && before.find("op6 tx0") != std::string::npos && before.find(" 82/00:") != std::string::npos) ++r.fastAfter;
        if (before.find("op6 tx4") != std::string::npos && before.find(" 82/00:") != std::string::npos) {
            ++r.slow;
            if (!before.compare(0, 4, "204 ") && before.find("82/00: 00 01 01") != std::string::npos) ++r.shownAfter;
        }
        if (!more) break;
        before = line;
    }
    free(line);
    fclose(f);
    return r;
}
// the stream with every text of the cluster's in Latin-1 written as the UTF-16 one it is for such a cluster
static std::string asUtf16(const std::string& s) {
    std::string o;
    for (size_t at = 0; at < s.size(); ) {
        size_t end = s.find('\n', at);
        end = end == std::string::npos ? s.size() : end + 1;
        std::string line = s.substr(at, end - at);
        at = end;
        const size_t d = line.find(" 82/00: ");
        if (!line.compare(0, 4, "210 ") && d != std::string::npos && !line.compare(d + 14, 2, "01")) {
            std::string wide = line.substr(0, d + 14) + "00";
            for (size_t i = d + 17; i + 1 < line.size() && isxdigit((unsigned char)line[i]); i += 3) wide += " 00 " + line.substr(i, 2);
            line = wide + line.substr(line.find_last_not_of("\r\n ") + 1);
        }
        o += line;
    }
    return o;
}
static int latin1Texts(const std::string& s) {
    int n = 0;
    for (size_t at = 0; (at = s.find("210 op6", at)) != std::string::npos; ++at) {
        const size_t d = s.find(" 82/00: ", at);
        if (d != std::string::npos && d < s.find('\n', at) && !s.compare(d + 14, 2, "01")) ++n;
    }
    return n;
}
static std::string asFast(std::string s) {
    for (size_t at = 0; (at = s.find(" tx4 ", at)) != std::string::npos; ++at) s[at + 3] = '0';
    return s;
}

// the small pair 0x05 / 0x06 as such a cluster gets it: how far right and up its polygons reach (the lane row, below what
// it shows, aside), and the most corners of one
struct Small { int polys, right, top, corners; };
static Small smallPair(const std::string& path) {
    Small r; r.polys = r.right = r.corners = 0; r.top = 999;
    FILE* f = fopen(path.c_str(), "r");
    if (!f) return r;
    char* line = 0; size_t cap = 0;
    while (getline(&line, &cap, f) > 0) {
        const char* at = !strncmp(line, "21D ", 4) && strstr(line, " tx4 ") ? strstr(line, "82/00: 00 0") : 0;
        if (!at || (at[11] != '5' && at[11] != '6')) continue;
        std::vector<int> d;
        for (char* q = (char*)at + 7; *q; ) { char* e; const unsigned long v = strtoul(q, &e, 16); if (e == q) break; d.push_back((int)v); q = e; }
        int right = 0, top = 999;
        for (size_t i = 6; i + 3 < d.size(); i += 4) {
            right = std::max(right, (int)(short)(d[i] << 8 | d[i + 1])); top = std::min(top, (int)(short)(d[i + 2] << 8 | d[i + 3]));
        }
        if (top >= 120) continue;
        ++r.polys; r.right = std::max(r.right, right); r.top = std::min(r.top, top); r.corners = std::max(r.corners, d[5]);
    }
    free(line);
    fclose(f);
    return r;
}
// the scale of BMW's bar 0x16 (229): how often it went out, how often with other bytes than BMW's 0..255, and how many of the
// bar's values came before it, counted anew each time the guidance area is shown
struct Range { int sent, other, valuesBefore, shows; };
static Range range16(const std::string& path) {
    Range r; r.sent = r.other = r.valuesBefore = r.shows = 0;
    bool have = false;
    FILE* f = fopen(path.c_str(), "r");
    if (!f) return r;
    char* line = 0; size_t cap = 0;
    while (getline(&line, &cap, f) > 0) {
        if (!strncmp(line, "204 ", 4) && strstr(line, "82/00: 00 01 01")) { have = false; ++r.shows; }
        if (!strncmp(line, "229 ", 4)) {
            have = true; ++r.sent;
            if (!strstr(line, "82/00: 00 16 01 00 00 00 00 00 00 00 00 FF 00 00 00 00 01 00")) ++r.other;
        }
        if (!strncmp(line, "227 ", 4) && strstr(line, "82/00: 00 16 ") && !have) ++r.valuesBefore;
    }
    free(line);
    fclose(f);
    return r;
}
// a stream without the pictures and BMW's bar 0x16
static std::string noPictures(const std::string& s) {
    std::string o;
    for (size_t at = 0; at < s.size(); ) {
        size_t end = s.find('\n', at);
        end = end == std::string::npos ? s.size() : end + 1;
        const std::string line = s.substr(at, end - at);
        at = end;
        if (line.compare(0, 4, "21D ") && line.compare(0, 4, "21B ") && line.compare(0, 4, "219 ") && line.find("82/00: 00 16") == std::string::npos) o += line;
    }
    return o;
}

int main(int argc, char** argv) {
    if (argc == 4 || argc == 5) {
        for (size_t i = 0; i < sizeof(host::kKeep) / sizeof(host::kKeep[0]); ++i)
            if (!strcmp(argv[1], host::kKeep[i].name)) return runSetup(host::kKeep[i], argv[2], argv[3], false);
        for (size_t i = 0; i < host::kSetupCount; ++i)
            if (!strcmp(argv[1], host::kSetups[i].name)) return runSetup(host::kSetups[i], argv[2], argv[3], argc == 5);
        fprintf(stderr, "no setup %s\n", argv[1]);
        return 2;
    }
    std::string shapes = getenv("NBT_ARROWS") ? getenv("NBT_ARROWS") : "local/arrows";
    char cwd[1024];
    if (shapes[0] != '/' && getcwd(cwd, sizeof(cwd))) shapes = std::string(cwd) + "/" + shapes;
    struct stat st;
    const bool have = stat((shapes + "/gvStyleDB").c_str(), &st) == 0;
    if (!have) printf("no shape files (%s): the checks that need them are left out\n", shapes.c_str());
    std::map<std::string, Area15> found;
    std::map<std::string, Pairs> went;
    std::map<std::string, Type4> slow;
    std::map<std::string, Range> scale;
    std::map<std::string, Small> pictures;
    for (size_t i = 0; i < host::kSetupCount; ++i)
        for (int with = have ? 1 : 0; with >= 0; --with) {
            char out[] = "/tmp/nbt-cluster-stream-out-XXXXXX";
            const int fd = mkstemp(out);
            if (fd < 0) { perror("mkstemp"); return 2; }
            close(fd);
            fflush(stdout);
            const pid_t pid = fork();
            if (pid == 0) {
                if (!freopen("/dev/null", "w", stdout)) _exit(2);
                _exit(runSetup(host::kSetups[i], with ? shapes : "-", out, true));
            }
            int status = 0;
            waitpid(pid, &status, 0);
            check(std::string(host::kSetups[i].name) + ": the program ended by itself", WIFEXITED(status) && WEXITSTATUS(status) == 0);
            checkStream(host::kSetups[i], out, with != 0);
            if (!strcmp(host::kSetups[i].name, "6wa-f15-found") || !strcmp(host::kSetups[i].name, "6wa-wide")) {
                const Full r = full6wa(out);
                const std::string n = std::string(host::kSetups[i].name) + (with ? " (with BMW's shapes)" : "");
                check(n + ": the arrow's own pair with its black background never shown", r.pictures > 5 && !r.ownPair);
                check(n + ": no bar at first, one near the turn", !r.firstBar && r.barOff > 0 && r.barOn > 0);
                check(n + ": filled shapes only, no lines", r.fills > 0 && !r.lines);
                if (r.ownPair || r.lines || r.firstBar) printf("     %d pictures, own pair %d, bar off %d on %d, lines %d, fills %d\n", r.pictures, r.ownPair, r.barOff, r.barOn, r.lines, r.fills);
            }
            if (!with) { found[host::kSetups[i].name] = area15(out); went[host::kSetups[i].name] = pairs(out); slow[host::kSetups[i].name] = type4(out); scale[host::kSetups[i].name] = range16(out); }
            if (with || !have) pictures[host::kSetups[i].name] = smallPair(out);
            unlink(out);
        }
    check("a plain 6WA: area 0x15 asked once", found["6wa"].asked == 1 && !found["6wa"].colourDist);
    check("the layout found at the start: asked once", found["6wa-f15-found"].asked == 1 && !found["6wa-f15-found"].plainDist);
    const Area15& column = found["6wa-f15-found"];
    check("the colour layout's sign and alert: between BMW's bar (x 14) and its arrows (x 48)",
          column.badges > 100 && column.left > 14 && column.right < 48);
    if (column.left <= 14 || column.right >= 48) printf("     x %d..%d, %d points\n", column.left, column.right, column.badges);
    const Area15& later = found["6wa-f15-later"];
    check("found later: asked until the answer, not after it", later.asked == 10);
    check("found later: the plain layout first, then the colour one alone", later.plainDist > 0 && later.colourDist > 0 && !later.plainAfterColour);
    check("found later: then the same stream as found at the start", !later.tail.empty() && later.tail == found["6wa-f15-found"].tail);
    const Area15& never = found["6wa-f15-never"];
    check("never found: the plain layout, asked now and then", !never.colourDist && never.asked > 10 && never.asked < 40);
    check("never found: the same stream as a plain 6WA", !never.tail.empty() && never.tail == found["6wa"].tail);
    static const struct { const char* name; const char* order; bool active; } kWent[] = {
        { "6wa", "w", true }, { "6wa-hud05", "s", true }, { "6wa-f15", "c", false }, { "6wa-f15-found", "c", false },
        { "6wa-f15-later", "wc", true }, { "6wa-silent", "w", true }, { "6wa-refuses", "wc", true },
        { "6wb-found", "B", false }, { "6wb-forced6wa", "s", true }, { "6wb-forced-later", "ws", true }, { "6wa-moves", "wsw", true }, { "6wa-navsays", "w", true },
        { "6wa-onhud", "s", true }, { "6wa-incluster", "s", true }, { "6wa-hudoff", "w", true }, { "6wa-oldsize", "s", true },
        { "6wa-sizeonly", "s", true }, { "6wa-sizestays", "s", true }, { "6wa-sizeasked", "s", true },
        { "6wa-found", "w", true }, { "6wa-nohud", "w", true }, { "6wa-wide", "c", false }, { "6wa-wide-forced", "c", false },
        { "6wa-wide-off", "w", true }, { "6wa-wide-forced-off", "w", true }, { "6wa-f15-off", "w", true },
        { "6wa-refuses-off", "w", true }, { "6wa-moody", "w", true },
        { "type4", "Bs", true }, { "type4-forced", "s", true }, { "type4-quiet", "Bs", true }, { "type4-quiet-forced", "ws", true },
        { "at0102", "c", false }, { "at0102-routed", "c", false }, { "at0102-6wa", "c", false }, { "at0102-f15", "c", false },
        { "at0102-6wb", "B", false },
        { "6wb", "B", false } };
    for (size_t i = 0; i < sizeof(kWent) / sizeof(kWent[0]); ++i) {
        const Pairs& p = went[kWent[i].name];
        check(std::string(kWent[i].name) + ": drawn into " + kWent[i].order + ", was " + p.order, p.order == kWent[i].order);
        check(std::string(kWent[i].name) + (kWent[i].active ? ": guidance active sent" : ": guidance active not sent"),
              kWent[i].active ? p.active > 0 : p.active == 0);
    }
    check("a plain 6WA: BMW's bar", went["6wa"].barWide > 0 && !went["6wa"].barSmall);
    check("at the HUD's size by the file: BMW's bar as often", went["6wa-hud05"].barSmall == went["6wa"].barWide && !went["6wa-hud05"].barWide);
    check("moved to the HUD and back: BMW's bar in both", went["6wa-moves"].barWide > 0 && went["6wa-moves"].barSmall > 0);
    check("on the HUD from the start: BMW's bar in the small pair alone", went["6wa-onhud"].barSmall > 0 && !went["6wa-onhud"].barWide);
    check("the HUD on, the guidance in the cluster: BMW's bar", went["6wa-incluster"].barSmall == went["6wa"].barWide);
    check("moved by the size alone, there and back: drawn again each time", went["6wa-sizeonly"].shown == went["6wa-onhud"].shown + 2);
    check("... then the same stream as on the HUD from the start", !found["6wa-sizeonly"].tail.empty() &&
          found["6wa-sizeonly"].tail == found["6wa-onhud"].tail);
    check("moved to the cluster by the size alone: drawn again once, the stream of one that says so", !found["6wa-sizestays"].tail.empty() &&
          went["6wa-sizestays"].shown == went["6wa-onhud"].shown + 1 && found["6wa-sizestays"].tail == found["6wa-incluster"].tail);
    check("... with the word right when asked for: the same, not drawn twice", went["6wa-sizeasked"].shown == went["6wa-sizestays"].shown &&
          found["6wa-sizeasked"].tail == found["6wa-incluster"].tail);
    check("... and the word asked for once more at each move", went["6wa-sizeonly"].asked01 == 3 && went["6wa-sizeasked"].asked01 == 2);
    check("the HUD off: the same stream as a plain 6WA", !found["6wa-hudoff"].tail.empty() && found["6wa-hudoff"].tail == found["6wa"].tail);
    check("a 6WB forced to 6WA with its HUD on: the same stream", !found["6wb-forced6wa"].tail.empty() &&
          found["6wb-forced6wa-hud"].tail == found["6wb-forced6wa"].tail);
    check("a 6WB forced to 6WA: no bar 0x16", !went["6wb-forced6wa"].barWide && !went["6wb-forced6wa"].barSmall);
    check("area 0x17 refused at first: asked until the answer, not after it", found["6wb-forced-later"].asked17 == 5);
    check("... then the same stream as answered at once", !found["6wb-forced-later"].tail.empty() &&
          found["6wb-forced-later"].tail == found["6wb-forced6wa"].tail);
    check("area 0x17 answered at the start: asked once", found["6wb-forced6wa"].asked17 == 1);
    check("area 0x17: one question at a time with 0x15", found["6wa-f15-never"].asked17 > 10 && found["6wa-f15-never"].asked17 < 40);
    check("area 0x17: not asked where the list names a 6WA", found["6wa-wide-forced"].asked17 <= 1 && found["6wa-nohud"].asked17 <= 1);
    check("awake later: then the same stream as a plain 6WA", !found["6wa-silent"].tail.empty() && found["6wa-silent"].tail == found["6wa"].tail);
    check("the HUD's size from the navigation alone: the same stream as a plain 6WA", !found["6wa-navsays"].tail.empty() &&
          found["6wa-navsays"].tail == found["6wa-found"].tail && found["6wa-found"].tail == found["6wa"].tail);
    check("a car without a HUD: the same stream, never asked where the guidance shows", found["6wa-nohud"].tail == found["6wa"].tail &&
          !went["6wa-nohud"].asked01 && went["6wa-found"].asked01 == 1);
    check("the wide list: the colour layout at once, without asking for area 0x15", !found["6wa-wide"].asked &&
          !found["6wa-wide"].plainDist && found["6wa-wide"].tail == found["6wa-f15-found"].tail);
    check("the wide list on a forced 6WA: the same stream", found["6wa-wide-forced"].tail == found["6wa-f15-found"].tail);
    check("refused fields: then the same stream as the colour layout's", !found["6wa-refuses"].tail.empty() &&
          found["6wa-refuses"].tail == found["6wa-f15-found"].tail);
    check("cluster-f15-hud-off: the same stream as a plain 6WA, area 0x15 not asked for", !found["6wa-wide-off"].asked &&
          !found["6wa-f15-off"].asked && !found["6wa"].tail.empty() && found["6wa-wide-off"].tail == found["6wa"].tail &&
          found["6wa-wide-forced-off"].tail == found["6wa"].tail && found["6wa-f15-off"].tail == found["6wa"].tail);
    static const char* const kType4Names[] = { "type4", "type4-forced", "type4-quiet", "type4-quiet-forced" };
    for (size_t i = 0; i < 4; ++i) {
        const std::string n = kType4Names[i];
        const Type4& r = slow[n];
        printf("     %s: refused %d, then area shown %d times, %d commands on type 4, %d on type 0\n", n.c_str(), r.refused, r.shownAfter, r.slow, r.fastAfter);
        // not forced, the word is asked for only once the coding says 6WA: here a route runs before that
        check(n + (i == 1 ? ": the word FFFF: never refused" : ": refused at first"), i == 1 ? !r.refused : r.refused > 0);
        check(n + ": then type 4 alone", r.slow > 100 && !r.fastAfter && r.shownAfter > 0);
        check(n + ": then the same stream as a 6WB forced to 6WA, its texts in UTF-16, but for the pictures", !found[n].tail.empty() &&
              asFast(noPictures(found[n].tail)) == asFast(noPictures(asUtf16(found["6wb-forced6wa"].tail))));
        check(n + ": BMW's bar in the small pair", went[n].barSmall > 0);
        const Range& z = scale[n];
        printf("     %s: the bar's scale %d times, the area shown %d times\n", n.c_str(), z.sent, z.shows);
        check(n + ": the bar's scale before its first value, once each time at most", z.sent > 0 && !z.other && !z.valuesBefore && z.sent <= z.shows);
        const Small& q = pictures[n];
        printf("     %s: %d polygons, to x %d, from y %d, %d corners at most\n", n.c_str(), q.polys, q.right, q.top, q.corners);
        check(n + ": no sign cut off at the right", q.right <= 145);
        if (have) check(n + ": nothing in the top rows, polygons of 26 corners at most (our ring's)", q.polys > 100 && q.top >= 6 && q.corners <= 26);
        check(n + ": no Latin-1 text", !latin1Texts(found[n].tail) && latin1Texts(found["6wb-forced6wa"].tail) > 5);
    }
    int others = 0;
    for (std::map<std::string, Range>::const_iterator i = scale.begin(); i != scale.end(); ++i) if (i->first.compare(0, 5, "type4")) others += i->second.sent;
    check("no other cluster gets the bar's scale from us", !others);
    check("the others stay on type 0", slow["6wa"].slow == 0 || slow["6wa"].fastAfter > 100);
    static const char* const kAt[] = { "at0102", "at0102-routed", "at0102-6wa", "at0102-f15" };
    for (size_t i = 0; i < 4; ++i)
        check(std::string(kAt[i]) + ": the colour layout's stream, all of it to 0102", !found[kAt[i]].tail.empty() &&
              !found[kAt[i]].wrongAt && found[kAt[i]].tail == found["6wa-f15-found"].tail);
    check("at0102-6wb: a 6WB's stream, all of it to 0102", !found["at0102-6wb"].tail.empty() && !found["at0102-6wb"].wrongAt &&
          found["at0102-6wb"].tail == found["6wb"].tail);
    check("guidance over: sent at our hide, not once the iDrive navigation drew", went["6wa"].over > 0 && !went["6wa"].overBmw);
    check("a plain list and refused fields: the plain layout stays", !found["6wa-moody"].colourDist);
    printf("%d checks, %d failed\n", g_n, g_bad);
    return g_bad ? 1 : 0;
}
