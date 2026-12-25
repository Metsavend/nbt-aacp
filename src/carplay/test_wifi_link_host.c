/* nbt_carplay host test: local wireless mode's network (cp_wifi.c, IPv4 in lwIP, cp_mdns.c). Two processes: the
 * "car" (nbt_carplay's lwIP behind cp_wifi.c, 192.168.105.1) and a fake nbt_wifi with an "iPhone" (its own lwIP,
 * 192.168.105.10) behind it, joined by the link socket (src/wifi/wifi_link.h) as on the car. The iPhone finds the car
 * by ARP, sends 1 MB over TCP and gets it back (the car sees an IPv4-mapped peer), a UDP datagram, and asks for
 * _airplay._tcp over mDNS (multicast to the car, its answer back). Then two connections the car ends without the iPhone's
 * doing: reset at once (wifi_link_hang_up), and one lwIP has forgotten, reset by the "next run" with a wrong sequence number.
 * Between them the iPhone's keep-alive while nothing of ours reaches it for 5.5 s: the answer must come within the 10 s
 * after which it ends the session (car 2026-12-24).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 * Build and run on a PC (Linux; L = local/lwip-STABLE-2_2_1_RELEASE/src, its files as scripts/build_qnx.py's LWIP
 * list; M = Mbed TLS 3.6.7 built with "make lib"):
 *   gcc -std=gnu99 -w -pthread -Isrc/carplay -Isrc/carplay/lwip_port -I$L/include -I$M/include \
 *       src/carplay/test_wifi_link_host.c src/carplay/test_wifi_link_unix.c src/carplay/cp_wifi.c \
 *       src/carplay/cp_mdns.c src/carplay/cp_mdns_msg.c src/carplay/cp_net_lwip.c src/carplay/cp_util.c \
 *       src/carplay/lwip_port/sys_arch.c src/wifi/wifi_link.c <lwIP files> $M/library/libmbedcrypto.a \
 *       -DOLD_FILE='"/tmp/carplay-tcp"' -o test_wifi_link && ./test_wifi_link
 */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <pthread.h>
#include "lwip/etharp.h"
#include "lwip/ethip6.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/priv/tcp_priv.h"
#include "lwip/sockets.h"
#include "lwip/tcpip.h"
#include "netif/ethernet.h"
#include "cp.h"
#include "cp_mdns.h"
#include "../wifi/wifi_link.h"

struct cp_options g_opt;
volatile int g_stop;
void cp_reached(int step) { (void)step; }
int airplay_sessions(void) { return 0; }

/* test_wifi_link_unix.c: the AF_UNIX side (its headers do not mix with lwIP's) */
int unix_serve(const char* path);                 /* listen, accept one: the connection */
int unix_write(int fd, const void* b, unsigned n);
int unix_read(int fd, void* b, unsigned n);       /* bytes, 0 closed */

static const unsigned char CAR[6] = {0x02, 0x11, 0x22, 0x33, 0x44, 0x55}, PHONE[6] = {0x5a, 0xaa, 0xbb, 0xcc, 0xdd, 0xee};
static char g_path[64];

/* ---- the car: nbt_carplay's side ---- */

