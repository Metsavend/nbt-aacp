/* nbt_wifi host test: WPA2 / CCMP against published vectors, the 4-way handshake against an independent supplicant
 * written here, DHCP, the link records, wifi.conf, the access point's state machine with synthetic frames.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 * Build and run on a PC (Linux, Mbed TLS 3.6.7 built with "make lib" in M):
 *   gcc -std=gnu99 -Wall -Wextra -Isrc/wifi -I$M/include src/wifi/test_wifi_host.c src/wifi/wifi_crypto.c \
 *       src/wifi/wifi_ap.c src/wifi/wifi_dhcp.c src/wifi/wifi_link.c src/wifi/wifi_conf.c \
 *       $M/library/libmbedcrypto.a -o test_wifi && ./test_wifi
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mbedtls/md.h"
#include "mbedtls/nist_kw.h"
#include "mbedtls/pkcs5.h"
#include "vin7.h"
#include "wifi_crypto.h"
#include "wifi_ap.h"
#include "wifi_conf.h"
#include "wifi_dhcp.h"
#include "wifi_health.h"
#include "wifi_link.h"
#include "wifi_onboard.h"

static int g_failed, g_checks;

static void check(const char* what, int ok)
{
    ++g_checks;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        g_failed = 1;
}

static void hex(const char* s, unsigned char* out, unsigned n)
{
    unsigned i;
    for (i = 0; i < n; ++i) {
        unsigned v;
        sscanf(s + 2 * i, "%2x", &v);
        out[i] = (unsigned char)v;
    }
}

/* ---- crypto: IEEE 802.11i H.4 (passphrase), H.3 (PRF), RFC 3394 4.1, IEEE 802.11-2012 M.6.4 (CCMP) ---- */

static void test_crypto(void)
{
    unsigned char pmk[32], want[64], out[128], back[128];
    unsigned long long pn = 0;
    int n;
    wpa_pmk("password", (const unsigned char*)"IEEE", 4, pmk);
    hex("f42c6fc52df0ebef9ebb4b90b38a5f902e83fe1b135a70e23aed762e9710a12e", want, 32);
    check("PMK: \"password\" / \"IEEE\" (IEEE 802.11i H.4)", !memcmp(pmk, want, 32));
    wpa_pmk("ThisIsAPassword", (const unsigned char*)"ThisIsASSID", 11, pmk);
    hex("0dc0d6eb90555ed6419756b9a15ec3e3209b63df707dd508d14581f8982721af", want, 32);
    check("PMK: \"ThisIsAPassword\" / \"ThisIsASSID\"", !memcmp(pmk, want, 32));
    {
        unsigned char key[20];
        memset(key, 0x0b, 20);
        wpa_prf(key, 20, "prefix", (const unsigned char*)"Hi There", 8, out, 64);
        hex("bcd4c650b30b9684951829e0d75f9d54b862175ed9f00606e17d8da35402ffee75df78c3d31e0f889f012120c0862beb"
            "67753e7439ae242edb8373698356cf5a", want, 64);
        check("PRF-512 (IEEE 802.11i H.3 test 1)", !memcmp(out, want, 64));
        wpa_prf((const unsigned char*)"Jefe", 4, "prefix", (const unsigned char*)"what do ya want for nothing?",
                28, out, 64);
        hex("51f4de5b33f249adf81aeb713a3c20f4fe631446fabdfa58244759ae58ef9009a99abf4eac2ca5fa87e692c440eb4002"
            "3e7babb206d61de7b92f41529092b8fc", want, 64);
        check("PRF-512 (IEEE 802.11i H.3 test 2)", !memcmp(out, want, 64));
    }
    {
        unsigned char kek[16], plain[16];
        hex("000102030405060708090a0b0c0d0e0f", kek, 16);
        hex("00112233445566778899aabbccddeeff", plain, 16);
        hex("1fa68b0a8112b447aef34bd8fb5a7b829d3e862371d2cfe5", want, 24);
        check("AES key wrap (RFC 3394 4.1)", !wpa_wrap(kek, plain, 16, out) && !memcmp(out, want, 24));
        check("AES key unwrap (RFC 3394 4.1)", !wpa_unwrap(kek, want, 24, back) && !memcmp(back, plain, 16));
        want[3] ^= 1;
        check("AES key unwrap refuses a changed block", wpa_unwrap(kek, want, 24, back) != 0);
    }
    {
        unsigned char tk[16], frame[44], enc[64];
        hex("c97c1f67ce371185514a8a19f2bdd52f", tk, 16);
        hex("0848c32c0fd2e128a57c5030f1844408abaea5b8fcba8033f8ba1a55d02f85ae967bb62fb6cda8eb7e78a050", frame, 44);
        hex("0848c32c0fd2e128a57c5030f1844408abaea5b8fcba80330ce7002076970" "3b5f3d0a2fe9a3dbf2342a643e43246e80c"
            "3c04d0197845ce0b16f97623", enc, 60);
        n = ccmp_encrypt(tk, frame, 24, sizeof(frame), 0xB5039776E70CULL, 0, out);
        check("CCMP encrypt (IEEE 802.11-2012 M.6.4)", n == 60 && !memcmp(out, enc, 60));
        n = ccmp_decrypt(tk, enc, 24, 60, back, &pn);
        check("CCMP decrypt (M.6.4): the plaintext and the PN", n == 44 && !memcmp(back + 24, frame + 24, 20) &&
                                                                 pn == 0xB5039776E70CULL);
        enc[40] ^= 0x80;
        check("CCMP decrypt refuses a changed byte", ccmp_decrypt(tk, enc, 24, 60, back, &pn) < 0);
    }
}

/* ---- link records ---- */

static void test_link(void)
{
    unsigned char b[4096];
    struct wl_reader r;
    struct wl_up up, got;
    unsigned n = 0, i, type = 0, len = 0, records = 0, frames = 0;
    const unsigned char* p;
    int ok = 1;
    memset(&up, 0, sizeof(up));
    up.channel = 36;
    memcpy(up.bssid, "\x02\x11\x22\x33\x44\x55", 6);
    up.security = 2;
    strcpy(up.ssid, "NBT-CarPlay");
    strcpy(up.passphrase, "correct horse battery");
    memcpy(up.ip, "\xc0\xa8\x69\x01", 4);
    memcpy(up.netmask, "\xff\xff\xff\x00", 4);
    n += wl_put(b + n, sizeof(b) - n, WL_HELLO, WIFI_LINK_HELLO, (unsigned)strlen(WIFI_LINK_HELLO));
    n += wl_up_put(b + n, sizeof(b) - n, &up);
    for (i = 0; i < 3; ++i) {
        unsigned char f[1500];
        memset(f, (int)i, sizeof(f));
        n += wl_put(b + n, sizeof(b) - n, WL_FRAME_TO_STACK, f, 1000 + 200 * i);
    }
    check("a record longer than WL_MAX is not made", wl_put(b, sizeof(b), WL_FRAME_TO_AIR, b, WL_MAX + 1) == 0);
    wl_init(&r);
    for (i = 0; i < n;) {   /* in pieces of 1..97 bytes */
        const unsigned k = 1 + (i * 7919u) % 97;
        unsigned fed = wl_feed(&r, b + i, k < n - i ? k : n - i);
        int got_one;
        i += fed;
        while ((got_one = wl_next(&r, &type, &p, &len)) == 1) {
            ++records;
            if (type == WL_HELLO)
                ok &= len == strlen(WIFI_LINK_HELLO) && !memcmp(p, WIFI_LINK_HELLO, len);
            else if (type == WL_LINK_UP)
                ok &= !wl_up_get(p, len, &got) && got.channel == 36 && !memcmp(got.bssid, up.bssid, 6) &&
                      !strcmp(got.ssid, up.ssid) && !strcmp(got.passphrase, up.passphrase) && got.ip[3] == 1 &&
                      got.netmask[2] == 0xff && got.security == 2;
            else if (type == WL_FRAME_TO_STACK) {
                ok &= len == 1000 + 200 * frames && p[0] == frames && p[len - 1] == frames;
                ++frames;
            }
        }
        ok &= got_one == 0;
    }
    check("link records in random pieces: HELLO, LINK_UP (SSID, passphrase, address) and 3 frames", ok &&
          records == 5 && frames == 3);
    wl_init(&r);
    b[0] = WL_FRAME_TO_AIR;
    b[1] = 0xff;
    b[2] = 0xff;
    wl_feed(&r, b, 3);
    check("a record header with a length over WL_MAX breaks the stream", wl_next(&r, &type, &p, &len) == -1);
}

