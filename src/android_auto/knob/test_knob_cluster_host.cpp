// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 the NBT Android Auto contributors
//
// Host test of nbt_knob's lists in the instrument cluster: the whole program with its MOST client, on a stand-in for
// the DSI library, 5 times as fast, and a stand-in for the cluster and iDrive. The cluster shows the list it got last.
// iDrive sends its own (empty) list 100 ms after each step or push of the roller and closes it 3.5 s later, which takes
// ours off the cluster too; it tells us about its lists only once we asked it for that at its own device number (201E
// here, as the car of 2026-12-25).
//   in a container, as it uses /fs/ram3 and the package folder:
//   g++ -std=gnu++0x -w -fpermissive -I. -Iref test_knob_cluster_host.cpp ref/most/client.cpp
//       $(ls ref/car/*.cpp | grep -v test) -lpthread -ldl -o /tmp/kc && /tmp/kc
#include <pthread.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
enum { kFast = 5 };
static int fastClock(int, struct timespec* t) {
    struct timespec r;
    clock_gettime(CLOCK_MONOTONIC, &r);
    const long long us = (r.tv_sec * 1000000LL + r.tv_nsec / 1000) * kFast;
    t->tv_sec = us / 1000000;
    t->tv_nsec = us % 1000000 * 1000;
    return 0;
}
static int fastSleep(unsigned us) { return usleep(us / kFast + 1); }
#define clock_gettime fastClock
#define usleep fastSleep
#define main knob_main
#include "nbt_knob.cpp"
#undef main
using namespace std;

enum { kHmi = 0x201E, kUs = 0x2100, kCluster = 0x0101 };

// ---- the cluster: whose list it shows, and our full lists and messages counted ----
enum Owner { kNobody, kOurs, kIdrive };
static pthread_mutex_t g_clMx = PTHREAD_MUTEX_INITIALIZER;
static Owner g_owner = kNobody;
static int g_shows = 0, g_closes = 0;   // our lists shown whole (C01 with a format) / closed
static string g_text;                   // the rows of our latest list, "|" between them
static bool g_answers = false;          // iDrive hears us
static bool g_asked = false;            // ... and we asked it, at its number

