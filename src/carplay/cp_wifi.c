/* nbt_carplay, local wireless mode (docs/WIRELESS-LOCAL-WIFI.md): the lwIP interface on the USB Wi-Fi stick's network,
 * through nbt_wifi's socket (src/wifi/wifi_link.h): Ethernet frames both ways, the access point's data (SSID,
 * passphrase, channel, BSSID, our address 192.168.105.1/24).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 * (license and the section 7 permission for the head unit's libraries: NOTICE.md, "GPLv3 parts")
 *
 * A thread connects to the socket (again every 0.5 s while nbt_wifi is not there, also after it went: nbt_wifi may
 * come up later than us, or restart), says hello and reads records. The first LINK_UP adds the interface (its MAC
 * address = the BSSID, IPv4 192.168.105.1/24 and an IPv6 link-local address); a LINK_DOWN or a broken socket takes
 * its link down (the session ends: wifi_link_lost()); a later LINK_UP takes it up again.
 */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include "lwip/etharp.h"
#include "lwip/ethip6.h"
#include "lwip/ip4_addr.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/tcpip.h"
#include "netif/ethernet.h"
#include "cp.h"
#include "cp_clock.h"
#include "cp_mdns.h"
#include "../wifi/wifi_link.h"

static struct netif g_netif;
static int g_added;
static pthread_mutex_t g_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_c;
static int g_sock = -1;
static struct wl_up g_up;
static volatile int g_up_now;          /* the access point is up and the interface with it */
static volatile int g_ever_up;
static volatile unsigned g_downs;      /* LINK_DOWN / socket lost after an up */
static volatile int g_station;         /* a station is through WPA2 */
static unsigned char g_station_mac[6], g_station_ip[4];
static volatile long long g_lease_ms;  /* ms_now() of the latest DHCP ACK */
static volatile int g_run;
static char g_address[20];
static unsigned long long g_in, g_out, g_out_dropped;

static int send_record(unsigned type, const void* p, unsigned n)
{
    unsigned char b[3 + WL_MAX];
    const unsigned k = wl_put(b, sizeof(b), type, p, n);
    unsigned at = 0;
    int rc = 0;
    pthread_mutex_lock(&g_m);
    if (g_sock < 0 || !k)
        rc = -1;
    while (!rc && at < k) {
        const ssize_t r = send(g_sock, b + at, k - at, 0);
        if (r <= 0)
            rc = -1;
        else
            at += (unsigned)r;
    }
    pthread_mutex_unlock(&g_m);
    return rc;
}

/* lwIP -> nbt_wifi (lwIP's thread) */
static err_t link_output(struct netif* netif, struct pbuf* p)
{
    unsigned char f[1600];
    (void)netif;
    if (p->tot_len > sizeof(f) || !g_up_now) {
        ++g_out_dropped;
        return ERR_OK;
    }
    pbuf_copy_partial(p, f, p->tot_len, 0);
    if (send_record(WL_FRAME_TO_AIR, f, p->tot_len))
        ++g_out_dropped;
    else
        ++g_out;
    return ERR_OK;
}

static err_t netif_setup(struct netif* netif)
{
    netif->name[0] = 'w';
    netif->name[1] = 'i';
    netif->hwaddr_len = 6;
    memcpy(netif->hwaddr, g_up.bssid, 6);
    netif->mtu = 1500;
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET | NETIF_FLAG_MLD6;
    netif->output = etharp_output;
    netif->output_ip6 = ethip6_output;
    netif->linkoutput = link_output;
    return ERR_OK;
}