/* ---- the head unit's own module: the parts without it ---- */

static void test_onboard(void)
{
    unsigned char b[64];
    const unsigned char* f = 0;
    unsigned n = 0;
    check("channel: uaputl's answers", onboard_channel("AP is using channel = 6\n") == 6 &&
          onboard_channel("\nChannel        = 11\nChannel Select Mode = Manual\n") == 11 &&
          onboard_channel("Channel Select Mode = ACS\nChannel = 149\n") == 149 && onboard_channel("channel 1") == 1);
    check("channel: none in it", !onboard_channel("") && !onboard_channel("ERR:Command not supported\n") &&
          !onboard_channel("Channel Select Mode = ACS\n6\n") && !onboard_channel("channel = 0"));
    memset(b, 0, sizeof(b));
    check("BPF: two records in one read, the second on a 4-byte step", onboard_record(b, 64, 15, 18, &f, &n) == 36 &&
          f == b + 18 && n == 15 && onboard_record(b + 36, 28, 10, 18, &f, &n) == 28 && f == b + 54 && n == 10);
    check("BPF: broken records end the read", !onboard_record(b, 64, 47, 18, &f, &n) && !onboard_record(b, 64, 1, 0, &f, &n) &&
          !onboard_record(b, 10, 0, 18, &f, &n) && !onboard_record(b, 64, 0xffffffffu, 18, &f, &n));
}

/* ---- wifi.conf ---- */

static void test_conf(void)
{
    struct wifi_conf c;
    char err[160];
    wifi_conf_defaults(&c);
    check("defaults: automatic name, channel 36", !c.ssid[0] && c.channel == 36 && !c.passphrase[0]);
    {
        char v[8] = "";
        check("the VIN out of a CDS value", vin7_from("{\"VIN\":\"WBA3A5C50CF256985\"}", v) && !strcmp(v, "F256985"));
        check("a VIN alone, small letters", vin7_from("wba3a5c50cf256985\n", v) && !strcmp(v, "F256985"));
        check("only the last 7", vin7_from("NR12345", v) && !strcmp(v, "NR12345"));
        strcpy(v, "x");
        check("no VIN: empty, dashes, a name, 16 characters", !vin7_from("", v) && !vin7_from("{\"VIN\":\"\"}", v) &&
              !vin7_from("{\"VIN\":\"-----------------\"}", v) && !vin7_from("vehicle VIN unknown", v) &&
              !vin7_from("BA3A5C50CF256985", v) && !strcmp(v, "x"));
        wifi_ssid_auto(&c, "F256985");
        check("the automatic name", !strcmp(c.ssid, "BMW 56985"));
        wifi_ssid_auto(&c, "NR12345");
        check("a name that is set stays", !strcmp(c.ssid, "BMW 56985"));
        check("an empty ssid line: automatic; without the VIN", !wifi_conf_parse("ssid=\n", &c, err, sizeof(err)) &&
              !c.ssid[0] && (wifi_ssid_auto(&c, ""), !strcmp(c.ssid, "BMW NBT")));
        wifi_conf_defaults(&c);
    }
    check("a full file", !wifi_conf_parse("# comment\n\nssid = My Car \npassphrase=abcdefgh1\ncountry=GB\n"
                                          "channel=auto\n", &c, err, sizeof(err)) &&
                         !strcmp(c.ssid, "My Car") && !strcmp(c.passphrase, "abcdefgh1") &&
                         !strcmp(c.country, "GB") && c.channel == 36);
    check("channel 6", !wifi_conf_parse("channel=6", &c, err, sizeof(err)) && c.channel == 6);
    check("passphrase of 7 characters refused", wifi_conf_parse("passphrase=1234567", &c, err, sizeof(err)) &&
                                                 strstr(err, "line 1"));
    check("passphrase of 64 characters refused",
          wifi_conf_parse("passphrase=1234567890123456789012345678901234567890123456789012345678901234", &c, err,
                          sizeof(err)) != 0);
    check("passphrase with a control character refused", wifi_conf_parse("passphrase=abc\tdefghi", &c, err,
                                                                          sizeof(err)) != 0);
    check("empty passphrase taken (a random one)", !wifi_conf_parse("passphrase=", &c, err, sizeof(err)) &&
                                                   !c.passphrase[0]);
    check("SSID of 33 bytes refused", wifi_conf_parse("ssid=123456789012345678901234567890123", &c, err,
                                                      sizeof(err)) != 0);
    check("channel 40 refused", wifi_conf_parse("channel=40", &c, err, sizeof(err)) != 0);
    check("channel 14 refused", wifi_conf_parse("channel=14", &c, err, sizeof(err)) != 0);
    check("channel 13 in the US refused", wifi_conf_parse("country=US\nchannel=13", &c, err, sizeof(err)) != 0);
    check("country de refused", wifi_conf_parse("country=de", &c, err, sizeof(err)) != 0);
    check("an unknown key refused, with its line", wifi_conf_parse("ssid=a\nfoo=1", &c, err, sizeof(err)) &&
                                                   strstr(err, "line 2") && strstr(err, "foo"));
    check("passphrase 8..63 printable", wifi_passphrase_ok("12345678") && !wifi_passphrase_ok("1234567"));
}

/* ---- DHCP ---- */

static unsigned dhcp_request(unsigned char* f, const unsigned char mac[6], unsigned type, unsigned requested,
                             int broadcast)
{
    unsigned char* ip = f + 14;
    unsigned char* udp = ip + 20;
    unsigned char* b = udp + 8;
    unsigned at = 240, len, sum;
    memset(f, 0, 14 + 20 + 8 + 300);
    memset(f, 0xff, 6);
    memcpy(f + 6, mac, 6);
    f[12] = 0x08;
    b[0] = 1;
    b[1] = 1;
    b[2] = 6;
    b[4] = 0x12;
    b[5] = 0x34;
    b[6] = 0x56;
    b[7] = 0x78;
    if (broadcast)
        b[10] = 0x80;
    memcpy(b + 28, mac, 6);
    b[236] = 99;
    b[237] = 130;
    b[238] = 83;
    b[239] = 99;
    b[at++] = 53;
    b[at++] = 1;
    b[at++] = (unsigned char)type;
    if (requested) {
        b[at++] = 50;
        b[at++] = 4;
        b[at++] = 192;
        b[at++] = 168;
        b[at++] = 105;
        b[at++] = (unsigned char)requested;
        b[at++] = 54;
        b[at++] = 4;
        b[at++] = 192;
        b[at++] = 168;
        b[at++] = 105;
        b[at++] = 1;
    }
    b[at++] = 255;
    len = 8 + 300;
    udp[1] = 68;
    udp[3] = 67;
    udp[4] = (unsigned char)(len >> 8);
    udp[5] = (unsigned char)len;
    ip[0] = 0x45;
    ip[2] = (unsigned char)((20 + len) >> 8);
    ip[3] = (unsigned char)(20 + len);
    ip[8] = 64;
    ip[9] = 17;
    memset(ip + 16, 0xff, 4);
    sum = ip_checksum(ip, 20);
    ip[10] = (unsigned char)(sum >> 8);
    ip[11] = (unsigned char)sum;
    return 14 + 20 + len;
}

/* the DHCP message type and yiaddr of an answer, after checking its IPv4 and UDP checksums */
static int dhcp_answer(const unsigned char* f, unsigned n, unsigned* type, unsigned char yi[4])
{
    const unsigned char* ip = f + 14;
    const unsigned char* udp = ip + 20;
    const unsigned char* b = udp + 8;
    unsigned char ph[1600];
    unsigned ulen, at;
    if (n < 14 + 20 + 8 + 240 || ip_checksum(ip, 20) != 0)
        return -1;
    ulen = (unsigned)udp[4] << 8 | udp[5];
    memcpy(ph, ip + 12, 8);
    ph[8] = 0;
    ph[9] = 17;
    ph[10] = (unsigned char)(ulen >> 8);
    ph[11] = (unsigned char)ulen;
    memcpy(ph + 12, udp, ulen);
    if (ip_checksum(ph, 12 + ulen) != 0)
        return -2;
    memcpy(yi, b + 16, 4);
    *type = 0;
    for (at = 240; at + 2 < ulen - 8 && b[at] != 255; at += 2 + b[at + 1])
        if (b[at] == 53)
            *type = b[at + 2];
    return 0;
}