static int car(void)
{
    struct wl_up up;
    struct net_addr peer, from;
    struct mdns_info m;
    unsigned char b[8192], v4[4];
    unsigned short port;
    int l, c, u, total = 0, again = 0;
    net_init();
    wifi_link_start();
    if (wifi_link_wait(&up, 10000))
        return say("car: no LINK_UP"), 1;
    say("car: link up, our address %s, SSID \"%s\", channel %u", wifi_link_address(), up.ssid, up.channel);
    if (strcmp(wifi_link_address(), "192.168.105.1") || strcmp(up.passphrase, "correct horse battery") ||
        up.channel != 36)
        return say("car: wrong LINK_UP data"), 1;
    memset(&m, 0, sizeof(m));
    strcpy(m.instance, "BMW NBT");
    strcpy(m.host, "NBT-CarPlay");
    memcpy(m.ip, up.ip, 4);
    m.port = 7000;
    strcpy(m.deviceid, "02:11:22:33:44:55");
    strcpy(m.srcvers, "950.7.1");
    strcpy(m.txt[m.ntxt++], "deviceid=02:11:22:33:44:55");
    mdns_start(&m);
    l = net_tcp_listen(7000, &port);
    u = net_udp(7001, 0);
    c = net_accept(l, &peer, 20000);
    if (c < 0)
        return say("car: no connection"), 1;
    if (net_addr_get_v4(&peer, v4) || memcmp(v4, "\xc0\xa8\x69\x0a", 4))
        return say("car: the peer is not 192.168.105.10 (IPv4-mapped)"), 1;
    say("car: connection from %s", net_text(&peer, (char*)b, sizeof(b)));
    for (;;) {
        const int n = net_recv(c, b, sizeof(b), 10000);
        if (n <= 0)
            break;
        net_send(c, b, n);
        total += n;
    }
    say("car: echoed %d bytes", total);
    {
        const int n = net_recvfrom(u, b, sizeof(b), 10000, &from);
        if (n > 0)
            net_sendto(u, b, n, &from);
    }
    c = net_accept(l, &peer, 20000);
    for (;;) {
        const int n = c < 0 ? -1 : net_recv(c, b, 1, 3000);
        if (n == 1)
            net_send(c, b, 1);
        else if (n != -2)
            break;
        else if (net_resent(c) > again)
            again = net_resent(c);
    }
    if (!again)
        return say("car: the lost answer was not counted as sent again"), 1;
    c = net_accept(l, &peer, 20000);
    if (c < 0 || net_recv(c, b, 1, 10000) != 1)
        return say("car: no second connection"), 1;
    wifi_link_hang_up();
    c = net_accept(l, &peer, 20000);
    if (c < 0 || net_recv(c, b, 1, 10000) != 1)
        return say("car: no third connection"), 1;
    {
        struct { unsigned char ip[4]; unsigned short lport, rport; u32_t acked, sent, ack; } o;   /* struct old_tcp */
        struct tcp_pcb* p;
        FILE* f = fopen(OLD_FILE, "wb");
        net_addr_get_v4(&peer, o.ip);
        LOCK_TCPIP_CORE();
        for (p = tcp_active_pcbs; p && p->state != ESTABLISHED; p = p->next) {
        }
        o.lport = p->local_port;
        o.rport = p->remote_port;
        o.acked = p->lastack - 7;
        o.sent = p->snd_nxt + 7;
        o.ack = p->rcv_nxt;
        tcp_abandon(p, 0);   /* gone without a word, as when nbt_carplay ended */
        UNLOCK_TCPIP_CORE();
        fwrite(&o, sizeof(o), 1, f);
        fclose(f);
    }
    for (total = 0; total < 40; ++total) {
        wifi_link_hang_up_old();
        usleep(100000);
    }
    sleep(2);
    mdns_stop();
    return 0;
}

/* ---- the fake nbt_wifi and the iPhone's lwIP ---- */

static int g_fd;
static struct netif g_ph;
static volatile long long g_deaf_until;   /* what the car sends is lost until then */
static pthread_mutex_t g_wm = PTHREAD_MUTEX_INITIALIZER;

static void record(unsigned type, const void* p, unsigned n)
{
    unsigned char b[3 + WL_MAX];
    const unsigned k = wl_put(b, sizeof(b), type, p, n);
    pthread_mutex_lock(&g_wm);
    unix_write(g_fd, b, k);
    pthread_mutex_unlock(&g_wm);
}

static err_t ph_output(struct netif* netif, struct pbuf* p)
{
    unsigned char f[1600];
    (void)netif;
    pbuf_copy_partial(p, f, p->tot_len, 0);
    record(WL_FRAME_TO_STACK, f, p->tot_len);   /* "from the air" to the car */
    return ERR_OK;
}

static err_t ph_setup(struct netif* netif)
{
    netif->name[0] = 'p';
    netif->name[1] = 'h';
    netif->hwaddr_len = 6;
    memcpy(netif->hwaddr, PHONE, 6);
    netif->mtu = 1500;
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET;
    netif->output = etharp_output;
    netif->linkoutput = ph_output;
    return ERR_OK;
}

static void* ph_reader(void* a)
{
    static struct wl_reader r;
    unsigned char b[4096];
    (void)a;
    wl_init(&r);
    for (;;) {
        const int n = unix_read(g_fd, b, sizeof(b));
        unsigned at = 0, type, len;
        const unsigned char* p;
        if (n <= 0)
            return 0;
        while (at < (unsigned)n) {
            at += wl_feed(&r, b + at, (unsigned)n - at);
            while (wl_next(&r, &type, &p, &len) == 1)
                if (type == WL_FRAME_TO_AIR && len >= 14 && ms_now() >= g_deaf_until) {
                    struct pbuf* q = pbuf_alloc(PBUF_RAW, (u16_t)len, PBUF_POOL);
                    if (q) {
                        pbuf_take(q, p, (u16_t)len);
                        if (g_ph.input(q, &g_ph) != ERR_OK)
                            pbuf_free(q);
                    }
                }
        }
    }
}