/* LINK_UP: the interface added (the first time) or taken up again with this address */
static void bring_up(void)
{
    ip4_addr_t ip, mask, gw;
    IP4_ADDR(&ip, g_up.ip[0], g_up.ip[1], g_up.ip[2], g_up.ip[3]);
    IP4_ADDR(&mask, g_up.netmask[0], g_up.netmask[1], g_up.netmask[2], g_up.netmask[3]);
    IP4_ADDR(&gw, 0, 0, 0, 0);
    LOCK_TCPIP_CORE();
    if (!g_added) {
        if (!netif_add(&g_netif, &ip, &mask, &gw, 0, netif_setup, tcpip_input)) {
            UNLOCK_TCPIP_CORE();
            say("wifi-link: no network interface");
            return;
        }
        g_added = 1;
        netif_set_default(&g_netif);
        netif_create_ip6_linklocal_address(&g_netif, 1);
        netif_ip6_addr_set_state(&g_netif, 0, IP6_ADDR_PREFERRED);
    } else {
        netif_set_down(&g_netif);
        memcpy(g_netif.hwaddr, g_up.bssid, 6);
        netif_set_addr(&g_netif, &ip, &mask, &gw);
    }
    netif_set_up(&g_netif);
    netif_set_link_up(&g_netif);
    UNLOCK_TCPIP_CORE();
    snprintf(g_address, sizeof(g_address), "%u.%u.%u.%u", g_up.ip[0], g_up.ip[1], g_up.ip[2], g_up.ip[3]);
    pthread_mutex_lock(&g_m);
    g_up_now = 1;
    g_ever_up = 1;
    pthread_cond_broadcast(&g_c);
    pthread_mutex_unlock(&g_m);
}

static void take_down(const char* why)
{
    if (!g_up_now)
        return;
    g_up_now = 0;
    g_station = 0;
    g_lease_ms = 0;
    ++g_downs;
    LOCK_TCPIP_CORE();
    if (g_added)
        netif_set_link_down(&g_netif);
    UNLOCK_TCPIP_CORE();
    say("wifi-link: the access point is down (%s)", why);
}

static void frame_in(const unsigned char* f, unsigned n)
{
    struct pbuf* p;
    if (!g_added || !g_up_now || n < 14 || n > 1600)
        return;
    p = pbuf_alloc(PBUF_RAW, (u16_t)n, PBUF_POOL);
    if (!p)
        return;
    pbuf_take(p, f, (u16_t)n);
    if (g_netif.input(p, &g_netif) != ERR_OK)
        pbuf_free(p);
    else
        ++g_in;
}