static void test_dhcp(void)
{
    static const unsigned char car[6] = {0x02, 0x11, 0x22, 0x33, 0x44, 0x55};
    static const unsigned char phone[6] = {0x5a, 0x01, 0x02, 0x03, 0x04, 0x05};
    static const unsigned char other[6] = {0x5a, 0x01, 0x02, 0x03, 0x04, 0x06};
    struct dhcp_server d;
    unsigned char f[1600], out[1600], leased[4], yi[4];
    unsigned n, out_n = 0, type = 0;
    char log[160];
    dhcp_init(&d, car, (const unsigned char*)"\xc0\xa8\x69\x01", (const unsigned char*)"\xff\xff\xff\x00", 10, 99,
              3600);
    n = dhcp_request(f, phone, 1, 0, 0);
    check("DISCOVER taken", dhcp_input(&d, f, n, 1000, out, sizeof(out), &out_n, log, sizeof(log), leased) == 1);
    check("OFFER of 192.168.105.10, checksums right, to the phone's MAC",
          out_n && !dhcp_answer(out, out_n, &type, yi) && type == 2 && yi[0] == 192 && yi[2] == 105 && yi[3] == 10 &&
          !memcmp(out, phone, 6) && !memcmp(out + 6, car, 6));
    n = dhcp_request(f, phone, 3, 10, 0);
    dhcp_input(&d, f, n, 1100, out, sizeof(out), &out_n, log, sizeof(log), leased);
    check("REQUEST .10 -> ACK, leased", !dhcp_answer(out, out_n, &type, yi) && type == 5 && yi[3] == 10 &&
                                        leased[3] == 10 && strstr(log, "ACK 192.168.105.10"));
    {   /* the answer's options: lease time 3600, mask 255.255.255.0, no router */
        const unsigned char* b = out + 14 + 20 + 8;
        unsigned at, lease = 0, router = 0, mask_ok = 0;
        for (at = 240; b[at] != 255; at += 2 + b[at + 1]) {
            if (b[at] == 51)
                lease = (unsigned)b[at + 2] << 24 | b[at + 3] << 16 | b[at + 4] << 8 | b[at + 5];
            if (b[at] == 3)
                router = 1;
            if (b[at] == 1)
                mask_ok = !memcmp(b + at + 2, "\xff\xff\xff\x00", 4);
        }
        check("ACK: lease 3600 s, netmask /24, no router", lease == 3600 && mask_ok && !router);
    }
    n = dhcp_request(f, other, 1, 0, 1);
    dhcp_input(&d, f, n, 1200, out, sizeof(out), &out_n, log, sizeof(log), leased);
    check("a second station gets .11, broadcast as it asked", !dhcp_answer(out, out_n, &type, yi) && type == 2 &&
                                                              yi[3] == 11 && out[0] == 0xff);
    n = dhcp_request(f, other, 3, 10, 0);
    dhcp_input(&d, f, n, 1300, out, sizeof(out), &out_n, log, sizeof(log), leased);
    check("REQUEST for the first station's address -> NAK", !dhcp_answer(out, out_n, &type, yi) && type == 6);
    n = dhcp_request(f, phone, 1, 0, 0);
    f[14 + 20 + 1] = 99;   /* to another UDP port */
    check("not DHCP: passed on", dhcp_input(&d, f, n, 1400, out, sizeof(out), &out_n, log, sizeof(log), leased) == 0);
}

/* ---- the access point with a synthetic iPhone ---- */

static const unsigned char BSSID[6] = {0x02, 0x11, 0x22, 0x33, 0x44, 0x55};
static const unsigned char IPHONE[6] = {0x5a, 0xaa, 0xbb, 0xcc, 0xdd, 0xee};
static long long g_now = 1000;
static struct {
    unsigned char f[2048];
    unsigned n;
    int mgmt, mcast;
    unsigned rate;
} g_out[16];
static unsigned g_nout;
static unsigned char g_eth[2048];
static unsigned g_eth_n, g_events[8], g_beacon_changes;
static unsigned char g_rx_tags[64];
static unsigned g_rx_tags_n;

static int t_send(void* ctx, const unsigned char* f, unsigned n, int mgmt, int mcast, unsigned rate, int sgi)
{
    (void)ctx;
    (void)sgi;
    if (g_nout < 16) {
        memcpy(g_out[g_nout].f, f, n);
        g_out[g_nout].n = n;
        g_out[g_nout].mgmt = mgmt;
        g_out[g_nout].mcast = mcast;
        g_out[g_nout].rate = rate;
        ++g_nout;
    }
    return 0;
}
static void t_to_stack(void* ctx, const unsigned char* eth, unsigned n)
{
    (void)ctx;
    memcpy(g_eth, eth, n);
    g_eth_n = n;
    if (n >= 15 && g_rx_tags_n < sizeof(g_rx_tags))
        g_rx_tags[g_rx_tags_n++] = eth[14];
}
static void t_event(void* ctx, int ev, const unsigned char mac[6], unsigned arg)
{
    (void)ctx;
    (void)mac;
    (void)arg;
    if (ev == AP_BEACON_CHANGED)
        ++g_beacon_changes;
    else if (ev > 0 && ev < 8)
        ++g_events[ev];
}
static void t_log(void* ctx, const char* text)
{
    (void)ctx;
    printf("     ap: %s\n", text);
}
static void t_random(void* ctx, unsigned char* out, unsigned n)
{
    unsigned i;
    (void)ctx;
    for (i = 0; i < n; ++i)
        out[i] = (unsigned char)rand();
}
static long long t_now(void* ctx)
{
    (void)ctx;
    return g_now;
}

static unsigned mgmt(unsigned char* f, unsigned fc0, const unsigned char* da)
{
    memset(f, 0, 24);
    f[0] = (unsigned char)fc0;
    memcpy(f + 4, da, 6);
    memcpy(f + 10, IPHONE, 6);
    memcpy(f + 16, (da[0] & 1) ? da : BSSID, 6);
    return 24;
}

/* the supplicant's own PRF (HMAC-SHA1 through Mbed TLS, not wifi_crypto.c) */
static void s_prf(const unsigned char* key, const char* label, const unsigned char* d, unsigned dn,
                  unsigned char* out, unsigned out_n)
{
    unsigned char buf[200], h[20];
    unsigned at = 0, i = 0;
    const unsigned ln = (unsigned)strlen(label);
    memcpy(buf, label, ln);
    buf[ln] = 0;
    memcpy(buf + ln + 1, d, dn);
    while (at < out_n) {
        buf[ln + 1 + dn] = (unsigned char)i++;
        mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA1), key, 32, buf, ln + 2 + dn, h);
        memcpy(out + at, h, out_n - at < 20 ? out_n - at : 20);
        at += 20;
    }
}

/* an EAPOL frame from the iPhone (non-QoS data, ToDS, SNAP 888e); protected: under the TK */
static unsigned eapol_frame(unsigned char* f, const unsigned char* e, unsigned n)
{
    memset(f, 0, 24);
    f[0] = 0x08;
    f[1] = 0x01;
    memcpy(f + 4, BSSID, 6);
    memcpy(f + 10, IPHONE, 6);
    memcpy(f + 16, BSSID, 6);
    memcpy(f + 24, "\xaa\xaa\x03\x00\x00\x00\x88\x8e", 8);
    memcpy(f + 32, e, n);
    return 32 + n;
}

/* the EAPOL frame in an AP data frame (QoS data from the DS), or 0 */
static const unsigned char* eapol_of(const unsigned char* f, unsigned n, unsigned* en)
{
    const unsigned hl = (f[0] & 0x80) ? 26 : 24;
    if (n < hl + 8 + 99 || (f[1] & 0x40) || memcmp(f + hl, "\xaa\xaa\x03\x00\x00\x00\x88\x8e", 8))
        return 0;
    *en = n - hl - 8;
    return f + hl + 8;
}

