/* nbt_carplay host test: local wireless mode's mDNS messages and connect request (cp_mdns_msg.c) and the head unit's
 * Bluetooth address from BMW's bdaddr.txt (cp_bt.c's hex12).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 * Build and run on a PC (Linux):
 *   gcc -std=gnu99 -Wall -Wextra -pthread -Isrc/carplay src/carplay/test_mdns_host.c src/carplay/cp_mdns_msg.c \
 *       src/carplay/cp_bt.c -o test_mdns && ./test_mdns
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "cp.h"
#include "cp_clock.h"
#include "cp_mdns.h"

/* what cp_bt.c takes from cp_util.c */
void say(const char* fmt, ...)
{
    va_list a;
    va_start(a, fmt);
    printf("     ");
    vprintf(fmt, a);
    printf("\n");
    va_end(a);
}
int file_read(const char* path, void* buf, unsigned size)
{
    (void)path;
    (void)buf;
    (void)size;
    return -1;
}
void cond_init_mono(pthread_cond_t* c)
{
    pthread_cond_init(c, 0);
}
void deadline_mono(struct timespec* t, unsigned ms)
{
    clock_gettime(CLOCK_REALTIME, t);
    t->tv_sec += ms / 1000;
}

static int g_failed, g_checks;

static void check(const char* what, int ok)
{
    ++g_checks;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        g_failed = 1;
}

/* ---- a small DNS writer for the test's own messages ---- */

static unsigned name(unsigned char* p, unsigned at, const char* n)
{
    while (*n) {
        const char* dot = strchr(n, '.');
        const unsigned k = dot ? (unsigned)(dot - n) : (unsigned)strlen(n);
        p[at++] = (unsigned char)k;
        memcpy(p + at, n, k);
        at += k;
        n += k + (dot ? 1 : 0);
    }
    p[at++] = 0;
    return at;
}

static unsigned query(unsigned char* p, unsigned id, const char* n, unsigned type)
{
    unsigned at;
    memset(p, 0, 12);
    p[0] = (unsigned char)(id >> 8);
    p[1] = (unsigned char)id;
    p[5] = 1;
    at = name(p, 12, n);
    p[at++] = 0;
    p[at++] = (unsigned char)type;
    p[at++] = 0;
    p[at++] = 1;
    return at;
}

/* the answers of a response: type and the first bytes of the record data per record, in order */
struct rr {
    char name[200];
    unsigned type, cls, len;
    const unsigned char* data;
};

static unsigned read_name(const unsigned char* m, unsigned at, char* out)
{
    unsigned o = 0, end = 0;
    int jumped = 0;
    for (;;) {
        const unsigned k = m[at];
        if ((k & 0xc0) == 0xc0) {
            if (!jumped)
                end = at + 2;
            jumped = 1;
            at = (k & 0x3f) << 8 | m[at + 1];
            continue;
        }
        if (!k) {
            if (!jumped)
                end = at + 1;
            break;
        }
        if (o)
            out[o++] = '.';
        memcpy(out + o, m + at + 1, k);
        o += k;
        at += 1 + k;
    }
    out[o] = 0;
    return end;
}

static unsigned records(const unsigned char* m, unsigned n, struct rr* r, unsigned max)
{
    unsigned at = 12, i, qd = (unsigned)m[4] << 8 | m[5];
    const unsigned total = ((unsigned)m[6] << 8 | m[7]) + ((unsigned)m[10] << 8 | m[11]);
    char tmp[200];
    for (i = 0; i < qd; ++i)
        at = read_name(m, at, tmp) + 4;
    for (i = 0; i < total && i < max && at < n; ++i) {
        at = read_name(m, at, r[i].name);
        r[i].type = (unsigned)m[at] << 8 | m[at + 1];
        r[i].cls = (unsigned)m[at + 2] << 8 | m[at + 3];
        r[i].len = (unsigned)m[at + 8] << 8 | m[at + 9];
        r[i].data = m + at + 10;
        at += 10 + r[i].len;
    }
    return at == n ? i : 0;
}