static void* run(void* arg)
{
    static struct wl_reader r;
    unsigned char b[4096];
    int said = 0;
    (void)arg;
    const char* path = getenv("NBT_WIFI_SOCKET") ? getenv("NBT_WIFI_SOCKET") : WIFI_LINK_PATH;   /* tests */
    while (g_run && !g_stop) {
        struct sockaddr_un a;
        int s = socket(AF_UNIX, SOCK_STREAM, 0), hello = 0;
        memset(&a, 0, sizeof(a));
        a.sun_family = AF_UNIX;
        snprintf(a.sun_path, sizeof(a.sun_path), "%s", path);
        if (s < 0 || connect(s, (struct sockaddr*)&a, sizeof(a)) < 0) {
            if (s >= 0)
                close(s);
            if (!said++)
                say("wifi-link: waiting for nbt_wifi (%s)", path);
            sleep_ms(500);
            continue;
        }
        said = 0;
        pthread_mutex_lock(&g_m);
        g_sock = s;
        pthread_mutex_unlock(&g_m);
        send_record(WL_HELLO, WIFI_LINK_HELLO, (unsigned)strlen(WIFI_LINK_HELLO));
        say("wifi-link: connected to nbt_wifi");
        wl_init(&r);
        for (;;) {
            const ssize_t n = recv(s, b, sizeof(b), 0);
            unsigned at = 0, type, len;
            const unsigned char* p;
            int got = 0;
            if (n <= 0)
                break;
            while (at < (unsigned)n) {
                at += wl_feed(&r, b + at, (unsigned)n - at);
                while ((got = wl_next(&r, &type, &p, &len)) == 1) {
                    if (!hello) {
                        hello = type == WL_HELLO && len == strlen(WIFI_LINK_HELLO) &&
                                !memcmp(p, WIFI_LINK_HELLO, len);
                        if (!hello) {
                            say("wifi-link: not nbt_wifi's hello");
                            got = -1;
                            break;
                        }
                    } else if (type == WL_FRAME_TO_STACK)
                        frame_in(p, len);
                    else if (type == WL_LINK_UP) {
                        struct wl_up up;
                        if (!wl_up_get(p, len, &up)) {
                            g_up = up;
                            say("wifi-link: access point \"%s\" on channel %u, BSSID %02x:%02x:%02x:%02x:%02x:%02x, "
                                "our address %u.%u.%u.%u", up.ssid, up.channel, up.bssid[0], up.bssid[1], up.bssid[2],
                                up.bssid[3], up.bssid[4], up.bssid[5], up.ip[0], up.ip[1], up.ip[2], up.ip[3]);
                            bring_up();
                        }
                    } else if (type == WL_LINK_DOWN)
                        take_down(len && p[0] == WL_DOWN_UNPLUGGED ? "the stick was unplugged"
                                  : len && p[0] == WL_DOWN_ERROR   ? "nbt_wifi reset the stick"
                                                                   : "nbt_wifi stopped it");
                    else if (type == WL_STA_JOINED && len == 6) {
                        memcpy(g_station_mac, p, 6);
                        g_station = 1;
                        say("wifi-link: iPhone %02x:%02x:%02x:%02x:%02x:%02x on our Wi-Fi (WPA2 done)", p[0], p[1],
                            p[2], p[3], p[4], p[5]);
                        if (!airplay_sessions())
                            mdns_reannounce();
                    } else if (type == WL_STA_LEFT && len >= 6) {
                        g_station = 0;
                        g_lease_ms = 0;
                        say("wifi-link: the iPhone left our Wi-Fi (reason %u)", len >= 8 ? (unsigned)p[6] << 8 | p[7]
                                                                                       : 0u);
                    } else if (type == WL_LEASE && len == 10) {
                        memcpy(g_station_ip, p + 6, 4);
                        g_lease_ms = ms_now();
                        say("wifi-link: DHCP gave the iPhone %u.%u.%u.%u", p[6], p[7], p[8], p[9]);
                        if (!airplay_sessions())
                            mdns_reannounce();
                    }
                }
                if (got < 0)
                    break;
            }
            if (got < 0)
                break;
        }
        pthread_mutex_lock(&g_m);
        close(s);
        g_sock = -1;
        pthread_mutex_unlock(&g_m);
        take_down("nbt_wifi's socket closed");
        say("wifi-link: %llu frames in, %llu out, %llu dropped", g_in, g_out, g_out_dropped);
        sleep_ms(500);
    }
    return 0;
}

int wifi_link_start(void)
{
    pthread_t t;
    cond_init_mono(&g_c);
    g_run = 1;
    if (pthread_create(&t, 0, run, 0))
        return -1;
    pthread_detach(t);
    return 0;
}

int wifi_link_wait(struct wl_up* up, int timeout_ms)
{
    const long long until = ms_now() + timeout_ms;
    pthread_mutex_lock(&g_m);
    while (!g_up_now && !g_stop && (timeout_ms < 0 || ms_now() < until)) {
        struct timespec t;
        deadline_mono(&t, 500);
        pthread_cond_timedwait(&g_c, &g_m, &t);
    }
    if (g_up_now && up)
        *up = g_up;
    pthread_mutex_unlock(&g_m);
    return g_up_now ? 0 : -1;
}

int wifi_link_is_up(void)
{
    return g_up_now;
}

unsigned wifi_link_downs(void)
{
    return g_downs;
}

const char* wifi_link_address(void)
{
    return g_address;
}

int wifi_link_station(unsigned char mac[6])
{
    if (g_station && mac)
        memcpy(mac, g_station_mac, 6);
    return g_station;
}

long long wifi_link_lease_ms(void)
{
    return g_lease_ms;
}

void wifi_link_beacons(unsigned seconds)
{
    unsigned char b[2] = {(unsigned char)(seconds >> 8), (unsigned char)seconds};
    send_record(WL_BEACONS, b, 2);
}
