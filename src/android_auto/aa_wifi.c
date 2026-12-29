/* Wireless Android Auto transport over nbt_wifi's Unix socket (src/wifi/wifi_link.h) and lwIP.
 *
 * Brings up a userspace lwIP IPv4 interface (192.168.105.1/24) over nbt_wifi's Ethernet frame socket
 * and accepts/connects Android Auto TCP on port 5277:
 *   - Server mode: listens on 192.168.105.1:5277 for standard Wireless Android Auto incoming connections.
 *   - Client mode: when DHCP leases an IP to the phone (WL_LEASE), also tries connecting to <phone_ip>:5277
 *     so Android Auto's built-in Developer Settings -> "Start head unit server" works immediately.
 *
 * The phone is told about the network and the port over Bluetooth by nbt_btlink, before this program runs.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#include "lwip/etharp.h"
#include "lwip/ip4_addr.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/tcpip.h"
#include "netif/ethernet.h"

#include "aa_video_capture.h"
#include "aa_wifi.h"
#include "nbt_devices.h"
#include "../wifi/wifi_link.h"

#define AA_WIFI_PORT 5277

int aa_tcp_listen(unsigned short port);
int aa_tcp_accept(int lfd, unsigned char peer_ip[4], unsigned short* peer_port);
int aa_tcp_connect(const unsigned char ip[4], unsigned short port);
void aa_tcp_setup_session(int fd);
int aa_tcp_transfer(void* context, int input, unsigned char* data, unsigned* size);
void aa_tcp_close(int fd);
int aa_tcp_recv_tmo(int fd, void* buf, int len, int ms);
int aa_tcp_send_all(int fd, const void* buf, int len);
void aa_tcp_set_nodelay(int fd);

static volatile sig_atomic_t g_stop;
static struct netif g_netif;
static int g_added;
static pthread_mutex_t g_m = PTHREAD_MUTEX_INITIALIZER;
static int g_sock = -1;
static struct wl_up g_up;
static volatile int g_up_now;
static volatile int g_have_ip;
static unsigned char g_phone_ip[4];
static long long g_lease_ms;
static volatile int g_run;
static const char* g_sock_path;

static void on_sig(int s)
{
    (void)s;
    g_stop = 1;
}

static long long now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

void cond_init_mono(pthread_cond_t* c)
{
    pthread_condattr_t a;
    pthread_condattr_init(&a);
    pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
    pthread_cond_init(c, &a);
    pthread_condattr_destroy(&a);
}

void deadline_mono(struct timespec* t, unsigned ms)
{
    clock_gettime(CLOCK_MONOTONIC, t);
    t->tv_sec += ms / 1000;
    t->tv_nsec += (long)(ms % 1000) * 1000000L;
    if (t->tv_nsec >= 1000000000L) {
        ++t->tv_sec;
        t->tv_nsec -= 1000000000L;
    }
}

unsigned int cp_rand32(void)
{
    unsigned int v = 0;
    FILE* f = fopen("/dev/urandom", "rb");
    if (f) {
        if (fread(&v, sizeof(v), 1, f) != 1)
            v = 0;
        fclose(f);
    }
    if (!v) {
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        v = (unsigned int)(t.tv_nsec ^ (t.tv_sec << 16) ^ (unsigned)getpid());
    }
    return v;
}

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

static err_t link_output(struct netif* netif, struct pbuf* p)
{
    unsigned char f[1600];
    (void)netif;
    if (p->tot_len > sizeof(f) || !g_up_now)
        return ERR_OK;
    pbuf_copy_partial(p, f, p->tot_len, 0);
    send_record(WL_FRAME_TO_AIR, f, p->tot_len);
    return ERR_OK;
}

static err_t netif_setup(struct netif* netif)
{
    netif->name[0] = 'a';
    netif->name[1] = 'a';
    netif->hwaddr_len = 6;
    memcpy(netif->hwaddr, g_up.bssid, 6);
    netif->mtu = 1500;
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET;
    netif->output = etharp_output;
    netif->linkoutput = link_output;
    return ERR_OK;
}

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
            puts("AA_WIFI_NETIF_FAILED");
            return;
        }
        g_added = 1;
        netif_set_default(&g_netif);
    } else {
        netif_set_down(&g_netif);
        memcpy(g_netif.hwaddr, g_up.bssid, 6);
        netif_set_addr(&g_netif, &ip, &mask, &gw);
    }
    netif_set_up(&g_netif);
    netif_set_link_up(&g_netif);
    UNLOCK_TCPIP_CORE();
    g_up_now = 1;
    printf("AA_WIFI_LINK_UP ssid=\"%s\" ch=%u ip=%u.%u.%u.%u\n", g_up.ssid, g_up.channel,
           g_up.ip[0], g_up.ip[1], g_up.ip[2], g_up.ip[3]);
}

static void take_down(const char* why)
{
    if (!g_up_now)
        return;
    g_up_now = 0;
    pthread_mutex_lock(&g_m);
    g_have_ip = 0;
    g_lease_ms = 0;
    pthread_mutex_unlock(&g_m);
    LOCK_TCPIP_CORE();
    if (g_added)
        netif_set_link_down(&g_netif);
    UNLOCK_TCPIP_CORE();
    printf("AA_WIFI_LINK_DOWN reason=%s\n", why);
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
}

static void* link_thread(void* arg)
{
    static struct wl_reader r;
    unsigned char b[4096];
    int said = 0;
    const char* path = g_sock_path && *g_sock_path ? g_sock_path
                       : getenv("NBT_WIFI_SOCKET") ? getenv("NBT_WIFI_SOCKET")
                       : WIFI_LINK_PATH;
    (void)arg;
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
                printf("AA_WIFI_WAITING_FOR_NBT_WIFI path=%s\n", path);
            usleep(500000);
            continue;
        }
        said = 0;
        {
            const int sbuf = 262144;
            setsockopt(s, SOL_SOCKET, SO_SNDBUF, &sbuf, sizeof(sbuf));
            setsockopt(s, SOL_SOCKET, SO_RCVBUF, &sbuf, sizeof(sbuf));
        }
        pthread_mutex_lock(&g_m);
        g_sock = s;
        pthread_mutex_unlock(&g_m);
        send_record(WL_HELLO, WIFI_LINK_HELLO, (unsigned)strlen(WIFI_LINK_HELLO));
        puts("AA_WIFI_CONNECTED_TO_NBT_WIFI");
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
                            got = -1;
                            break;
                        }
                    } else if (type == WL_FRAME_TO_STACK) {
                        frame_in(p, len);
                    } else if (type == WL_LINK_UP) {
                        struct wl_up up;
                        if (!wl_up_get(p, len, &up)) {
                            g_up = up;
                            bring_up();
                        }
                    } else if (type == WL_LINK_DOWN) {
                        take_down("ap-down");
                    } else if (type == WL_STA_JOINED && len == 6) {
                        printf("AA_WIFI_PHONE_JOINED mac=%02x:%02x:%02x:%02x:%02x:%02x\n",
                               p[0], p[1], p[2], p[3], p[4], p[5]);
                    } else if (type == WL_STA_LEFT && len >= 6) {
                        pthread_mutex_lock(&g_m);
                        g_have_ip = 0;
                        g_lease_ms = 0;
                        pthread_mutex_unlock(&g_m);
                        puts("AA_WIFI_PHONE_LEFT");
                    } else if (type == WL_LEASE && len == 10) {
                        pthread_mutex_lock(&g_m);
                        memcpy(g_phone_ip, p + 6, 4);
                        g_have_ip = 1;
                        g_lease_ms = now_ms();
                        pthread_mutex_unlock(&g_m);
                        printf("AA_WIFI_PHONE_LEASE ip=%u.%u.%u.%u\n", p[6], p[7], p[8], p[9]);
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
        take_down("socket-closed");
        usleep(500000);
    }
    return 0;
}

static void tcpip_ready(void* arg)
{
    *(volatile int*)arg = 1;
}

/* ---- Web UI relay (192.168.105.1:<port> -> 127.0.0.1:<port>) for Wireless Android Auto ---- */
#define AA_WEB_RT "/var/opt/hmi/data/rw/NbtAndroidAutoRT/"
#define AA_WEB_MAX 10
struct aa_web_relay {
    int phone, car;
    volatile int over;
    int threads;
};
static pthread_mutex_t g_web_m = PTHREAD_MUTEX_INITIALIZER;
static int g_web_relays;