static void test_ap(void)
{
    struct ap_cfg cfg;
    struct ap_io io = {0, t_send, t_to_stack, t_event, t_log, t_random, t_now};
    static struct ap ap;
    unsigned char f[2048], b[600], pmk[32], ptk[48], snonce[32], anonce[32], rsn[22];
    unsigned n, k, en = 0, i;
    const unsigned char* e;
    unsigned char gtk[16];
    memset(&cfg, 0, sizeof(cfg));
    strcpy(cfg.ssid, "NBT-CarPlay");
    strcpy(cfg.passphrase, "correct horse battery");
    strcpy(cfg.country, "DE");
    cfg.channel = 36;
    memcpy(cfg.bssid, BSSID, 6);
    check("AP set up", ap_init(&ap, &cfg, &io) == 0);
    n = ap_beacon(&ap, b, sizeof(b));
    {
        unsigned at = 36, ssid_ok = 0, rsn_ok = 0, ht_ok = 0, wmm_ok = 0, ds = 0, tim = 0;
        while (at + 2 <= n) {
            if (b[at] == 0)
                ssid_ok = b[at + 1] == 11 && !memcmp(b + at + 2, "NBT-CarPlay", 11);
            if (b[at] == 3)
                ds = b[at + 2];
            if (b[at] == 5)
                tim = 1;
            if (b[at] == 48)
                rsn_ok = b[at + 1] == 20 && !memcmp(b + at + 4, "\x00\x0f\xac\x04", 4) &&
                         !memcmp(b + at + 16, "\x00\x0f\xac\x02", 4);
            if (b[at] == 45)
                ht_ok = b[at + 1] == 26 && b[at + 5] == 0xff;
            if (b[at] == 221 && !memcmp(b + at + 2, "\x00\x50\xf2\x02\x01", 5))
                wmm_ok = 1;
            at += 2 + b[at + 1];
        }
        check("beacon: to everyone from the BSSID; SSID, channel 36, TIM, RSN (CCMP, PSK), HT MCS 0-7, WMM; "
              "privacy bit", b[0] == 0x80 && !memcmp(b + 4, "\xff\xff\xff\xff\xff\xff", 6) &&
              !memcmp(b + 10, BSSID, 6) && ssid_ok && ds == 36 && tim && rsn_ok && ht_ok && wmm_ok && at == n &&
              (b[34] & 0x10));
    }
    /* probe request for another network: no answer; for ours / wildcard: a probe response */
    g_nout = 0;
    n = mgmt(f, 0x40, (const unsigned char*)"\xff\xff\xff\xff\xff\xff");
    f[n++] = 0;
    f[n++] = 5;
    memcpy(f + n, "Other", 5);
    n += 5;
    ap_rx(&ap, f, n);
    check("probe request for another SSID: no answer", g_nout == 0);
    n = mgmt(f, 0x40, (const unsigned char*)"\xff\xff\xff\xff\xff\xff");
    f[n++] = 0;
    f[n++] = 0;
    ap_rx(&ap, f, n);
    check("wildcard probe request: probe response to the iPhone at 6 Mbit/s",
          g_nout == 1 && g_out[0].f[0] == 0x50 && !memcmp(g_out[0].f + 4, IPHONE, 6) && g_out[0].rate == 4);
    /* a data frame before anything: deauthenticated (class 3) */
    g_nout = 0;
    n = eapol_frame(f, (const unsigned char*)"x", 1);
    ap_rx(&ap, f, n);
    check("data from a station not associated: deauthentication (reason 7)", g_nout == 1 && g_out[0].f[0] == 0xc0 &&
          g_out[0].f[24] == 7);
    /* authentication */
    g_nout = 0;
    n = mgmt(f, 0xb0, BSSID);
    f[n++] = 0;
    f[n++] = 0;
    f[n++] = 1;
    f[n++] = 0;
    f[n++] = 0;
    f[n++] = 0;
    ap_rx(&ap, f, n);
    check("open system authentication: seq 2, status 0", g_nout == 1 && g_out[0].f[0] == 0xb0 &&
          g_out[0].f[26] == 2 && g_out[0].f[28] == 0 && ap.sta.state == 1);
    /* association with WPA2-PSK, HT (short GI 20), WMM */
    g_nout = 0;
    n = mgmt(f, 0x00, BSSID);
    f[n++] = 0x11;
    f[n++] = 0x00;
    f[n++] = 10;
    f[n++] = 0;
    f[n++] = 0;
    f[n++] = 11;
    memcpy(f + n, "NBT-CarPlay", 11);
    n += 11;
    memcpy(rsn, ap.rsn_ie, sizeof(rsn));
    memcpy(f + n, rsn, sizeof(rsn));
    n += sizeof(rsn);
    f[n++] = 45;
    f[n++] = 26;
    memset(f + n, 0, 26);
    f[n] = 0x20;
    n += 26;
    memcpy(f + n, "\xdd\x07\x00\x50\xf2\x02\x00\x01\x00", 9);
    n += 9;
    ap_rx(&ap, f, n);
    check("association: response status 0, AID 1, then handshake message 1",
          g_nout == 2 && g_out[0].f[0] == 0x10 && g_out[0].f[26] == 0 && g_out[0].f[28] == 1 &&
          g_out[0].f[29] == 0xc0 && g_events[AP_JOINED] == 1 && ap.sta.ht && ap.sta.qos && ap.sta.sgi20);
    e = eapol_of(g_out[1].f, g_out[1].n, &en);
    check("message 1: QoS data in the clear at 6 Mbit/s, key info 008a, replay 1, no MIC", e && g_out[1].f[0] == 0x88 &&
          e[5] == 0x00 && e[6] == 0x8a && e[16] == 1 && g_out[1].rate == 4);
    if (!e)
        return;
    memcpy(anonce, e + 17, 32);
    /* the supplicant: PMK, PTK of its own, message 2 */
    mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA1, (const unsigned char*)"correct horse battery", 21,
                                  (const unsigned char*)"NBT-CarPlay", 11, 4096, 32, pmk);
    for (i = 0; i < 32; ++i)
        snonce[i] = (unsigned char)(0x40 + i);
    {
        unsigned char d[76];
        const int af = memcmp(BSSID, IPHONE, 6) < 0, nf = memcmp(anonce, snonce, 32) < 0;
        memcpy(d, af ? BSSID : IPHONE, 6);
        memcpy(d + 6, af ? IPHONE : BSSID, 6);
        memcpy(d + 12, nf ? anonce : snonce, 32);
        memcpy(d + 44, nf ? snonce : anonce, 32);
        s_prf(pmk, "Pairwise key expansion", d, 76, ptk, 48);
    }
    {
        unsigned char m2[99 + 22], h[20];
        memset(m2, 0, sizeof(m2));
        m2[0] = 1;
        m2[1] = 3;
        m2[3] = (unsigned char)(95 + 22);
        m2[4] = 2;
        m2[5] = 0x01;
        m2[6] = 0x0a;
        memcpy(m2 + 9, e + 9, 8);
        memcpy(m2 + 17, snonce, 32);
        m2[98] = 22;
        memcpy(m2 + 99, rsn, 22);
        mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA1), ptk, 16, m2, sizeof(m2), h);
        memcpy(m2 + 81, h, 16);
        g_nout = 0;
        n = eapol_frame(f, m2, sizeof(m2));
        m2[90] ^= 1;   /* first with a broken MIC: ignored */
        n = eapol_frame(f, m2, sizeof(m2));
        ap_rx(&ap, f, n);
        check("message 2 with a wrong MIC: ignored", g_nout == 0);
        m2[90] ^= 1;
        n = eapol_frame(f, m2, sizeof(m2));
        ap_rx(&ap, f, n);
    }
    e = g_nout == 1 ? eapol_of(g_out[0].f, g_out[0].n, &en) : 0;
    check("message 3: key info 13ca, replay 2", e && e[5] == 0x13 && e[6] == 0xca && e[16] == 2);
    if (!e)
        return;
    {
        unsigned char copy[300], h[20], kd[128];
        mbedtls_nist_kw_context kw;
        size_t kl = 0;
        const unsigned dn = (unsigned)e[97] << 8 | e[98];
        memcpy(copy, e, en);
        memset(copy + 81, 0, 16);
        mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA1), ptk, 16, copy, en, h);
        check("message 3's MIC (the supplicant's KCK)", !memcmp(h, e + 81, 16));
        mbedtls_nist_kw_init(&kw);
        mbedtls_nist_kw_setkey(&kw, MBEDTLS_CIPHER_ID_AES, ptk + 16, 128, 0);
        k = !mbedtls_nist_kw_unwrap(&kw, MBEDTLS_KW_MODE_KW, e + 99, dn, kd, &kl, sizeof(kd));
        mbedtls_nist_kw_free(&kw);
        check("message 3's key data: our RSN element and a GTK KDE (key id 1)",
              k && kl >= 46 && !memcmp(kd, rsn, 22) && kd[22] == 0xdd && kd[23] == 22 &&
              !memcmp(kd + 24, "\x00\x0f\xac\x01", 4) && (kd[28] & 3) == 1);
        memcpy(gtk, kd + 30, 16);
    }
    {
        unsigned char m4[99], h[20];
        memset(m4, 0, sizeof(m4));
        m4[0] = 1;
        m4[1] = 3;
        m4[3] = 95;
        m4[4] = 2;
        m4[5] = 0x03;
        m4[6] = 0x0a;
        memcpy(m4 + 9, e + 9, 8);
        mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA1), ptk, 16, m4, sizeof(m4), h);
        memcpy(m4 + 81, h, 16);
        g_nout = 0;
        n = eapol_frame(f, m4, sizeof(m4));
        ap_rx(&ap, f, n);
    }
    check("message 4: connected", ap.sta.state == 3 && g_events[AP_CONNECTED] == 1);
    /* A second station cannot evict the connected phone with open authentication. */
    g_nout = 0;
    n = mgmt(f, 0xb0, BSSID);
    f[15] ^= 1;
    memcpy(f + n, "\0\0\1\0\0\0", 6);
    ap_rx(&ap, f, n + 6);
    check("second station refused, phone still connected", g_nout == 1 && g_out[0].f[0] == 0xb0 &&
          !memcmp(g_out[0].f + 4, f + 10, 6) && g_out[0].f[28] == 1 &&
          ap.sta.state == 3 && !memcmp(ap.sta.mac, IPHONE, 6));
    /* an IPv4 frame from the iPhone, QoS data under the TK -> an Ethernet frame to the stack */
    {
        unsigned char plain[200], enc[300];
        unsigned pl = 0;
        memset(plain, 0, 26);
        plain[0] = 0x88;
        plain[1] = 0x01;
        memcpy(plain + 4, BSSID, 6);
        memcpy(plain + 10, IPHONE, 6);
        memcpy(plain + 16, BSSID, 6);
        plain[24] = 0;   /* TID 0 */
        memcpy(plain + 26, "\xaa\xaa\x03\x00\x00\x00\x08\x00", 8);
        memcpy(plain + 34, "\x45hello-ip", 10);
        pl = 44;
        k = (unsigned)ccmp_encrypt(ptk + 32, plain, 26, pl, 1, 0, enc);
        g_eth_n = 0;
        ap_rx(&ap, enc, k);
        check("CCMP data from the iPhone -> Ethernet frame (to us, from the iPhone, IPv4)",
              g_eth_n == 14 + 10 && !memcmp(g_eth, BSSID, 6) && !memcmp(g_eth + 6, IPHONE, 6) && g_eth[12] == 8 &&
              !memcmp(g_eth + 14, "\x45hello-ip", 10));
        g_eth_n = 0;
        ap_rx(&ap, enc, k);
        check("the same PN again: dropped as a replay", g_eth_n == 0 && ap.sta.rx_replays == 1);
        plain[24] = 6;   /* TID 6 (voice) with a lower PN: its own counter */
        k = (unsigned)ccmp_encrypt(ptk + 32, plain, 26, pl, 1, 0, enc);
        ap_rx(&ap, enc, k);
        check("TID 6 with PN 1: taken (replay counters per TID)", g_eth_n == 24);
        {   /* PNs 4 (TID 0), 3 (TID 6, after 4: from the other queue), 7 (TID 0): 2, 5 and 6 never came */
            static const unsigned char tid[3] = {0, 6, 0}, pn[3] = {4, 3, 7};
            unsigned j;
            for (j = 0; j < 3; ++j) {
                plain[24] = tid[j];
                k = (unsigned)ccmp_encrypt(ptk + 32, plain, 26, pl, pn[j], 0, enc);
                ap_rx(&ap, enc, k);
            }
            check("frames the iPhone sent that never came: counted by their PN", ap.sta.rx_missed == 3);
        }
        plain[1] = 0x01;
        memcpy(plain + 26, "\xaa\xaa\x03\x00\x00\x00\x08\x00", 8);
        plain[24] = 0;
        g_eth_n = 0;
        ap_rx(&ap, plain, pl);   /* in the clear after the handshake: dropped */
        check("unencrypted IPv4 after the handshake: dropped", g_eth_n == 0);
    }
    /* from the stack to the iPhone: QoS data under the TK at MCS 7; multicast: under the GTK */
    {
        unsigned char eth[100], back[300];
        unsigned long long pn = 0;
        int r, seq;
        memcpy(eth, IPHONE, 6);
        memcpy(eth + 6, BSSID, 6);
        eth[12] = 0x86;
        eth[13] = 0xdd;
        memcpy(eth + 14, "\x60ipv6-data", 10);
        g_nout = 0;
        ap_from_stack(&ap, eth, 24);
        r = g_nout == 1 ? ccmp_decrypt(ptk + 32, g_out[0].f, 26, g_out[0].n, back, &pn) : -1;
        check("Ethernet frame to the iPhone: QoS data, FromDS, CCMP with the TK, MCS 7",
              r == 26 + 8 + 10 && g_out[0].f[0] == 0x88 && (g_out[0].f[1] & 0x42) == 0x42 &&
              !memcmp(back + 26 + 6, "\x86\xdd", 2) && g_out[0].rate == 12 + 7 && pn == 1);
        seq = g_out[0].f[22] | g_out[0].f[23] << 8;
        memcpy(eth, "\x01\x00\x5e\x00\x00\xfb", 6);
        g_nout = 0;
        ap_from_stack(&ap, eth, 24);
        r = g_nout == 1 ? ccmp_decrypt(ptk + 32, g_out[0].f, 26, g_out[0].n, back, &pn) : -1;
        check("multicast (mDNS) to the one station: unicast to it under the TK, ACKed, the IP packet unchanged",
              r == 26 + 8 + 10 && !g_out[0].mcast && !memcmp(g_out[0].f + 4, IPHONE, 6) &&
              !memcmp(back + 26 + 8, "\x60ipv6-data", 10));
        check("the next frame has the next sequence number", (g_out[0].f[22] | g_out[0].f[23] << 8) == seq + 16);
        (void)gtk;
        memcpy(eth, "\x5a\x00\x00\x00\x00\x01", 6);
        g_nout = 0;
        ap_from_stack(&ap, eth, 24);
        check("a frame to an unknown station: not sent", g_nout == 0);
    }
    /* power save: a null frame with PM set; a frame for it is kept, the TIM set; a PS-Poll releases it */
    {
        unsigned char nul[24], eth[40], poll[16];
        memset(nul, 0, 24);
        nul[0] = 0x48;
        nul[1] = 0x11;
        memcpy(nul + 4, BSSID, 6);
        memcpy(nul + 10, IPHONE, 6);
        memcpy(nul + 16, BSSID, 6);
        ap_rx(&ap, nul, 24);
        memcpy(eth, IPHONE, 6);
        memcpy(eth + 6, BSSID, 6);
        eth[12] = 0x08;
        eth[13] = 0x00;
        memset(eth + 14, 0x45, 20);
        g_nout = 0;
        g_beacon_changes = 0;
        ap_from_stack(&ap, eth, 34);
        ap_from_stack(&ap, eth, 34);
        n = ap_beacon(&ap, b, sizeof(b));
        {
            unsigned at = 36, tim = 0;
            for (; at + 2 <= n; at += 2 + b[at + 1])
                if (b[at] == 5)
                    tim = b[at + 5];
            check("dozing: 2 frames kept, the beacon changed once, its TIM has AID 1", g_nout == 0 &&
                  ap.sta.ps_count == 2 && g_beacon_changes == 1 && tim == 0x02);
        }
        memset(poll, 0, 16);
        poll[0] = 0xa4;
        poll[2] = 0x01;
        poll[3] = 0xc0;
        memcpy(poll + 4, BSSID, 6);
        memcpy(poll + 10, IPHONE, 6);
        ap_rx(&ap, poll, 16);
        check("PS-Poll: one frame, More Data set", g_nout == 1 && (g_out[0].f[1] & 0x20) && ap.sta.ps_count == 1);
        nul[1] = 0x01;   /* awake */
        ap_rx(&ap, nul, 24);
        check("awake again: the rest sent, TIM cleared", g_nout == 2 && !(g_out[1].f[1] & 0x20) &&
              ap.sta.ps_count == 0 && !ap.tim_bit);
        g_nout = 0;
        nul[1] = 0x19;   /* it dozes, and we get it at the second try only (Retry) */
        ap_rx(&ap, nul, 24);
        ap_from_stack(&ap, eth, 34);
        check("dozing, told at the second try: the frame is kept", g_nout == 0 && ap.sta.ps_count == 1);
        {   /* looking for networks while it dozes: a probe request to everyone, without the PM bit */
            unsigned char probe[30];
            memset(probe, 0, 30);
            probe[0] = 0x40;
            memset(probe + 4, 0xff, 6);
            memcpy(probe + 10, IPHONE, 6);
            memset(probe + 16, 0xff, 6);
            ap_rx(&ap, probe, 26);
            check("its probe request does not wake it: the frame stays", ap.sta.ps_count == 1);
        }
        g_nout = 0;
        nul[1] = 0x09;   /* awake, at the second try */
        ap_rx(&ap, nul, 24);
        check("awake, told at the second try: the frame is sent", g_nout == 1 && ap.sta.ps_count == 0);
    }
    /* ADDBA request: declined */
    {
        g_nout = 0;
        n = mgmt(f, 0xd0, BSSID);
        f[n++] = 3;
        f[n++] = 0;
        f[n++] = 7;
        f[n++] = 0x02;
        f[n++] = 0x10;
        f[n++] = 0;
        f[n++] = 0;
        f[n++] = 0;
        f[n++] = 0;
        ap_rx(&ap, f, n);
        check("ADDBA request: response with status 37 (declined), same dialog token",
              g_nout == 1 && g_out[0].f[0] == 0xd0 && g_out[0].f[25] == 1 && g_out[0].f[26] == 7 &&
              g_out[0].f[27] == 37);
    }
    /* whose place it is: the phone's with a session. An iPhone unticked for wireless stayed on, and the next one was refused
     * for as long as it did (etozhewhsk's log, discussion 468: 973 times in 93 s) */
    {
        static const char* const what[4] = {"while its session runs", "just after its session", "15 s after it",
                                            "by the phone before it, at once"};
        for (i = 0; i < 4; ++i) {
            const int in = i == 2;
            char t[100];
            if (i < 2)
                ap_keep(&ap, i ? AP_KEEP_MS : -1);
            g_now += i == 1 ? AP_KEEP_MS - 1 : i == 2 ? 1 : i ? 0 : AP_SILENCE_MS / 2;
            if (i == 3) {   /* the second one is through WPA2 */
                ap.sta.state = 3;
                ap_keep(&ap, AP_KEEP_MS);
            }
            n = mgmt(f, 0xb0, BSSID);
            f[15] ^= i < 3;
            memcpy(f + n, "\0\0\1\0\0\0", 6);
            g_nout = 0;
            ap_rx(&ap, f, n + 6);
            snprintf(t, sizeof(t), "the phone's place taken %s: %s", what[i], in ? "yes, the one there is put off" : "no");
            check(t, in ? g_nout == 2 && g_out[0].f[0] == 0xc0 && !memcmp(g_out[0].f + 4, IPHONE, 6) && !g_out[1].f[28] &&
                              !memcmp(ap.sta.mac, f + 10, 6) && g_events[AP_LEFT] == 1
                        : g_nout == 1 && g_out[0].f[28] == 1 && ap.sta.state == 3 && memcmp(ap.sta.mac, f + 10, 6));
        }
    }
    /* silence: after AP_SILENCE_MS the station is deauthenticated */
    g_nout = 0;
    g_now += AP_SILENCE_MS + 1000;
    ap_tick(&ap);
    check("silent station: deauthenticated (reason 4), left", g_nout == 1 && g_out[0].f[0] == 0xc0 &&
          g_out[0].f[24] == 4 && g_events[AP_LEFT] == 2 && !ap.sta.state);
    /* a handshake that is never answered: message 1 four times, then deauthentication (15) */
    {
        n = mgmt(f, 0xb0, BSSID);
        memset(f + n, 0, 6);
        f[n + 2] = 1;
        ap_rx(&ap, f, n + 6);
        n = mgmt(f, 0x00, BSSID);
        f[n++] = 0x11;
        f[n++] = 0;
        f[n++] = 10;
        f[n++] = 0;
        f[n++] = 0;
        f[n++] = 11;
        memcpy(f + n, "NBT-CarPlay", 11);
        n += 11;
        memcpy(f + n, rsn, 22);
        n += 22;
        ap_rx(&ap, f, n);
        g_nout = 0;
        for (i = 0; i < 5; ++i) {
            g_now += 1100;
            ap_tick(&ap);
        }
        check("unanswered handshake: message 1 again 3 times, then deauthentication (reason 15)",
              g_nout == 4 && g_out[3].f[0] == 0xc0 && g_out[3].f[24] == 15 && !ap.sta.state);
    }
    /* association without RSN: refused */
    {
        n = mgmt(f, 0xb0, BSSID);
        memset(f + n, 0, 6);
        f[n + 2] = 1;
        ap_rx(&ap, f, n + 6);
        n = mgmt(f, 0x00, BSSID);
        memset(f + n, 0, 4);
        n += 4;
        f[n++] = 0;
        f[n++] = 11;
        memcpy(f + n, "NBT-CarPlay", 11);
        n += 11;
        g_nout = 0;
        ap_rx(&ap, f, n);
        check("association without RSN: status 40", g_nout == 1 && g_out[0].f[0] == 0x10 && g_out[0].f[26] == 40 &&
              ap.sta.state == 1);
    }
}

