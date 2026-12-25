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
struct Setup { const char* name; const char* args[4]; const char* files[4]; bool hud, f15; };
// files: "name=content" in the package folder. hud: a HUD terminal 82/02 answers; f15: area 0x15 answers 286 x 150
const Setup kSetups[] = {
    { "6wb", { "--6wb", 0 }, { 0 }, false, false },
    { "6wb-hud", { "--6wb", 0 }, { "hud.on=", 0 }, true, false },
    { "6wb-hud-auto", { "--6wb", 0 }, { "hud.on=0101 02 1 auto\n", 0 }, true, false },
    { "6wb-hud-found", { "--6wb", 0 }, { 0 }, true, false },            // no hud.on: the HUD found by its answer
    { "6wa", { "--6wa", 0 }, { 0 }, false, false },
    { "6wa-f15", { "--6wa", "--f15-hud", 0 }, { 0 }, false, true },
    { "6wa-f15-found", { "--6wa", 0 }, { 0 }, false, true },            // no --f15-hud: the layout found by its answer
    { "6wa-hud05", { "--6wa", 0 }, { "hud-6wa-05=", 0 }, false, false },
};
const size_t kSetupCount = sizeof(kSetups) / sizeof(kSetups[0]);
const Setup* g_setup = 0;
std::string g_root;                 // stands for "/"
FILE* g_out = 0;                    // the stream
long long g_ms = 1000000;           // the clock
long g_iter = 0;                    // the main loop's sleeps so far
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
struct Step { long at; std::string label, nav, speed, speedWord; bool keepNav, foreign, lights, stale; };
std::vector<Step> g_script;
size_t g_next = 0;
long g_end = 0;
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
        if (s.stale) g_mtime[kNavFile] = -1;   // an hour old from here on
        if (s.foreign && g_foreign) g_foreign();
    }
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
    bool send(const Msg& m) {
        fprintf(host::g_out, "%03X op%X tx%u %04X %02X/%02X:", m.fkt, m.opType, (unsigned)m.txType, m.dst, m.fblock, m.inst);
        for (size_t i = 0; i < m.data.size(); ++i) fprintf(host::g_out, " %02X", m.data[i]);
        fputc('\n', host::g_out);
        if (m.fblock != 0x82 || m.opType != 6) return true;   // a Get, a Start, another block's: no answer here
        const bool hud = m.inst == 2;
        if (hud && !host::g_setup->hud) return true;          // no such terminal: nothing comes back
        std::vector<uint8_t> d(m.data.begin(), m.data.begin() + (m.data.size() < 2 ? m.data.size() : 2));
        if (m.fkt == 0xC04 && m.data.size() >= 2) {   // ImageGetSize: [inst][w][h], or refused (a 6WA: Error 05)
            const unsigned area = (m.data[0] << 8) | m.data[1];
            int w = 0, h = 0;
            if (hud) { w = area == 0x1F ? 176 : area == 0x23 ? 208 : area == 0x18 || area == 0x19 ? 286 : 176;
                       h = area == 0x1F ? 116 : area == 0x23 ? 32 : area == 0x18 || area == 0x19 ? 42 : 150; }
            else if (host::g_setup->f15 && (area == 0x15 || area == 0x16)) { w = 286; h = 150; }
            else if (!strcmp(host::g_setup->args[0], "--6wb")) { w = 309; h = 330; }
            if (!w) { answer(m, 0xF, std::vector<uint8_t>(1, 0x05)); return true; }
            d.push_back((uint8_t)(w >> 8)); d.push_back((uint8_t)w); d.push_back((uint8_t)(h >> 8)); d.push_back((uint8_t)h);
        }
        answer(m, 0xD, d);
        return true;
    }
    // results nobody here asked for: the iDrive navigation drawing (a cursor, C06)
    void foreign() {
        Msg q; q.txType = 0; q.dst = 0x0101; q.fblock = 0x82; q.inst = 0; q.fkt = 0xC06;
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

// one setup's stream into out; shapes: the navigation's bin folder, or "-" for a head unit without the files
static int runSetup(const host::Setup& s, const std::string& shapes, const std::string& out, bool brief) {
    char tmp[] = "/tmp/nbt-cluster-stream-XXXXXX";
    if (!mkdtemp(tmp)) { perror("mkdtemp"); return 2; }
    host::g_root = tmp;
    host::g_setup = &s;
    host::g_foreign = &foreignResults;
    host::mkdirs(host::g_root + "/fs/ram3/nbt-aa-native/x");
    host::mkdirs(host::g_root + host::kPkg + "x");
    host::mkdirs(host::g_root + "/fs/sda0/opt/nav/region/x");
    if (shapes != "-" && symlink(shapes.c_str(), (host::g_root + "/fs/sda0/opt/nav/region/bin").c_str()) != 0) { perror("symlink"); return 2; }
    host::put("/fs/ram3/nbt-aa-state", "state=running kind=carplay\n");
    // the options a version before 2026-12-21 asked for, which are always on since
    static const char* const kOn[] = { "hud-lanes", "nav-street-name", "decoder.screennav" };
    for (size_t i = 0; i < 3; ++i) host::put(std::string(host::kPkg) + kOn[i], "");
    for (size_t i = 0; s.files[i]; ++i) {
        const std::string f = s.files[i];
        host::put(host::kPkg + f.substr(0, f.find('=')), f.substr(f.find('=') + 1));
    }
    host::g_out = fopen(out.c_str(), "w");
    if (!host::g_out) { perror(out.c_str()); return 2; }
    host::buildScript(brief);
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
    long lines = 0, polys = 0, badPolys = 0, texts = 0, shows = 0, hides = 0, strayPolys = 0;
    bool sawEnd = false;
    // a plain 6WA's near roundabout: BMW's own (its ring's red, fill colour 02) for Waze's picture with the way out,
    // ours (grey arcs, the number in the middle: no red) for one with its exit's number
    std::set<std::string> redPicture, redNumbered;
    const unsigned area = !strcmp(s.args[0], "--6wb") ? 0x17 : 0x01;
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
    if (shapes && (!strcmp(s.name, "6wa") || !strcmp(s.name, "6wa-hud05"))) {
        check(who + ": near, a roundabout's picture with the way out is BMW's, for each of the three ways", redPicture.size() == 3);
        check(who + ": near, a roundabout with its exit's number stays our ring", redNumbered.empty());
    }
}

int main(int argc, char** argv) {
    if (argc == 4 || argc == 5) {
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
            unlink(out);
        }
    printf("%d checks, %d failed\n", g_n, g_bad);
    return g_bad ? 1 : 0;
}