static void aa_web_leave(struct aa_web_relay* r)
{
    int last;
    r->over = 1;
    shutdown(r->car, SHUT_RDWR);
    pthread_mutex_lock(&g_web_m);
    last = --r->threads == 0;
    if (last)
        --g_web_relays;
    pthread_mutex_unlock(&g_web_m);
    if (last) {
        aa_tcp_close(r->phone);
        close(r->car);
        free(r);
    }
}

static void* aa_web_to_car(void* arg)
{
    struct aa_web_relay* r = (struct aa_web_relay*)arg;
    char b[4096];
    while (!r->over && !g_stop) {
        const int n = aa_tcp_recv_tmo(r->phone, b, (int)sizeof(b), 1000);
        int at = 0;
        if (n == -2)
            continue;
        if (n <= 0)
            break;
        while (at < n) {
            const int k = (int)send(r->car, b + at, (size_t)(n - at), 0);
            if (k <= 0 && !(k < 0 && errno == EINTR))
                break;
            at += k > 0 ? k : 0;
        }
        if (at < n)
            break;
    }
    aa_web_leave(r);
    return 0;
}

static void* aa_web_to_phone(void* arg)
{
    struct aa_web_relay* r = (struct aa_web_relay*)arg;
    char b[8192];
    while (!r->over && !g_stop) {
        const int n = (int)recv(r->car, b, sizeof(b), 0);
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
            continue;
        if (n <= 0 || aa_tcp_send_all(r->phone, b, n) != 0)
            break;
    }
    aa_web_leave(r);
    return 0;
}