static void test_mdns(void)
{
    struct mdns_info m;
    unsigned char q[512], a[1500];
    struct rr r[8];
    unsigned n, k;
    char nm[200];
    memset(&m, 0, sizeof(m));
    strcpy(m.instance, "BMW NBT");
    strcpy(m.host, "NBT-CarPlay");
    memcpy(m.ip, "\xc0\xa8\x69\x01", 4);
    m.port = 7000;
    strcpy(m.deviceid, "02:11:22:33:44:55");
    strcpy(m.srcvers, "950.7.1");
    strcpy(m.txt[m.ntxt++], "deviceid=02:11:22:33:44:55");
    strcpy(m.txt[m.ntxt++], "features=0x5a7ffee6,0x0");
    strcpy(m.txt[m.ntxt++], "srcvers=950.7.1");

    n = query(q, 0, "_airplay._tcp.local", 12);
    n = mdns_answer(&m, q, n, 0, a, sizeof(a));
    k = n ? records(a, n, r, 8) : 0;
    check("PTR query for _airplay._tcp.local: a response, id 0, no question, 1 answer + 3 additional",
          n && k == 4 && a[0] == 0 && a[1] == 0 && a[2] == 0x84 && a[5] == 0 && a[7] == 1 && a[11] == 3);
    if (k == 4) {
        check("answer: PTR _airplay._tcp.local -> \"BMW NBT._airplay._tcp.local\"",
              r[0].type == 12 && !strcmp(r[0].name, "_airplay._tcp.local") && r[0].data[0] == 7 &&
              !memcmp(r[0].data + 1, "BMW NBT", 7));
        check("SRV: port 7000, target NBT-CarPlay.local, cache flush",
              r[1].type == 33 && !strcmp(r[1].name, "BMW NBT._airplay._tcp.local") && r[1].data[4] == 0x1b &&
              r[1].data[5] == 0x58 && r[1].data[6] == 11 && !memcmp(r[1].data + 7, "NBT-CarPlay", 11) &&
              (r[1].cls & 0x8000));
        check("TXT: deviceid first", r[2].type == 16 && r[2].data[0] == 26 &&
              !memcmp(r[2].data + 1, "deviceid=02:11:22:33:44:55", 26));
        check("A: NBT-CarPlay.local = 192.168.105.1", r[3].type == 1 && !strcmp(r[3].name, "NBT-CarPlay.local") &&
              r[3].len == 4 && !memcmp(r[3].data, "\xc0\xa8\x69\x01", 4));
    }
    n = query(q, 0x1234, "_AirPlay._TCP.local", 12);
    n = mdns_answer(&m, q, n, 1, a, sizeof(a));
    check("legacy (another port), names in another case: the id and the question back",
          n && a[0] == 0x12 && a[1] == 0x34 && a[5] == 1 && records(a, n, r, 8) == 4);
    n = query(q, 0, "BMW NBT._airplay._tcp.local", 33);
    n = mdns_answer(&m, q, n, 0, a, sizeof(a));
    k = n ? records(a, n, r, 8) : 0;
    check("SRV query for the instance: SRV and the A record", k == 2 && r[0].type == 33 && r[1].type == 1);
    n = query(q, 0, "NBT-CarPlay.local", 1);
    n = mdns_answer(&m, q, n, 0, a, sizeof(a));
    check("A query for our host: one answer", n && records(a, n, r, 8) == 1 && r[0].type == 1);
    n = query(q, 0, "_raop._tcp.local", 12);
    check("a query for something else: no answer", mdns_answer(&m, q, n, 0, a, sizeof(a)) == 0);
    n = query(q, 0, "_services._dns-sd._udp.local", 12);
    n = mdns_answer(&m, q, n, 0, a, sizeof(a));
    check("service enumeration: _airplay._tcp.local", n && records(a, n, r, 8) == 1 && r[0].data[0] == 8 &&
          !memcmp(r[0].data + 1, "_airplay", 8));
    q[2] = 0x84;
    check("a response is not answered", mdns_answer(&m, q, n, 0, a, sizeof(a)) == 0);
    n = mdns_announce(&m, a, sizeof(a));
    check("announcement: PTR, SRV, TXT, A", n && records(a, n, r, 8) == 4 && r[0].type == 12 && r[3].type == 1);
    n = mdns_browse_query(a, sizeof(a));
    check("browse: one question, PTR _carplay-ctrl._tcp.local",
          n && a[5] == 1 && (read_name(a, 12, nm), !strcmp(nm, "_carplay-ctrl._tcp.local")) && a[n - 3] == 12);
}

/* the iPhone's answer, as mDNSResponder sends it: PTR in the answers, SRV and A in the additional records, with name
 * compression pointing into the PTR's data */
