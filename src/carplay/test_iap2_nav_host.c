/* nbt_carplay host test: the iPhone's manoeuvres in nav.state (cp_iap2.c manoeuvre / route_guidance -> nav_write).
 * SPDX-License-Identifier: GPL-3.0-only
 *
 *   gcc -std=gnu99 -Wall -Wextra -Isrc/carplay src/carplay/test_iap2_nav_host.c -o test_nav
 *   mkdir -p /tmp/nbt-tests && ./test_nav        (exit 0 = every check passed)
 *
 * The off-ramps 8 / 22 / 23 become Android Auto's off-ramps (21 left, 22 right), not on-ramps; a U-turn turns to the
 * driving side's (5202's 8: 1 = left-hand traffic), whatever its angle's sign; a ring in left-hand traffic is clockwise
 * (32) with nav.state's angle 180 + the iPhone's, and keeps its other roads. Right-hand traffic without the driving side
 * stays as it was. A slot used again by a later manoeuvre forgets the old one's angle and side. The indices of manoeuvres
 * and lane pictures count up over the whole route, past the slots there are (issue 249, BugTan: no arrows from 64 on).
 * A manoeuvre named before it came shows no arrow, then at once its own; a route shows nothing before its first one
 * came (discussion 445: a distance without an arrow for 4 to 8 s); a route's end forgets its manoeuvres; a message
 * without a type takes nothing away; a whole route sent ahead fits (issue 249, BugTan's five cases). The tunnel an iPhone
 * leaves unused ends after 60 s without taking the Bluetooth link's arrow along (PR 304, tofandao-stack); that link's
 * own end takes it then. The playback state 0 that begins each link is no pause.
 */
#define NAV_STATE "/tmp/nbt-tests/iap2_nav.state"
#include "cp_iap2.c"

struct cp_options g_opt;
volatile int g_stop;
void say(const char* fmt, ...) { (void)fmt; }
void hexdump(const char* w, const void* b, unsigned n) { (void)w; (void)b; (void)n; }
void cp_step(int rank, const char* fmt, ...) { (void)rank; (void)fmt; }
static long long g_now;
long long ms_now(void) { return g_now; }
void put16(unsigned char* p, unsigned v) { p[0] = (unsigned char)(v >> 8); p[1] = (unsigned char)v; }
void put32(unsigned char* p, unsigned v) { put16(p, v >> 16); put16(p + 2, v & 0xffff); }
unsigned get16(const unsigned char* p) { return (unsigned)p[0] << 8 | p[1]; }
unsigned get32(const unsigned char* p) { return get16(p) << 16 | get16(p + 2); }
int file_write(const char* path, const void* d, unsigned n) { (void)path; (void)d; (void)n; return -1; }
int file_read(const char* path, void* buf, unsigned size) { (void)path; (void)buf; (void)size; return -1; }
void flag_set(const char* path, const char* text) { (void)path; (void)text; }
void flag_clear(const char* path) { (void)path; }
void cp_reached(int step) { (void)step; }
int usb_gone(void) { return 0; }
int acp_cert(const unsigned char** cert, unsigned* n) { (void)cert; (void)n; return -1; }
int acp_sign(const unsigned char* c, unsigned cl, unsigned char* s, unsigned* sl) { (void)c; (void)cl; (void)s; (void)sl; return -1; }
int airplay_sessions(void) { return 0; }
void airplay_tunnel_ready(void) {}
int airplay_event_backlog(void) { return 0; }   /* the iPhone answers at once here */
void audio_call_state(int on) { (void)on; }
static char g_played[16];
void audio_set_playing(int playing) { strcat(g_played, playing ? "1" : "0"); }
void audio_track_changed(void) {}
void input_media_key(unsigned code) { (void)code; }
unsigned location_due(const char* link, struct loc_link* k, char out[LOC_MAX][LOC_SENTENCE]) { (void)link; (void)k; (void)out; return 0; }
int location_enabled(void) { return 0; }
int location_offers(void) { return 0; }
void location_request(struct loc_link* k, unsigned kinds) { (void)k; (void)kinds; }
int location_wait(const struct loc_link* k, int max_ms) { (void)k; return max_ms; }
void mdns_reannounce(void) {}
void tel_call_state(int status, int direction, const unsigned char* uuid, unsigned uuid_n) { (void)status; (void)direction; (void)uuid; (void)uuid_n; }
void wifi_link_ask(void) {}
void wifi_link_session(int on) { (void)on; }
long long wifi_link_heard_ms(void) { return 0; }
long long wifi_link_lease_ms(void) { return 0; }

static int g_failed, g_checks;
static unsigned char g_msg[256];
static unsigned g_len;
static int g_fresh = 1;   /* 0: the next manoeuvre goes into the slot as the last one left it */
static const char *g_road = "";   /* the next manoeuvres' street */