// ---- the DSI library: one thread, as in the car, that every callback comes on ----
static nbt::DsiClient* g_dsi = NULL;
static nbt::DsiClient::AttachedCb g_onAttached;
static nbt::DsiClient::DataCb g_onData;
static void* g_user;
struct Event { int what; uint32_t id; vector<uint8_t> p; };   // what: 0 data, 1 attached
static vector<Event> g_events;
static pthread_mutex_t g_eventsMx = PTHREAD_MUTEX_INITIALIZER;
static void event(int what, uint32_t id = 0, const vector<uint8_t>& p = vector<uint8_t>()) {
    Event e; e.what = what; e.id = id; e.p = p;
    pthread_mutex_lock(&g_eventsMx); g_events.push_back(e); pthread_mutex_unlock(&g_eventsMx);
}
static void* dsiThread(void*) {
    for (;; fastSleep(2000)) {
        for (;;) {
            Event e;
            pthread_mutex_lock(&g_eventsMx);
            const bool some = !g_events.empty();
            if (some) { e = g_events[0]; g_events.erase(g_events.begin()); }
            pthread_mutex_unlock(&g_eventsMx);
            if (!some) break;
            if (e.what == 1) g_onAttached(g_dsi, g_user);
            else g_onData(g_dsi, 0, e.id, 0, &e.p[0], (uint32_t)e.p.size(), g_user);
        }
    }
    return NULL;
}
static void toUs(uint16_t src, uint16_t dst, uint8_t fblock, uint8_t inst, uint16_t fkt, const uint8_t* d, unsigned n) {
    nbt::most::Msg m;
    m.txType = 0; m.varTag = 2; m.varVal = 0; m.dst = dst; m.src = src; m.fblock = fblock; m.inst = inst; m.fkt = fkt;
    m.opType = 0xC; m.hdrTag = 0;
    m.data.assign(d, d + n);
    event(0, nbt::most::kInfoMessage, nbt::most::buildMessage(m));
}
// iDrive's notification of its list, the three messages of one: empty content, position, info (format 01 up, 00 closed)
static void idriveTells(uint8_t format) {
    if (!g_asked) return;
    const vector<uint8_t> c = kombi::content(0x42, vector<kombi::Row>()), at = kombi::position(0x42, 0, 0, 0);
    const uint8_t d[2] = { 0x42, format };
    toUs(kHmi, kUs, 0xCA, 0, kombi::kContent, &c[0], (unsigned)c.size());
    toUs(kHmi, kUs, 0xCA, 0, kombi::kPosition, &at[0], (unsigned)at.size());
    toUs(kHmi, kUs, 0xCA, 0, kombi::kInfo, d, 2);
}
// what we send
static void sentByUs(const uint8_t* p, size_t n) {
    nbt::most::View m;
    if (!nbt::most::parseView(p, n, m) || m.fblock != 0xCA) return;
    pthread_mutex_lock(&g_clMx);
    if (m.dst == kCluster && m.fkt == kombi::kInfo && m.len >= 2) {
        if (m.data[1]) { g_owner = kOurs; ++g_shows; }
        else { g_owner = kNobody; ++g_closes; }
    }
    if (m.dst == kCluster && m.fkt == kombi::kContent) {
        g_text.clear();
        for (size_t i = 3; i + 7 <= m.len && !(m.data[i] == 0xFF && m.data[i + 1] == 0xFF); ) {
            for (i += 7; i + 2 <= m.len && (m.data[i] || m.data[i + 1]); i += 2) g_text += (char)m.data[i + 1];
            i += 3;
            g_text += '|';
        }
    }
    const bool subscribe = m.fkt == 0x001 && m.dst == kHmi && m.len == 3 && m.data[0] == 0;
    pthread_mutex_unlock(&g_clMx);
    if (subscribe && g_answers && !g_asked) {
        g_asked = true;
        idriveTells(0);   // the state of its lists at once
    }
}
namespace nbt {
DsiClient::DsiClient() : attachedCb_(NULL), dataCb_(NULL), detachedCb_(NULL), user_(NULL) {}
bool DsiClient::open(const char* iface, const char*, int, int) {
    if (string(iface) != nbt::most::kServerInterface) return false;
    g_dsi = this; g_onAttached = attachedCb_; g_onData = dataCb_; g_user = user_;
    return true;
}
void DsiClient::setCallbacks(AttachedCb a, DataCb d, void* u) { attachedCb_ = a; dataCb_ = d; user_ = u; }
bool DsiClient::sendRequest(uint32_t id, const vector<uint8_t>& p) {
    if (id == nbt::most::kReqRegisterClient) {
        vector<uint8_t> r;
        nbt::most::putLe32(r, 33u);
        nbt::most::putLe16(r, kUs);
        event(0, nbt::most::kInfoClientResponse, r);
    }
    if (id == nbt::most::kReqProcessMessage && p.size() > 4) sentByUs(&p[4], p.size() - 4);
    return true;
}
bool DsiClient::setNotification(uint32_t) { return true; }
bool DsiClient::sendStream(uint32_t, uint32_t, const vector<uint8_t>&, uint32_t) { return true; }
void DsiClient::putU32(vector<uint8_t>&, uint32_t) {}
void DsiClient::putString(vector<uint8_t>&, const char*) {}
}