static void test_peer(void)
{
    unsigned char p[512];
    unsigned at, inst_at, target_at;
    struct mdns_peer peer;
    memset(p, 0, 12);
    p[2] = 0x84;
    p[7] = 1;    /* 1 answer */
    p[11] = 2;   /* 2 additional */
    at = name(p, 12, "_carplay-ctrl._tcp.local");
    p[at++] = 0;
    p[at++] = 12;
    p[at++] = 0;
    p[at++] = 1;
    at += 4;   /* TTL */
    p[at++] = 0;
    p[at++] = 15;
    inst_at = at;
    p[at++] = 12;
    memcpy(p + at, "6C8A1B2C3D4E", 12);
    at += 12;
    p[at++] = 0xc0;   /* -> "_carplay-ctrl._tcp.local" at 12 */
    p[at++] = 12;
    /* SRV for the instance (a pointer to it), target "Valentins-iPhone.local" */
    p[at++] = (unsigned char)(0xc0 | inst_at >> 8);
    p[at++] = (unsigned char)inst_at;
    p[at++] = 0;
    p[at++] = 33;
    p[at++] = 0x80;
    p[at++] = 1;
    at += 4;
    p[at++] = 0;
    p[at++] = 6 + 17 + 2;   /* priority, weight, port; "Valentins-iPhone" (17); a pointer (2) */
    p[at++] = 0;
    p[at++] = 0;
    p[at++] = 0;
    p[at++] = 0;
    p[at++] = 0xc5;   /* port 50432 */
    p[at++] = 0x00;
    target_at = at;
    at = name(p, at, "Valentins-iPhone") - 1;   /* without its end: ".local" by a pointer */
    p[at++] = 0xc0;
    p[at++] = 12 + 1 + 13 + 1 + 4;   /* -> "local" in the first name */
    /* A for the target */
    p[at++] = (unsigned char)(0xc0 | target_at >> 8);
    p[at++] = (unsigned char)target_at;
    p[at++] = 0;
    p[at++] = 1;
    p[at++] = 0x80;
    p[at++] = 1;
    at += 4;
    p[at++] = 0;
    p[at++] = 4;
    p[at++] = 192;
    p[at++] = 168;
    p[at++] = 105;
    p[at++] = 10;
    memset(&peer, 0, sizeof(peer));
    check("the iPhone's response taken", mdns_take_response(p, at, &peer) == 1);
    check("its instance, port 50432, target and address 192.168.105.10 (compressed names)",
          !strcmp(peer.instance, "6C8A1B2C3D4E._carplay-ctrl._tcp.local") && peer.have_srv && peer.port == 50432 &&
          !strcmp(peer.target, "Valentins-iPhone.local") && peer.have_ip && peer.ip[3] == 10);
    p[12 + 2] = 0xc0;   /* a pointer loop in the first name */
    p[12 + 3] = 12;
    memset(&peer, 0, sizeof(peer));
    check("a broken message (a pointer loop): nothing taken", mdns_take_response(p, at, &peer) == 0);
}

static void test_invite(void)
{
    char b[400];
    const unsigned n = invite_request(b, sizeof(b), (const unsigned char*)"\xc0\xa8\x69\x0a", 50432, "950.7.1",
                                      "02:11:22:33:44:55");
    check("connect request: as nbt-bridge.py (device id 0x021122334455 in decimal)",
          n && !strcmp(b, "GET /ctrl-int/1/connect HTTP/1.1\r\nHost: 192.168.105.10:50432\r\n"
                          "User-Agent: AirPlay/950.7.1\r\nAirPlay-Receiver-Device-ID: 2272611484757\r\n"
                          "Connection: close\r\n\r\n"));
    check("connect request: a broken device id gives none", !invite_request(b, sizeof(b),
                                                                              (const unsigned char*)"\1\2\3\4", 1,
                                                                              "1", "nope"));
}

static void test_bdaddr(void)
{
    unsigned char m[6];
    check("bdaddr: aa:bb:cc:dd:ee:ff", !hex12("aa:bb:cc:dd:ee:ff\n", m) && m[0] == 0xaa && m[5] == 0xff);
    check("bdaddr: 001122334455 (no separators)", !hex12("001122334455", m) && m[0] == 0 && m[5] == 0x55);
    check("bdaddr: \"BD_ADDR=00-1A-7D-DA-71-13\" (a key before it)", !hex12("BD_ADDR=00-1A-7D-DA-71-13", m) &&
          m[1] == 0x1a && m[5] == 0x13);
    check("bdaddr: too short refused", hex12("aa:bb:cc:dd:ee", m) != 0);
    check("bdaddr: 14 digits refused", hex12("aabbccddeeff00", m) != 0);
}

int main(void)
{
    test_mdns();
    test_peer();
    test_invite();
    test_bdaddr();
    printf("%d checks: %s\n", g_checks, g_failed ? "FAILED" : "all passed");
    return g_failed;
}