static void test_health(void)
{
    struct wifi_health h;
    unsigned i;
    memset(&h, 0, sizeof(h));
    /* 4 beacon failures followed by 1 success resets the counter */
    for (i = 0; i < WIFI_BEACON_FAIL_MAX - 1; ++i)
        check("health: below beacon fail limit does not wedge", wifi_health_beacon(&h, 0) == 0 && !h.beacon_wedged);
    check("health: beacon success resets fail count", wifi_health_beacon(&h, 1) == 0 && h.beacon_fails == 0);
    /* WIFI_BEACON_FAIL_MAX consecutive failures wedges and requests process exit */
    for (i = 0; i < WIFI_BEACON_FAIL_MAX - 1; ++i)
        wifi_health_beacon(&h, 0);
    check("health: 5th consecutive beacon fail wedges", wifi_health_beacon(&h, 0) == 1 && h.beacon_wedged == 1);
    check("health: beacon wedge requires fresh process exit", wifi_health_need_exit(&h, 0) == 1);
    /* clean stop needs no forced exit; unplug, usb_wedged, or leaked URBs do */
    memset(&h, 0, sizeof(h));
    check("health: clean stop needs no error exit", wifi_health_need_exit(&h, 0) == 0);
    check("health: leaked URB on close requires exit", wifi_health_need_exit(&h, 1) == 1);
    h.unplugged = 1;
    check("health: stick unplug requires fresh USB process exit", wifi_health_need_exit(&h, 0) == 1);
    memset(&h, 0, sizeof(h));
    h.usb_wedged = 1;
    check("health: wedged bulk-out abort requires exit", wifi_health_need_exit(&h, 0) == 1);
}