// ---- time, iDrive's own list, the wheel ----
static long long g_idriveShowAt = 0, g_idriveCloseAt = 0;
static bool g_idriveSilent = false;   // the one-list hook: iDrive opens no list and sends nothing at all
static void pass(int ms) {
    const long long end = nowMs() + ms;
    while (nowMs() < end) {
        const long long now = nowMs();
        if (g_idriveShowAt && now >= g_idriveShowAt) {
            g_idriveShowAt = 0;
            pthread_mutex_lock(&g_clMx); g_owner = kIdrive; pthread_mutex_unlock(&g_clMx);
            idriveTells(1);
        }
        if (g_idriveCloseAt && now >= g_idriveCloseAt) {
            g_idriveCloseAt = 0;
            pthread_mutex_lock(&g_clMx); g_owner = kNobody; pthread_mutex_unlock(&g_clMx);   // it clears ours too
            idriveTells(0);
        }
        fastSleep(5000);
    }
}
static void wheel(uint16_t fkt, uint8_t v) { toUs(kCluster, kUs, 0x15, 0x02, fkt, &v, 1); }
static void idriveToo() { if (g_idriveSilent) return; g_idriveShowAt = nowMs() + 100; g_idriveCloseAt = nowMs() + 3500; }
static void step(bool down) { wheel(0xC30, down ? 0x7e : 0x80); idriveToo(); }
static void push() { wheel(0xC31, 1); pass(60); wheel(0xC31, 0); idriveToo(); }

static int shows() { pthread_mutex_lock(&g_clMx); const int n = g_shows; pthread_mutex_unlock(&g_clMx); return n; }
static int closes() { pthread_mutex_lock(&g_clMx); const int n = g_closes; pthread_mutex_unlock(&g_clMx); return n; }
static Owner owner() { pthread_mutex_lock(&g_clMx); const Owner o = g_owner; pthread_mutex_unlock(&g_clMx); return o; }
static string text() { pthread_mutex_lock(&g_clMx); const string t = g_text; pthread_mutex_unlock(&g_clMx); return t; }
static int g_fails = 0, g_checks = 0;
static const char* g_case = "";
static void check(const char* what, bool ok) {
    ++g_checks;
    if (!ok) { ++g_fails; fprintf(stderr, "FAIL %s: %s (cluster: %d, rows %s)\n", g_case, what, (int)owner(), text().c_str()); }
}

static void put(const char* path, const string& s) {
    const string tmp = string(path) + ".t";
    if (FILE* f = fopen(tmp.c_str(), "w")) { fwrite(s.data(), 1, s.size(), f); fclose(f); rename(tmp.c_str(), path); }
}
static void nowPlaying(int index) {
    char b[80];
    snprintf(b, sizeof(b), "Song %d\nArtist\n%d 25\n", index, index);
    put("/fs/ram3/nbt-cp-nowplaying", b);
}
static void queueFile(unsigned list) {
    char b[1200];
    size_t n = snprintf(b, sizeof(b), "%u 0 25 25\n", list);
    for (int i = 0; i < 25; ++i) n += snprintf(b + n, sizeof(b) - n, "Song %d\n", i);
    put("/fs/ram3/nbt-cp-queue", string(b, n));
}
// what nbt_knob has written to its log so far
static bool logged(const char* what) {
    fflush(stdout);
    string s;
    if (FILE* f = fopen("/tmp/knob-cluster.log", "r")) {
        char b[4096];
        size_t n;
        while ((n = fread(b, 1, sizeof(b), f)) > 0) s.append(b, n);
        fclose(f);
    }
    return s.find(what) != string::npos;
}
static void* knob(void*) { char n[] = "nbt_knob"; char* a[] = {n, NULL}; knob_main(1, a); return NULL; }

static void start(bool answers) {
    pthread_t t;
    g_answers = answers;
    system("mkdir -p /fs/ram3/nbt-aa-native /var/opt/hmi/data/rw/NbtAndroidAutoRT; rm -f /fs/ram3/nbt-cp-* "
           "/fs/ram3/nbt-aa-* 2>/dev/null; "
           "rm -f /fs/ram3/nbt-aa-native/input.fifo; mkfifo /fs/ram3/nbt-aa-native/input.fifo");
    freopen(answers ? "/tmp/knob-cluster-answers.log" : "/tmp/knob-cluster.log", "a", stdout);
    put("/fs/ram3/nbt-aa-state", "state=running\nkind=carplay\n");
    nowPlaying(6);
    pthread_create(&t, NULL, &knob, NULL);
    pthread_create(&t, NULL, &dsiThread, NULL);
    pass(500);
    event(1);
    pass(3000);
}