/* requests and answers, then one whose answer is lost for 5.5 s: the fifth, when lwIP's first gap is still 0.7 s and,
 * only doubled, the answer would go out again after 0.7, 2.1, 4.9 and 10.5 s */
static int keep_alive(struct sockaddr_in* a)
{
    struct timeval tv = {10, 0};
    long long t = 0;
    char c = 'k';
    int i, n = 1, s = lwip_socket(AF_INET, SOCK_STREAM, 0);
    a->sin_port = lwip_htons(7000);
    a->sin_addr.s_addr = lwip_htonl(0xc0a86901);
    lwip_setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    if (lwip_connect(s, (struct sockaddr*)a, sizeof(*a)) < 0)
        return say("phone: keep-alive: no connection"), 1;
    for (i = 0; i <= 4 && n == 1; ++i) {
        t = ms_now();
        if (i == 4)
            g_deaf_until = t + 5500;
        lwip_send(s, &c, 1, 0);
        n = lwip_recv(s, &c, 1, 0);
        usleep(100000);
    }
    say("phone: keep-alive: nothing heard for 5.5 s, the answer %s after %lld ms", n == 1 ? "came" : "had not come",
        ms_now() - t - 100);
    lwip_close(s);
    return n != 1;
}

/* a connection on which the car's end is to come as a reset */
static int reset_by_car(struct sockaddr_in* a, const char* what)
{
    struct timeval tv = {6, 0};
    char c = 'x';
    int n, s = lwip_socket(AF_INET, SOCK_STREAM, 0);
    a->sin_port = lwip_htons(7000);
    a->sin_addr.s_addr = lwip_htonl(0xc0a86901);
    lwip_setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    if (lwip_connect(s, (struct sockaddr*)a, sizeof(*a)) < 0 || lwip_send(s, &c, 1, 0) != 1)
        return say("phone: %s: no connection", what), 1;
    n = lwip_recv(s, &c, 1, 0);
    if (n >= 0 || errno != ECONNRESET)
        return say("phone: %s: not reset (%d, errno %d)", what, n, errno), 1;
    say("phone: %s: reset", what);
    lwip_close(s);
    return 0;
}