static unsigned make_qos_ccmp(const unsigned char tk[16], unsigned tid, unsigned seq, unsigned long long pn,
                              unsigned char tag, unsigned char* out, int hw_dec_fmt)
{
    unsigned char plain[64];
    memset(plain, 0, 26);
    plain[0] = 0x88;
    plain[1] = 0x01;   /* ToDS */
    memcpy(plain + 4, BSSID, 6);
    memcpy(plain + 10, IPHONE, 6);
    memcpy(plain + 16, BSSID, 6);
    plain[22] = (unsigned char)((seq & 0x0fu) << 4);
    plain[23] = (unsigned char)((seq >> 4) & 0xffu);
    plain[24] = (unsigned char)(tid & 0x0fu);
    memcpy(plain + 26, "\xaa\xaa\x03\x00\x00\x00\x08\x00", 8);
    plain[34] = tag;
    memset(plain + 35, 0x55, 9);
    if (hw_dec_fmt) {
        /* [hdr (26) + 8-byte CCMP IV + decrypted body (18) + 8-byte MIC] as rtw88 delivers RX_FLAG_DECRYPTED */
        const int n = ccmp_header(plain, 26, 44, pn, 0, out);
        memset(out + n, 0xaa, 8);
        return (unsigned)(n + 8);
    }
    return (unsigned)ccmp_encrypt(tk, plain, 26, 44, pn, 0, out);
}