// one key with a list up: ours is on top again soon after iDrive's, once, and stays so until iDrive's close
static void one(const char* what, void (*key)()) {
    const int n = shows();
    key();
    pass(700);
    check(what, owner() == kOurs);
    pass(1500);
    check("... sent again once, not more", shows() - n == 1);
}
static void down() { step(true); }
static void up() { step(false); }

// iDrive never tells us about its lists (the car of 2026-12-25)
static void unheard() {
    g_case = "unheard, track list";
    step(true);
    pass(700);
    check("a step opens it, over iDrive's", owner() == kOurs && text().find("Song 6") != string::npos);
    one("a second step: over iDrive's again", up);
    one("a third step: over iDrive's again", up);
    one("a push on the title: over iDrive's again", push);

    const int n = shows();
    pass(3000);   // iDrive closed its own 3.5 s after the last key, ours with it: no blinking back (discussion 58)
    check("nothing sent after iDrive's close", shows() == n && owner() == kNobody);

    pass(10000);   // ours has timed out
    g_case = "unheard, push";
    push();
    pass(700);
    check("a push with none open: over iDrive's", owner() == kOurs);

    g_case = "unheard, fast turning";
    const int m = shows();
    int back = 0;
    for (int i = 0; i < 8; ++i) { step(i & 1); pass(160); back += shows() - m > back; }
    check("ours comes back while the roller turns", back >= 2);
    pass(700);
    check("and is on top when it rests", owner() == kOurs);
    check("never more than once a step", shows() - m <= 8);

    pass(15000);
    g_case = "unheard, song list";
    queueFile(5);
    step(true);
    pass(700);
    check("a step opens the queue, over iDrive's", owner() == kOurs && text().find("Song 8|") != string::npos);
    one("a second step: over iDrive's again", down);
}