static void add(unsigned id, const unsigned char* d, unsigned n) { g_len = prm(g_msg, g_len, id, d, n); }
static void add16(unsigned id, int v) { unsigned char b[2]; put16(b, (unsigned)v & 0xffff); add(id, b, 2); }

/* one 5202 (no angle / side when NONE) */
#define NONE 9999
static void turn(int index, int type, int angle, int side)
{
    unsigned char b[1] = {(unsigned char)type};
    g_len = 0;
    add16(1, index);
    add(3, b, 1);
    if (angle != NONE)
        add16(11, angle);
    if (side != NONE) {
        b[0] = (unsigned char)side;
        add(8, b, 1);
    }
    add16(10, -90);   /* the junction's other roads */
    add16(10, 90);
    if (*g_road)
        add(4, (const unsigned char*)g_road, (unsigned)strlen(g_road) + 1);
    manoeuvre(g_msg, g_len);
}

/* a 5201 with the state alone */
static void state(int s)
{
    const unsigned char b[1] = {(unsigned char)s};
    g_len = 0;
    add(1, b, 1);
    route_guidance(g_msg, g_len);
}

/* a 5201 guiding to cur, then next, with this lane picture */
static void guide(int cur, int next, int lane)
{
    unsigned char b[4] = {1, 0, 0, 0};
    g_len = 0;
    add(1, b, 1);
    add(18, b, 1);
    put32(b, 300);
    add(10, b, 4);
    put16(b, (unsigned)cur);
    put16(b + 2, (unsigned)next);
    add(13, b, 4);
    add16(16, lane);
    route_guidance(g_msg, g_len);
}

/* a 5204: one lane, to be taken, at this angle */
static void lane(int index, int angle)
{
    static const unsigned char take[1] = {2};
    unsigned char g[16], b[2];
    unsigned n = prm(g, 0, 1, take, 1);
    put16(b, (unsigned)angle & 0xffff);
    n = prm(g, n, 3, b, 2);
    g_len = 0;
    add16(1, index);
    add(2, g, n);
    lane_guidance(g_msg, g_len);
}

/* nav.state's line key= */
static void expect(const char* what, const char* key, const char* want)
{
    char got[512] = "", line[128];
    FILE* f;
    if ((f = fopen(NAV_STATE, "r")) != 0) {
        while (fgets(line, sizeof(line), f))
            if (!strncmp(line, key, strlen(key)) && line[strlen(key)] == '=')
                snprintf(got, sizeof(got), "%s", line + strlen(key) + 1);
        fclose(f);
    }
    got[strcspn(got, "\n")] = 0;
    ++g_checks;
    if (strcmp(got, want)) {
        printf("FAIL %s: %s=%s, want %s\n", what, key, got, want);
        g_failed = 1;
    }
}

/* a manoeuvre and the guidance to it */
static void check(const char* what, int type, int angle, int side, const char* key, const char* want)
{
    if (g_fresh)
        memset(&g_man, 0, sizeof(g_man));   /* a fresh route */
    g_fresh = 1;
    turn(0, type, angle, side);
    guide(0, 1, 0);
    expect(what, key, want);
}

/* a tunnel in which the iPhone says nothing: 61 s, or until the session's end */
static int silent_write(void* ctx, const unsigned char* b, unsigned n) { (void)ctx; (void)b; (void)n; return 0; }
static int silent_read(void* ctx, unsigned char* b, unsigned n, unsigned ms)
{
    (void)b; (void)n; (void)ms;
    g_now += 61000;
    return *(int*)ctx;
}

/* the link over Bluetooth: beside it such a tunnel for 60 s, then its own end */
static int bluetooth_read(void* ctx, unsigned char* b, unsigned n, unsigned ms)
{
    static const struct iap2_carplay cp;
    int ret = 0;
    const struct iap2_io io = {silent_write, silent_read, &ret};
    (void)ctx; (void)b; (void)n; (void)ms;
    iap2_run(&io, &cp, IAP2_TUNNEL);
    expect("the unused tunnel over after 60 s, Bluetooth goes on", "road", "R1");
    return -1;
}