static unsigned short aa_web_port(void)
{
    FILE* f = fopen(AA_WEB_RT "remote.conf", "r");
    char line[256];
    unsigned v = 8000, x;
    if (!f)
        return (unsigned short)v;
    while (fgets(line, sizeof(line), f)) {
        char* p = line;
        while (*p == ' ' || *p == '\t')
            ++p;
        if (!strncmp(p, "port", 4) && (p[4] == '=' || p[4] == ' ' || p[4] == '\t')) {
            char* eq = strchr(p + 4, '=');
            if (eq && sscanf(eq + 1, "%u", &x) == 1 && x >= 1 && x <= 65535)
                v = x;
        }
    }
    fclose(f);
    return (unsigned short)v;
}

static void* aa_web_thread(void* arg)
{
    unsigned short p = 0;
    int lfd = -1;
    (void)arg;
    while (!g_stop && g_run) {
        if (!g_up_now || access(AA_WEB_RT "web-server", F_OK) != 0) {
            if (lfd >= 0) {
                aa_tcp_close(lfd);
                lfd = -1;
            }
            usleep(500000);
            continue;
        }
        if (lfd < 0) {
            p = aa_web_port();
            lfd = aa_tcp_listen(p);
            if (lfd < 0) {
                usleep(1000000);
                continue;
            }
            printf("AA_WIFI_WEB_RELAY listening port=%u -> 127.0.0.1:%u\n", (unsigned)p, (unsigned)p);
        }
        {
            unsigned char peer_ip[4];
            unsigned short peer_port = 0;
            int cfd = aa_tcp_accept(lfd, peer_ip, &peer_port);
            int sfd;
            struct sockaddr_in a;
            struct timeval tv;
            int one = 1;
            struct aa_web_relay* r;
            pthread_t t1, t2;
            if (cfd < 0)
                continue;
            pthread_mutex_lock(&g_web_m);
            if (g_web_relays >= AA_WEB_MAX) {
                pthread_mutex_unlock(&g_web_m);
                aa_tcp_close(cfd);
                continue;
            }
            ++g_web_relays;
            pthread_mutex_unlock(&g_web_m);
            sfd = socket(AF_INET, SOCK_STREAM, 0);
            memset(&a, 0, sizeof(a));
            a.sin_family = AF_INET;
            a.sin_port = htons(p);
            a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            if (sfd < 0 || connect(sfd, (struct sockaddr*)&a, sizeof(a)) < 0) {
                if (sfd >= 0)
                    close(sfd);
                aa_tcp_close(cfd);
                pthread_mutex_lock(&g_web_m);
                --g_web_relays;
                pthread_mutex_unlock(&g_web_m);
                continue;
            }
            setsockopt(sfd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
            tv.tv_sec = 1;
            tv.tv_usec = 0;
            setsockopt(sfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
            aa_tcp_set_nodelay(cfd);
            r = (struct aa_web_relay*)calloc(1, sizeof(*r));
            if (!r) {
                close(sfd);
                aa_tcp_close(cfd);
                pthread_mutex_lock(&g_web_m);
                --g_web_relays;
                pthread_mutex_unlock(&g_web_m);
                continue;
            }
            r->phone = cfd;
            r->car = sfd;
            r->threads = 2;
            if (pthread_create(&t1, 0, aa_web_to_car, r) != 0) {
                r->threads = 1;
                aa_web_leave(r);
                continue;
            }
            pthread_detach(t1);
            if (pthread_create(&t2, 0, aa_web_to_phone, r) != 0) {
                aa_web_leave(r);
                continue;
            }
            pthread_detach(t2);
        }
    }
    if (lfd >= 0)
        aa_tcp_close(lfd);
    return 0;
}

int nbt_aa_wifi_run(const char* sock_path, const char* prefix)
{
    static volatile int lwip_ok;
    pthread_t lt;
    int listen_fd = -1, peer_fd = -1, rc = 3;
    long long next_connect = 0;

    signal(SIGPIPE, SIG_IGN);
    signal(SIGTERM, on_sig);
    signal(SIGINT, on_sig);

    if (!lwip_ok) {
        tcpip_init(tcpip_ready, (void*)&lwip_ok);
        while (!lwip_ok)
            usleep(5000);
    }

    g_sock_path = sock_path;
    g_run = 1;
    if (pthread_create(&lt, 0, link_thread, 0) != 0)
        return 2;
    pthread_detach(lt);
    {
        pthread_t wt;
        if (pthread_create(&wt, 0, aa_web_thread, 0) == 0)
            pthread_detach(wt);
    }

    puts("AA_WIFI_WAITING_FOR_AP");
    while (!g_stop && !g_up_now)
        usleep(100000);
    if (g_stop)
        goto done;

    listen_fd = aa_tcp_listen(AA_WIFI_PORT);
    if (listen_fd < 0) {
        puts("AA_WIFI_BIND_LISTEN_FAILED");
        goto done;
    }
    printf("AA_WIFI_LISTENING port=%d (also probing leased phone:%d for Head Unit Server)\n",
           AA_WIFI_PORT, AA_WIFI_PORT);
    next_connect = now_ms() + 8000;

    while (!g_stop && g_up_now) {
        unsigned char ip[4];
        unsigned short port = 0;
        peer_fd = aa_tcp_accept(listen_fd, ip, &port);
        if (peer_fd >= 0) {
            printf("AA_WIFI_CONNECTED mode=incoming peer=%u.%u.%u.%u:%u\n",
                   ip[0], ip[1], ip[2], ip[3], (unsigned)port);
        } else if (now_ms() >= next_connect) {
            const long long now = now_ms();
            long long lease_ms = 0;
            int have_ip = 0;
            pthread_mutex_lock(&g_m);
            have_ip = g_have_ip;
            lease_ms = g_lease_ms;
            if (have_ip) {
                memcpy(ip, g_phone_ip, 4);
            } else {
                ip[0] = g_up.ip[0];
                ip[1] = g_up.ip[1];
                ip[2] = g_up.ip[2];
                ip[3] = 10;   /* fallback: first DHCP pool IP if station stayed connected across restart */
            }
            pthread_mutex_unlock(&g_m);
            /* Give inbound Wireless AA ~8 s after DHCP lease before probing Head Unit Server. */
            if (have_ip && lease_ms > 0 && now - lease_ms < 8000) {
                next_connect = lease_ms + 8000;
            } else {
                next_connect = now + 2000;
                peer_fd = aa_tcp_connect(ip, AA_WIFI_PORT);
                if (peer_fd >= 0) {
                    printf("AA_WIFI_CONNECTED mode=headunit-server peer=%u.%u.%u.%u:%d\n",
                           ip[0], ip[1], ip[2], ip[3], AA_WIFI_PORT);
                }
            }
        }
        if (peer_fd >= 0) {
            unlink(NBT_AA_PHONE);   /* it came: from here on this is a session */
            send_record(WL_SESSION, "\1", 1);
            aa_tcp_setup_session(peer_fd);
            rc = nbt_video_capture_run(aa_tcp_transfer, &peer_fd, prefix ? prefix : "/fs/ram3/nbt-aa-wifi");
            aa_tcp_close(peer_fd);
            peer_fd = -1;
            printf("AA_WIFI_SESSION_END rc=%d\n", rc);
            break;
        }
    }

done:
    aa_tcp_close(listen_fd);
    g_run = 0;
    return rc;
}