// with the queue there is one list: a push opens it too, on the song playing, and the next push there plays / pauses
static void oneList() {
    g_case = "queue, push";
    queueFile(5);
    push();
    pass(700);
    check("a push with none open opens the queue", owner() == kOurs && text().find("Song 8|") != string::npos);
    const int n = shows();
    push();
    pass(700);
    check("a second push: play / pause, nothing chosen", owner() == kOurs && text().find("Song 8|") != string::npos &&
                                                             access("/fs/ram3/nbt-cp-song", F_OK) != 0 && shows() > n);
    push();
    pass(700);
    check("a push some time later: play / pause again, not from the beginning", access("/fs/ram3/nbt-cp-song", F_OK) != 0);
    pass(300);
    push();
    push();
    pass(700);
    string again;
    if (FILE* f = fopen("/fs/ram3/nbt-cp-song", "r")) { char b[40] = ""; if (fgets(b, sizeof(b), f)) again = b; fclose(f); }
    check("two quick pushes on the song playing: it is chosen again, and Play", again == "6 5\n" &&
                                                             logged("song 7 of 25, from its beginning") && logged("CLUSTER_PLAY K 126 1"));
    unlink("/fs/ram3/nbt-cp-song");
    step(true);
    pass(700);
    put("/fs/ram3/nbt-cp-queue-wait", "");   // the queue changes: the list stays, a choice goes nowhere
    push();
    pass(700);
    check("while the queue changes: no choice", access("/fs/ram3/nbt-cp-song", F_OK) != 0 && owner() == kOurs &&
                                                    text().find("Song 8|") != string::npos);
    unlink("/fs/ram3/nbt-cp-queue-wait");
    put("/fs/ram3/nbt-cp-nowplaying", "Song 6\nArtist\n-1 25\n");   // (holds songPoll back from drawing ...)
    queueFile(6);                                                 // ... a new list, not on screen yet
    push();
    pass(700);
    check("a list not drawn yet: no choice from the rows of the one before", access("/fs/ram3/nbt-cp-song", F_OK) != 0);
    queueFile(5);
    nowPlaying(6);
    push();
    pass(700);
    check("a push on another song chooses it", access("/fs/ram3/nbt-cp-song", F_OK) == 0);
    pass(12000);
    unlink("/fs/ram3/nbt-cp-song");
    string big = "7 0 500 500\n";   // the most nbt_carplay writes: 500 songs of 72 bytes
    for (int i = 0; i < 500; ++i) {
        char b[80];
        snprintf(b, sizeof(b), "Track %03d %-62s\n", i, "x");
        big += b;
    }
    put("/fs/ram3/nbt-cp-queue", big);
    put("/fs/ram3/nbt-cp-nowplaying", "Track 495\nArtist\n495 500\n");
    push();
    pass(700);
    check("500 songs with long titles are read to the end", owner() == kOurs && text().find("Track 495") != string::npos &&
                                                               text().find("Track 499") != string::npos);
    queueFile(5);
    nowPlaying(6);
    pass(12000);
    put("/fs/ram3/nbt-cp-queue-wait", "");
    push();
    pass(700);
    check("none is opened while it changes: the track list", text().find("|Song 6") == 0);
    unlink("/fs/ram3/nbt-cp-queue-wait");
    pass(12000);
    unlink("/fs/ram3/nbt-cp-queue");
    g_case = "no queue, push";
    push();
    pass(700);
    check("without a queue: next / title / previous as ever", owner() == kOurs && text().find("|Song 6") == 0);
    check("the log says why the push did nothing", logged("push on a song while the queue changes: nothing"));

    g_case = "the queue comes while the track list is up";
    pass(12000);
    step(true);
    pass(700);
    check("a step: the track list", owner() == kOurs && text().find("|Song 6") == 0);
    const int before = shows();
    put("/fs/ram3/nbt-cp-queue-wait", "");
    queueFile(5);
    pass(700);
    check("a queue that may not fit yet: not shown", shows() == before && text().find("|Song 6") == 0);
    unlink("/fs/ram3/nbt-cp-queue-wait");
    pass(500);
    check("then the songs, at once and once", shows() == before + 1 && owner() == kOurs && text().find("Song 8|") != string::npos);
    pass(700);
    check("... and not again", shows() == before + 1);
    step(true);
    pass(60);
    push();
    pass(700);
    check("a song is chosen from it", access("/fs/ram3/nbt-cp-song", F_OK) == 0);
    unlink("/fs/ram3/nbt-cp-song");
    pass(12000);
    unlink("/fs/ram3/nbt-cp-queue");
}

// iDrive answers at its number: ours goes again over each of its lists, nothing more, and closes with its
static void heard() {
    g_case = "heard";
    pass(1000);
    check("asked at iDrive's number (201E)", g_asked);
    step(true);
    pass(700);
    check("a step opens the list, over iDrive's", owner() == kOurs);
    one("a second step: over iDrive's again", up);
    one("a third step: over iDrive's again", up);
    const int n = shows(), c = closes();
    pass(3000);
    check("closed with iDrive's, once, not sent back", shows() == n && closes() == c + 1 && owner() == kNobody);
}

// iDrive heard, with the queue: its list closes 3.5 s after a key while the driver still reads ours. Ours comes back
// once and stays for its own 10 s; a second close without a key ends it
static void heardSongs() {
    g_case = "heard, song list";
    queueFile(5);
    step(true);
    pass(700);
    check("a step opens the queue, over iDrive's", owner() == kOurs && text().find("Song 8|") != string::npos);
    one("a second step: over iDrive's again", down);
    int n = shows(), c = closes();
    pass(3000);   // 5.2 s after the key: iDrive's close came at 3.5 s
    check("still up after iDrive's close", owner() == kOurs && closes() == c);
    check("... brought back once", shows() - n == 1);
    pass(3500);   // 8.7 s
    check("... and nothing more until its time", owner() == kOurs && shows() - n == 1 && closes() == c);
    pass(2500);   // 11.2 s
    check("closed by its own time", owner() == kNobody && closes() == c + 1 && shows() - n == 1);

    step(true);
    pass(700);
    pass(3500);
    n = shows();
    step(true);   // a key: once more after the next close
    pass(700);
    pass(3500);
    check("a key later: back after that close again", owner() == kOurs && shows() - n == 2);

    n = shows();
    c = closes();
    idriveTells(1);   // iDrive brings its list up by itself (no key) ...
    pthread_mutex_lock(&g_clMx); g_owner = kIdrive; pthread_mutex_unlock(&g_clMx);
    pass(500);
    check("its list without a key: ours over it", owner() == kOurs && shows() - n == 1);
    pthread_mutex_lock(&g_clMx); g_owner = kNobody; pthread_mutex_unlock(&g_clMx);
    idriveTells(0);   // ... and closes it
    pass(1500);
    check("a second close without a key: ends it, no blinking on", owner() == kNobody && shows() - n == 1 && closes() == c + 1);
    unlink("/fs/ram3/nbt-cp-queue");
}