static int phone(void)
{
    struct sockaddr_in a;
    struct wl_up up;
    unsigned char b[200];
    ip4_addr_t ip, mask, gw;
    pthread_t t;
    int s, sent = 0, got = 0, i;
    static unsigned char out[1 << 20], in[1 << 20];
    g_fd = unix_serve(g_path);
    if (g_fd < 0)
        return say("phone: no link socket"), 1;
    record(WL_HELLO, WIFI_LINK_HELLO, (unsigned)strlen(WIFI_LINK_HELLO));
    memset(&up, 0, sizeof(up));
    up.channel = 36;
    memcpy(up.bssid, CAR, 6);
    up.security = 2;
    strcpy(up.ssid, "NBT-CarPlay");
    strcpy(up.passphrase, "correct horse battery");
    memcpy(up.ip, "\xc0\xa8\x69\x01", 4);
    memcpy(up.netmask, "\xff\xff\xff\x00", 4);
    i = (int)wl_up_put(b, sizeof(b), &up);
    record(WL_LINK_UP, b + 3, (unsigned)i - 3);
    record(WL_LEASE, "\x5a\xaa\xbb\xcc\xdd\xee\xc0\xa8\x69\x0a", 10);
    net_init();
    IP4_ADDR(&ip, 192, 168, 105, 10);
    IP4_ADDR(&mask, 255, 255, 255, 0);
    IP4_ADDR(&gw, 0, 0, 0, 0);
    LOCK_TCPIP_CORE();
    netif_add(&g_ph, &ip, &mask, &gw, 0, ph_setup, tcpip_input);
    netif_set_default(&g_ph);
    netif_set_up(&g_ph);
    netif_set_link_up(&g_ph);
    UNLOCK_TCPIP_CORE();
    pthread_create(&t, 0, ph_reader, 0);
    sleep(1);
    memset(&a, 0, sizeof(a));
    a.sin_len = sizeof(a);
    a.sin_family = AF_INET;
    a.sin_port = lwip_htons(7000);
    a.sin_addr.s_addr = lwip_htonl(0xc0a86901);
    s = lwip_socket(AF_INET, SOCK_STREAM, 0);
    if (lwip_connect(s, (struct sockaddr*)&a, sizeof(a)) < 0)
        return say("phone: connect to 192.168.105.1:7000 failed"), 1;
    say("phone: connected to the car over IPv4 (ARP done)");
    for (i = 0; i < (int)sizeof(out); ++i)
        out[i] = (unsigned char)rand();
    while (sent < (int)sizeof(out) || got < (int)sizeof(out)) {
        if (sent < (int)sizeof(out)) {
            const int k = (int)sizeof(out) - sent < 30000 ? (int)sizeof(out) - sent : 30000;
            const int n = lwip_send(s, out + sent, (size_t)k, MSG_DONTWAIT);
            if (n > 0)
                sent += n;
        }
        {
            const int n = lwip_recv(s, in + got, sizeof(in) - (size_t)got, MSG_DONTWAIT);
            if (n > 0)
                got += n;
            else
                usleep(1000);
        }
    }
    lwip_close(s);
    if (memcmp(in, out, sizeof(out)))
        return say("phone: echo differs"), 1;
    say("phone: 1 MB echoed over TCP, identical");
    {
        int u = lwip_socket(AF_INET, SOCK_DGRAM, 0);
        char r[64];
        struct timeval tv = {5, 0};
        a.sin_port = lwip_htons(7001);
        lwip_setsockopt(u, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        lwip_sendto(u, "datagram", 8, 0, (struct sockaddr*)&a, sizeof(a));
        if (lwip_recv(u, r, sizeof(r), 0) != 8 || memcmp(r, "datagram", 8))
            return say("phone: no UDP echo"), 1;
        say("phone: UDP echoed");
        lwip_close(u);
    }
    {   /* mDNS: "PTR _airplay._tcp.local?" to 224.0.0.251:5353 from another port: a legacy answer comes back to us */
        static const unsigned char q[] = {0x12, 0x34, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 8,   '_', 'a', 'i', 'r', 'p',
                                          'l',  'a',  'y', 4, '_', 't', 'c', 'p', 5, 'l', 'o', 'c', 'a', 'l', 0, 0,
                                          12,   0,    1};
        int u = lwip_socket(AF_INET, SOCK_DGRAM, 0), n;
        struct timeval tv = {5, 0};
        unsigned char r[1500];
        a.sin_port = lwip_htons(5353);
        a.sin_addr.s_addr = lwip_htonl(0xe00000fb);
        lwip_setsockopt(u, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        lwip_sendto(u, q, sizeof(q), 0, (struct sockaddr*)&a, sizeof(a));
        n = lwip_recv(u, r, sizeof(r), 0);
        /* the A record's data at the end: 192.168.105.1 */
        if (n < 40 || r[0] != 0x12 || r[1] != 0x34 || !(r[2] & 0x80) || memcmp(r + n - 4, "\xc0\xa8\x69\x01", 4))
            return say("phone: no mDNS answer (%d bytes)", n), 1;
        say("phone: mDNS answer for _airplay._tcp.local over multicast (%d bytes, A 192.168.105.1)", n);
        lwip_close(u);
    }
    if (keep_alive(&a) || reset_by_car(&a, "the car hangs up") || reset_by_car(&a, "the next run ends the old connection"))
        return 1;
    return 0;
}

int main(void)
{
    int st = 1;
    pid_t pid;
    setvbuf(stdout, 0, _IOLBF, 0);
    cp_random_init();
    snprintf(g_path, sizeof(g_path), "/tmp/nbt-wifi-test-%d.sock", (int)getpid());
    setenv("NBT_WIFI_SOCKET", g_path, 1);
    unlink(g_path);
    pid = fork();
    if (!pid)
        _exit(phone());
    alarm(60);
    {
        const int c = car();
        waitpid(pid, &st, 0);
        unlink(g_path);
        printf("%s\n", !c && WIFEXITED(st) && !WEXITSTATUS(st) ? "WIFI LINK TEST OK" : "WIFI LINK TEST FAILED");
        return !(!c && WIFEXITED(st) && !WEXITSTATUS(st));
    }
}