int main(void)
{
    static const int far[] = {63, 64, 65, 200, 65535};
    unsigned i;
    char what[80];
    /* right-hand traffic as before: U-turn left, rings counter-clockwise (180 - angle), with their other roads */
    check("U-turn, right-hand traffic", 4, -180, 0, "type", "11");
    check("U-turn, no angle, no side", 4, NONE, NONE, "type", "11");
    check("ring exit 2 to the right", 29, 90, NONE, "type", "34");
    check("ring exit 2 to the right: angle", 29, 90, NONE, "angle", "90");
    check("ring exit 2 to the right: other roads", 29, 90, NONE, "exits", "270,90");
    check("ring exit 2 to the right: its number", 29, 90, NONE, "exitno", "2");
    check("ring exit 19: its number", 46, 90, NONE, "exitno", "19");
    check("a roundabout without an exit (type 6): no number", 6, 90, NONE, "exitno", "0");
    check("a left turn: no number", 1, -90, NONE, "exitno", "0");
    /* PR 133 (Yandex): a ring's exit without an angle: its number, no angle (nbt_cluster draws the number, no guess) */
    check("ring exit 3 without an angle: its number", 30, NONE, NONE, "exitno", "3");
    check("ring exit 3 without an angle: has_angle 0", 30, NONE, NONE, "has_angle", "0");
    check("left turn", 1, -90, NONE, "type", "7");
    /* off-ramps: Android Auto's off-ramp codes, not its on-ramps 13 / 14 */
    check("highway off-ramp left (22)", 22, NONE, NONE, "type", "21");
    check("highway off-ramp right (23)", 23, NONE, NONE, "type", "22");
    check("off-ramp (8) with an angle to the left", 8, -30, NONE, "type", "21");
    check("off-ramp (8) with an angle to the right", 8, 30, NONE, "type", "22");
    check("off-ramp (8) without angle, right-hand traffic", 8, NONE, 0, "type", "22");
    check("off-ramp (8) without angle, left-hand traffic", 8, NONE, 1, "type", "21");
    /* left-hand traffic: U-turn right, rings clockwise (180 + angle, cluster_arrows.hpp), other roads kept */
    check("U-turn, left-hand traffic", 4, 180, 1, "type", "12");
    check("U-turn, left-hand traffic, no angle", 4, NONE, 1, "type", "12");
    check("U-turn when possible, right-hand traffic, an angle to the right", 26, 170, NONE, "type", "11");
    check("ring exit 1 to the left, left-hand traffic", 28, -90, 1, "type", "32");
    check("ring exit 1 to the left, left-hand traffic: angle", 28, -90, 1, "angle", "90");
    check("ring exit 1 to the left, left-hand traffic: has_angle", 28, -90, 1, "has_angle", "1");
    check("ring exit 1 to the left, left-hand traffic: other roads", 28, -90, 1, "exits", "270,90");
    /* the slot of a ring to the right in left-hand traffic, then a U-turn and an off-ramp that name neither */
    g_fresh = 0;
    check("U-turn in a used slot", 4, NONE, NONE, "type", "11");
    check("ring exit to the left", 28, -90, 1, "type", "32");
    g_fresh = 0;
    check("off-ramp (8) in a used slot", 8, NONE, NONE, "type", "22");
    /* a long route: 8 manoeuvres and lane pictures ahead, as the iPhone sends them */
    for (i = 0; i < 300; ++i) {
        turn((int)i + 7, i % 2 ? 1 : 2, 90, NONE);
        lane((int)i + 7, i % 2 ? -90 : 90);
        if (i < 7)
            continue;
        guide((int)i, (int)i + 1, (int)i);
        if (i == 15 || i == 16 || i == 63 || i == 64 || i == 299) {
            snprintf(what, sizeof(what), "long route, manoeuvre %u", i);
            expect(what, "status", "1");
            expect(what, "type", i % 2 ? "8" : "7");
            expect(what, "type2", i % 2 ? "7" : "8");
            expect(what, "lanes", i % 2 ? "5h" : "4h");
        }
    }
    for (i = 0; i < sizeof(far) / sizeof(far[0]); ++i) {
        snprintf(what, sizeof(what), "manoeuvre %d", far[i]);
        turn(far[i], 1, -90, NONE);
        guide(far[i], far[i] - 1, 0);
        expect(what, "status", "1");
        expect(what, "type", "7");
    }
    /* named before it came: still guiding, but not with the turn 64 before it, nor its lanes */
    state(0);
    turn(100, 1, -90, NONE);
    lane(100, -90);
    guide(100, 101, 100);
    guide(164, 165, 116);
    expect("a manoeuvre not here yet", "status", "1");
    expect("a manoeuvre not here yet", "type", "-1");
    expect("the one after it not here yet", "type2", "-1");
    expect("its lanes not here yet", "lanes", "");
    lane(116, 90);
    expect("its lanes come", "lanes", "5h");
    turn(164, 2, 90, NONE);
    expect("it comes", "type", "8");
    turn(165, 1, -90, NONE);
    expect("the one after it comes", "type2", "7");
    /* the route ends; the next one names a manoeuvre before it came: not the old route's */
    g_road = "OldRoad";
    turn(6, 1, -90, NONE);
    lane(6, -90);
    guide(6, 7, 6);
    expect("the old route", "road", "OldRoad");
    state(0);
    expect("the old route is over", "status", "0");
    guide(6, 7, 6);
    expect("a new route, its turn not here yet", "status", "0");
    expect("a new route, its turn not here yet", "road", "");
    ++g_checks;
    if (!iap2_nav_active()) {
        ++g_failed;
        printf("FAIL  a new route, its turn not here yet: the iPhone's own guidance all the same\n");
    }
    g_road = "NewRoad";
    turn(6, 2, 90, NONE);
    expect("the new route's turn", "status", "1");
    expect("a new route, its lanes not here yet", "lanes", "");
    expect("the new route's turn", "type", "8");
    expect("the new route's turn", "road", "NewRoad");
    state(0);
    state(3);
    g_road = "Early";
    turn(6, 1, -90, NONE);
    guide(6, 7, 6);
    expect("a turn that came before its route started", "road", "Early");
    /* a message without the type: nothing it does not name goes away */
    g_road = "Circle";
    turn(20, 29, 90, NONE);
    guide(20, 21, 0);
    g_len = 0;
    add16(1, 20);
    manoeuvre(g_msg, g_len);
    guide(20, 21, 0);
    expect("a message without a type", "type", "34");
    expect("a message without a type", "road", "Circle");
    expect("a message without a type", "angle", "90");
    expect("a message without a type", "has_angle", "1");
    expect("a message without a type", "exits", "270,90");
    g_len = 0;
    add16(1, 21);
    manoeuvre(g_msg, g_len);
    expect("a new one without a type", "type2", "-1");
    g_road = "";
    turn(20, 1, -90, NONE);
    guide(20, 21, 0);
    expect("the same one again, now without a street", "road", "");
    /* the whole route at once, before the guidance to its start */
    state(0);
    for (i = 0; i < 130; ++i) {
        snprintf(what, sizeof(what), "R%u", i);
        g_road = what;
        turn((int)i, i % 2 ? 2 : 1, 90, NONE);
        lane((int)i, i % 2 ? 90 : -90);
    }
    guide(0, 64, 0);
    expect("130 ahead, manoeuvre 0", "type", "7");
    expect("130 ahead, manoeuvre 0", "road", "R0");
    expect("130 ahead, manoeuvre 0", "lanes", "4h");
    expect("130 ahead, then 64", "type2", "7");
    expect("130 ahead, then 64", "road2", "R64");
    guide(1, 129, 1);
    expect("130 ahead, manoeuvre 1", "type", "8");
    expect("130 ahead, manoeuvre 1", "road", "R1");
    expect("130 ahead, manoeuvre 1", "lanes", "5h");
    expect("130 ahead, then 129", "road2", "R129");
    {
        static const struct iap2_carplay cp;
        int ret = -1;
        const struct iap2_io io = {silent_write, silent_read, &ret}, bluetooth = {silent_write, bluetooth_read, 0};
        iap2_run(&bluetooth, &cp, IAP2_BLUETOOTH);
        expect("the link over Bluetooth over, it was the only one", "road", "");
        g_road = "Again";
        turn(6, 1, -90, NONE);
        guide(6, 7, 6);
        expect("the next session", "road", "Again");
        iap2_run(&io, &cp, IAP2_TUNNEL);
        expect("the session over", "road", "");
    }
    {   /* Yandex's first route in a car (discussion 445): on for 26 ms, then off for good, between two looks of cp_alt.c */
        static const int states[] = {3, 0, 3, 6, 1, 0, 3, 1, 0};
        iap2_nav_active();
        for (i = 0; i < sizeof(states) / sizeof(states[0]); ++i)
            state(states[i]);
        const int first = iap2_nav_active(), second = iap2_nav_active();
        ++g_checks;
        if (!first || second) {
            ++g_failed;
            printf("FAIL  guidance on and off between two looks: %d then %d, not 1 then 0\n", first, second);
        }
    }
    {
        static struct link l;
        static const unsigned char states[] = {0, 1, 2, 1, 0};
        l.name = "test";
        for (i = 0; i < sizeof(states); ++i) {
            unsigned char s[8];
            const unsigned n = prm(s, 0, 0, &states[i], 1);
            now_playing(&l, g_msg, prm(g_msg, 0, 1, s, n));
        }
        ++g_checks;
        if (strcmp(g_played, "1010")) {
            ++g_failed;
            printf("FAIL  playback states 0 (the link's first), 1, 2, 1, 0: taken as %s, not 1010\n", g_played);
        }
    }
    printf("%d checks, %s\n", g_checks, g_failed ? "FAILED" : "all passed");
    return g_failed;
}