// the one-list hook: iDrive opens no list and sends nothing at all, so the lists close by their own time -- the track
// list 5 s after the last action, the song list its 10 s. This is the closing the car gets once HmiMain3D is silent.
static void silent() {
    g_case = "silent";
    g_idriveSilent = true;
    step(true);                                  // the track list, no iDrive around
    pass(700);
    check("a step opens the track list", owner() == kOurs && text().find("Song 6") != string::npos);
    pass(3000);                                  // 3.7 s: its 5 s are not up yet
    check("the track list is still up at 3.7 s", owner() == kOurs);
    pass(2000);                                  // 5.7 s
    check("the track list closed by its own time", owner() == kNobody);
    put("/var/opt/hmi/data/rw/NbtAndroidAutoRT/song-list", "");
    queueFile(5);
    step(true);                                  // the song list
    pass(700);
    check("a step opens the queue", owner() == kOurs && text().find("Song 8|") != string::npos);
    pass(8000);                                  // 8.7 s: its 10 s are not up yet
    check("the song list is still up at 8.7 s", owner() == kOurs);
    pass(2500);                                  // 11.2 s after it opened
    check("the song list closed by its own time", owner() == kNobody);
}

// no list open: the cluster gets each new title all the same, without a list opening (keepTitle)
static bool has(const char* t) { return text().find(t) != string::npos; }
static void closedTitle() {
    g_case = "title, no list open";
    g_idriveSilent = true;
    g_lastSource = (int)g_auxSource;
    const int n = shows();
    nowPlaying(7);
    pass(2500);
    check("a new title goes to the cluster, no list opens", has("Song 7") && shows() == n && owner() == kNobody);
    put("/fs/ram3/nbt-aa-call", "");
    pass(1000);
    nowPlaying(8);
    pass(3000);
    check("a call on the car's telephone: nothing", !has("Song 8"));
    unlink("/fs/ram3/nbt-aa-call");
    pass(3000);
    check("the call over: the title there now", has("Song 8") && shows() == n);
    queueFile(5);
    nowPlaying(9);
    pass(3000);
    check("CarPlay's queue there: nothing", !has("Song 9"));
    unlink("/fs/ram3/nbt-cp-queue");
    pass(2000);
    check("no queue any more: the title", has("Song 9") && shows() == n);
    step(false);   // up: the track list, the focus on next
    pass(700);
    push();
    pass(700);
    check("next in the list: ... until the new title", has("...") && !has("Song 9") && owner() == kOurs);
    nowPlaying(10);
    pass(700);
    check("... and then that", has("Song 10") && owner() == kOurs);
}