static void test_ampdu_and_hwcrypto(void)
{
    struct ap_cfg cfg;
    struct ap_io io = {0, t_send, t_to_stack, t_event, t_log, t_random, t_now};
    static struct ap ap;
    unsigned char f[2048], b[600], pmk[32], ptk[48], snonce[32], anonce[32];
    unsigned n, en = 0, i;
    const unsigned char* e;

    memset(&cfg, 0, sizeof(cfg));
    strcpy(cfg.ssid, "NBT-Stage2");
    strcpy(cfg.passphrase, "correct horse battery");
    strcpy(cfg.country, "DE");
    cfg.channel = 36;
    cfg.ht_40 = 1;
    cfg.ht_2ss = 1;
    cfg.ampdu_rx = 1;
    memcpy(cfg.bssid, BSSID, 6);
    check("Stage 2 AP init (ampdu_rx=1, HT40 2x2)", ap_init(&ap, &cfg, &io) == 0);
    n = ap_beacon(&ap, b, sizeof(b));
    {
        unsigned at = 36, ampdu_param = 0;
        for (; at + 2 <= n; at += 2 + b[at + 1])
            if (b[at] == 45 && b[at + 1] >= 3)
                ampdu_param = b[at + 4];
        check("Stage 2 beacon HT A-MPDU param advertises 64 KiB + 2 us density (0x13)", ampdu_param == 0x13);
    }

    /* authenticate + associate + 4-way handshake */
    n = mgmt(f, 0xb0, BSSID);
    memcpy(f + n, "\0\0\1\0\0\0", 6);
    ap_rx(&ap, f, n + 6);
    g_nout = 0;
    n = mgmt(f, 0x00, BSSID);
    f[n++] = 0x11;
    f[n++] = 0x00;
    f[n++] = 10;
    f[n++] = 0;
    f[n++] = 0;
    f[n++] = 10;
    memcpy(f + n, "NBT-Stage2", 10);
    n += 10;
    memcpy(f + n, ap.rsn_ie, sizeof(ap.rsn_ie));
    n += sizeof(ap.rsn_ie);
    f[n++] = 45;
    f[n++] = 26;
    memset(f + n, 0, 26);
    f[n] = 0x62;   /* 20/40 + SGI20 + SGI40 */
    f[n + 4] = 0xff;
    n += 26;
    memcpy(f + n, "\xdd\x07\x00\x50\xf2\x02\x00\x01\x00", 9);
    n += 9;
    ap_rx(&ap, f, n);
    e = g_nout >= 2 ? eapol_of(g_out[1].f, g_out[1].n, &en) : 0;
    check("Stage 2 association + M1", e != 0 && ap.sta.ht40 && ap.sta.ht2ss);
    if (!e)
        return;
    memcpy(anonce, e + 17, 32);
    mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA1, (const unsigned char*)"correct horse battery", 21,
                                  (const unsigned char*)"NBT-Stage2", 10, 4096, 32, pmk);
    for (i = 0; i < 32; ++i)
        snonce[i] = (unsigned char)(0x20 + i);
    {
        unsigned char d[76], m2[99 + 22], m4[99], h[20];
        const int af = memcmp(BSSID, IPHONE, 6) < 0, nf = memcmp(anonce, snonce, 32) < 0;
        memcpy(d, af ? BSSID : IPHONE, 6);
        memcpy(d + 6, af ? IPHONE : BSSID, 6);
        memcpy(d + 12, nf ? anonce : snonce, 32);
        memcpy(d + 44, nf ? snonce : anonce, 32);
        s_prf(pmk, "Pairwise key expansion", d, 76, ptk, 48);
        memset(m2, 0, sizeof(m2));
        m2[0] = 1;
        m2[1] = 3;
        m2[3] = (unsigned char)(95 + 22);
        m2[4] = 2;
        m2[5] = 0x01;
        m2[6] = 0x0a;
        memcpy(m2 + 9, e + 9, 8);
        memcpy(m2 + 17, snonce, 32);
        m2[98] = 22;
        memcpy(m2 + 99, ap.rsn_ie, 22);
        mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA1), ptk, 16, m2, sizeof(m2), h);
        memcpy(m2 + 81, h, 16);
        g_nout = 0;
        n = eapol_frame(f, m2, sizeof(m2));
        ap_rx(&ap, f, n);
        e = g_nout == 1 ? eapol_of(g_out[0].f, g_out[0].n, &en) : 0;
        if (!e)
            return;
        memset(m4, 0, sizeof(m4));
        m4[0] = 1;
        m4[1] = 3;
        m4[3] = 95;
        m4[4] = 2;
        m4[5] = 0x03;
        m4[6] = 0x0a;
        memcpy(m4 + 9, e + 9, 8);
        mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA1), ptk, 16, m4, sizeof(m4), h);
        memcpy(m4 + 81, h, 16);
        n = eapol_frame(f, m4, sizeof(m4));
        ap_rx(&ap, f, n);
    }
    check("Stage 2 WPA2 connected", ap.sta.state == 3);
    ap.sta.hw_ccmp = 1;   /* enable hardware CCMP TX mode */

    /* 1. ADDBA negotiation on TID 0 with SSN 100 and requested win 64 -> clamped to AP_BA_SIZE (32), status 0 */
    g_nout = 0;
    n = mgmt(f, 0xd0, BSSID);
    f[n++] = 3;
    f[n++] = 0;
    f[n++] = 9;   /* dialog token */
    f[n++] = 0x03 | (0 << 2) | ((64 & 3) << 6);   /* A-MSDU + Immediate BA + TID 0 + win 64 */
    f[n++] = (unsigned char)(64 >> 2);
    f[n++] = 0;
    f[n++] = 0;   /* timeout 0 */
    f[n++] = (unsigned char)((100u & 0x0fu) << 4);
    f[n++] = (unsigned char)(100u >> 4);
    ap_rx(&ap, f, n);
    check("ADDBA accepted (status 0, win 32, SSN 100, A-MSDU bit cleared)",
          g_nout == 1 && g_out[0].f[25] == 1 && g_out[0].f[26] == 9 && (g_out[0].f[27] | g_out[0].f[28]) == 0 &&
          (g_out[0].f[29] & 0x01) == 0 && (g_out[0].f[29] & 0x02) != 0 &&
          ((unsigned)(g_out[0].f[29] | (g_out[0].f[30] << 8)) >> 6) == AP_BA_SIZE &&
          ap.sta.ba[0].active && ap.sta.ba[0].head_ssn == 100);

    /* 2. In-order hardware-decrypted A-MPDU burst (seq 100, 101, 102; PN 1, 2, 3): zero buffering */
    g_rx_tags_n = 0;
    for (i = 0; i < 3; ++i) {
        n = make_qos_ccmp(ptk + 32, 0, 100 + i, 1 + i, (unsigned char)(0x10 + i), f, 1);
        ap_rx_ex(&ap, f, n, 1);
    }
    check("In-order hw-decrypted A-MPDU burst delivered directly (0x10, 0x11, 0x12)",
          g_rx_tags_n == 3 && g_rx_tags[0] == 0x10 && g_rx_tags[1] == 0x11 && g_rx_tags[2] == 0x12 &&
          ap.sta.ba[0].stored == 0 && ap.sta.ba_reordered == 0 && ap.sta.hw_rx_frames == 3);

    /* 3. Out-of-order burst + retransmission with lower PN (seq 104/PN 5, seq 105/PN 6, then seq 103/PN 4!)
     * Also mix hw_decrypted=0 on seq 103 to verify seamless software fallback! */
    g_rx_tags_n = 0;
    n = make_qos_ccmp(ptk + 32, 0, 104, 5, 0x21, f, 1);
    ap_rx_ex(&ap, f, n, 1);
    n = make_qos_ccmp(ptk + 32, 0, 105, 6, 0x22, f, 1);
    ap_rx_ex(&ap, f, n, 1);
    /* duplicate of buffered seq 104 -> counted as ba_dups */
    n = make_qos_ccmp(ptk + 32, 0, 104, 5, 0x21, f, 1);
    ap_rx_ex(&ap, f, n, 1);
    check("Out-of-order MPDUs buffered while waiting for gap seq 103",
          g_rx_tags_n == 0 && ap.sta.ba[0].stored == 2 && ap.sta.ba_dups == 1);
    n = make_qos_ccmp(ptk + 32, 0, 103, 4, 0x20, f, 0);   /* software-decrypted fallback! */
    ap_rx_ex(&ap, f, n, 0);
    /* duplicate below head_ssn -> dropped */
    ap_rx_ex(&ap, f, n, 0);
    check("Gap filled (with sw-CCMP fallback): released in exact order 0x20, 0x21, 0x22 with 0 false replays",
          g_rx_tags_n == 3 && g_rx_tags[0] == 0x20 && g_rx_tags[1] == 0x21 && g_rx_tags[2] == 0x22 &&
          ap.sta.ba[0].head_ssn == 106 && ap.sta.rx_replays == 0 && ap.sta.ba_dups == 2);

    /* 4. BlockAckReq (BAR, FC=0x84) flushes across a permanently lost MPDU (seq 106 lost, seq 107 buffered) */
    g_rx_tags_n = 0;
    n = make_qos_ccmp(ptk + 32, 0, 107, 8, 0x31, f, 1);
    ap_rx_ex(&ap, f, n, 1);
    {
        unsigned char bar[20];
        memset(bar, 0, sizeof(bar));
        bar[0] = 0x84;
        memcpy(bar + 4, BSSID, 6);
        memcpy(bar + 10, IPHONE, 6);
        bar[16] = 0x04;
        bar[17] = 0x00;   /* TID 0 */
        bar[18] = (unsigned char)((107u & 0x0fu) << 4);
        bar[19] = (unsigned char)(107u >> 4);
        ap_rx_ex(&ap, bar, sizeof(bar), 0);
    }
    check("BAR advances window past lost seq 106 and delivers seq 107 immediately",
          g_rx_tags_n == 1 && g_rx_tags[0] == 0x31 && ap.sta.ba[0].head_ssn == 108);

    /* 5. 40 ms reorder timeout flush (seq 108 lost, seq 109 buffered) */
    g_rx_tags_n = 0;
    n = make_qos_ccmp(ptk + 32, 0, 109, 10, 0x41, f, 1);
    ap_rx_ex(&ap, f, n, 1);
    g_now += AP_BA_TIMEOUT_MS - 1;
    ap_ba_tick(&ap);
    check("Before 40 ms timeout: seq 109 still buffered", g_rx_tags_n == 0 && ap.sta.ba[0].stored == 1);
    g_now += 1;
    ap_ba_tick(&ap);
    check("At 40 ms timeout: ap_ba_tick flushes seq 109 without stalling video",
          g_rx_tags_n == 1 && g_rx_tags[0] == 0x41 && ap.sta.ba[0].head_ssn == 110 && ap.sta.ba_flushed >= 1);

    /* 6. 12-bit sequence wrap-around across 4095 -> 0 (advance window in two <2048 BAR steps: 110 -> 2100 -> 4095) */
    {
        unsigned char bar[20];
        memset(bar, 0, sizeof(bar));
        bar[0] = 0x84;
        memcpy(bar + 4, BSSID, 6);
        memcpy(bar + 10, IPHONE, 6);
        bar[18] = (unsigned char)((2100u & 0x0fu) << 4);
        bar[19] = (unsigned char)(2100u >> 4);
        ap_rx_ex(&ap, bar, sizeof(bar), 0);
        bar[18] = (unsigned char)((4095u & 0x0fu) << 4);
        bar[19] = (unsigned char)(4095u >> 4);
        ap_rx_ex(&ap, bar, sizeof(bar), 0);
    }
    g_rx_tags_n = 0;
    n = make_qos_ccmp(ptk + 32, 0, 4095, 20, 0x50, f, 1);
    ap_rx_ex(&ap, f, n, 1);
    n = make_qos_ccmp(ptk + 32, 0, 1, 22, 0x52, f, 1);
    ap_rx_ex(&ap, f, n, 1);
    n = make_qos_ccmp(ptk + 32, 0, 0, 21, 0x51, f, 1);
    ap_rx_ex(&ap, f, n, 1);
    check("12-bit sequence wrap-around 4095 -> 0 -> 1 reordered cleanly",
          g_rx_tags_n == 3 && g_rx_tags[0] == 0x50 && g_rx_tags[1] == 0x51 && g_rx_tags[2] == 0x52 &&
          ap.sta.ba[0].head_ssn == 2);

    /* 7. Hardware CCMP TX formatting (ccmp_header: hdr + 8-byte IV + plaintext, no software MIC tail) */
    {
        unsigned char eth[32];
        unsigned long long pn = 0;
        memcpy(eth, IPHONE, 6);
        memcpy(eth + 6, BSSID, 6);
        eth[12] = 0x08;
        eth[13] = 0x00;
        memcpy(eth + 14, "\x45hw-tx-pkt", 10);
        g_nout = 0;
        ap_from_stack(&ap, eth, 24);
        check("Hardware CCMP TX outputs Protected QoS frame + 8-byte ExtIV + plaintext (len 26+8+8+10 = 52)",
              g_nout == 1 && g_out[0].n == 52 && (g_out[0].f[1] & 0x40) &&
              ccmp_unwrap_hw(g_out[0].f, 26, g_out[0].n + 8, &pn) == 0 && pn == 1 &&
              !memcmp(g_out[0].f + 26 + 8 + 8, "\x45hw-tx-pkt", 10) && ap.sta.hw_tx_frames == 1);
    }

    /* 8. DELBA flushes buffered frame and tears down BA session cleanly */
    g_rx_tags_n = 0;
    n = make_qos_ccmp(ptk + 32, 0, 3, 25, 0x61, f, 1);   /* seq 2 missing -> seq 3 buffered */
    ap_rx_ex(&ap, f, n, 1);
    n = mgmt(f, 0xd0, BSSID);
    f[n++] = 3;
    f[n++] = 2;   /* DELBA */
    f[n++] = 0x00;
    f[n++] = 0x08 | (0 << 4);   /* Initiator=1, TID 0 */
    f[n++] = 1;
    f[n++] = 0;
    ap_rx(&ap, f, n);
    check("DELBA flushes buffered MPDU and frees BA session",
          g_rx_tags_n == 1 && g_rx_tags[0] == 0x61 && !ap.sta.ba[0].active && !ap.sta.ba[0].slots);
    ap_free(&ap);
}

int main(void)
{
    test_crypto();
    test_link();
    test_onboard();
    test_conf();
    test_dhcp();
    test_ap();
    test_ampdu_and_hwcrypto();
    test_health();
    printf("%d checks: %s\n", g_checks, g_failed ? "FAILED" : "all passed");
    return g_failed;
}