// the main audio source, as the audio master's table says it: none for a moment, then the new one
static void source(int s) {
    const uint8_t none[2] = { 0, 0 }, one[5] = { 0, 0, 0, (uint8_t)s, 0 };
    nbt::most::View m;
    memset(&m, 0, sizeof(m)); m.fkt = 0xC03;
    m.data = none; m.len = 2;
    onSource(m, NULL);
    pass(280);
    m.data = one; m.len = 5;
    onSource(m, NULL);
}
// iDrive's own list for a source, without a key
static void idriveList(bool up) {
    pthread_mutex_lock(&g_clMx); g_owner = up ? kIdrive : kNobody; pthread_mutex_unlock(&g_clMx);
    idriveTells(up);
}
// MODE: the radio and back (JoelOnTheNet, discussion 495)
static void modeKey() {
    g_case = "MODE";
    g_idriveSilent = true;
    pass(1000);
    source((int)g_auxSource);
    pass(1500);
    check("our source at the start: no line", owner() == kNobody && shows() == 0);
    idriveList(true);
    pass(450);
    source(0x01);
    pass(1500);
    check("the radio: iDrive's list, nothing of ours", owner() == kIdrive && shows() == 0);
    idriveList(false);
    pass(3000);
    source((int)g_auxSource);
    pass(200);
    check("back: one line names CarPlay, at once", owner() == kOurs && text() == "CarPlay|" && shows() == 1);
    pass(2200);
    check("... sent once", shows() == 1);
    pass(2000);
    check("... gone after 3 s", owner() == kNobody && closes() == 1 && shows() == 1);

    idriveList(true); pass(450); source(0x01); pass(4000); idriveList(false); pass(1000);
    source((int)g_auxSource);
    pass(900);
    check("again: the line again", owner() == kOurs && shows() == 2);
    idriveList(true); pass(450); source(0x01);   // MODE goes on while the line is up
    pass(3500);
    check("MODE on while it is up: iDrive's list stays, ours neither over it nor closing it",
          owner() == kIdrive && shows() == 2 && closes() == 1);
    idriveList(false); pass(1000);

    source(0x01); pass(4000);
    source((int)g_auxSource); pass(900);
    source(0x01);                                // ... to a source iDrive sends no list for
    pass(3500);
    check("... with no list of iDrive's the line still goes", owner() == kNobody && shows() == 3 && closes() == 2);
    pass(1000);

    idriveList(true); pass(400);                 // a car where iDrive names our source too
    source((int)g_auxSource);
    pass(1500);
    check("iDrive's own list for our source: nothing of ours", owner() == kIdrive && shows() == 3);
    idriveList(false); pass(1000);

    source(0x01); pass(2000);
    put("/fs/ram3/nbt-aa-call", "");
    source((int)g_auxSource);
    pass(1500);
    check("a call on the car's telephone: nothing", shows() == 3);
    unlink("/fs/ram3/nbt-aa-call");
    pass(2000);
    check("... nor after it", shows() == 3);

    source(0x01); pass(2000);
    g_ourSourceRequestMs = nowMs();
    source((int)g_auxSource);
    pass(1500);
    check("our own switch, not the driver's: nothing", shows() == 3);

    source(0x01); pass(4000);
    source((int)g_auxSource);
    pass(900);
    step(true);
    pass(700);
    check("a turn while the line is up: the track list", owner() == kOurs && text().find("|Song 6") == 0);
    pass(6000);
    source(0x01); pass(4000);
    put("/fs/ram3/nbt-aa-state", "state=running\nkind=androidauto\n");
    source((int)g_auxSource);
    pass(900);
    check("Android Auto is named too", owner() == kOurs && text() == "Android Auto|");
}

int main() {
    int bad = 0;
    for (int mode = 0; mode < 7; ++mode) {
        fflush(stderr);
        const pid_t p = fork();
        if (!p) {
            start(mode == 1 || mode == 3 || mode >= 5);
            if (mode == 6) modeKey();
            else if (mode == 3) heardSongs();
            else if (mode == 5) closedTitle();
            else if (mode == 4) silent();
            else if (mode == 1) heard();
            else if (mode == 2) oneList();
            else unheard();
            static const char* const names[] = { "iDrive not heard", "iDrive heard", "one list", "heard, song list",
                                                 "silent, by time", "title, no list open", "MODE" };
            fprintf(stderr, "%s: %d checks, %d failed\n", names[mode], g_checks, g_fails);
            _exit(g_fails != 0);
        }
        int st = 0;
        waitpid(p, &st, 0);
        bad |= !WIFEXITED(st) || WEXITSTATUS(st);
    }
    fprintf(stderr, bad ? "FAILED\n" : "all passed\n");
    return bad;
}
