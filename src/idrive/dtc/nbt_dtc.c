/* nbt_dtc - read the fault memory (DTCs) of the car's control units from the head unit itself. READ ONLY.
 * Sends only UDS 19 02 FF (ReadDTCInformation, reportDTCByStatusMask) to each unit through the gateway's HSFZ port 6801,
 * the same channel as the laptop script scripts/read_dtc.py. Never clears codes, never changes a diagnostic session,
 * never writes anything to a control unit.
 *
 *   nbt_dtc                     gateway from the file "gateway" in the package folder, else the 6811 broadcast;
 *                               reads the usual F-series units
 *   nbt_dtc <ip>                use this gateway address
 *   nbt_dtc -a                  ask every address 0x00..0x7F (slower)
 *   nbt_dtc -c                  compact output for the scrollable iDrive Fault codes screen
 *   nbt_dtc -e 12 -e 60         only these addresses (hex)
 *   nbt_dtc -t 1500             wait up to this many ms for each unit (default 1500)
 *   nbt_dtc -o /fs/ram3/nbt-dtc.txt   also write the result to this file (written atomically: tmp + rename)
 *
 * HSFZ frame: u32 payload length | u16 control (0x0001 diagnostic, 0x0002 ack) | u8 source | u8 target | UDS bytes.
 * Run with the car parked. The descriptions of BMW's codes are not public: the code (e.g. 480A12) and its status are
 * shown. On the head unit: LD_LIBRARY_PATH=/lib:/opt/sys/lib:/boot/lib:/opt/hmi/lib ./nbt_dtc  (libsocket.so.3).
 * Also builds on Windows (MinGW, -lws2_32) for tests against a fake gateway; that is not used on the car.
 */
#ifndef _QNX_SOURCE
#define _QNX_SOURCE 1
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <errno.h>
#include <time.h>
#include <sys/types.h>
#include <sys/time.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#define sock_close closesocket
#else
#include <fcntl.h>
#include <unistd.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <ifaddrs.h>
#define sock_close close
#endif

#define TESTER 0xF4
#define GATEWAY_FILE "/var/opt/hmi/data/rw/NbtAndroidAutoRT/gateway"
#define RAM_GW_CACHE "/fs/ram3/nbt-zgw-ip"
#define RX_CAP 8192

struct unit { unsigned char addr; const char *name; const char *short_name; };
/* usual diagnostic addresses in F-series cars; names for orientation only (equipment differs), -a asks all */
static const struct unit kUnits[] = {
    {0x01, "ACSM (airbags)", "ACSM (airbags)"}, {0x10, "ZGM (central gateway)", "ZGM (gateway)"},
    {0x12, "DME (engine)", "DME (engine)"}, {0x13, "DME2 (engine, 2nd bank)", "DME2 (engine 2)"},
    {0x18, "EGS (gearbox)", "EGS (gearbox)"}, {0x1C, "ICM (chassis management)", "ICM (chassis)"},
    {0x29, "DSC (stability control)", "DSC (stability)"}, {0x30, "EPS (steering)", "EPS (steering)"},
    {0x3D, "HUD (head-up display)", "HUD (head-up)"}, {0x40, "CAS (car access)", "CAS (access)"},
    {0x56, "FZD (roof functions)", "FZD (roof)"}, {0x5D, "KAFAS (camera)", "KAFAS (camera)"},
    {0x60, "KOMBI (instrument cluster)", "KOMBI (cluster)"}, {0x63, "NBT / CIC (head unit)", "NBT (head unit)"},
    {0x64, "PDC (park distance)", "PDC (park dist)"}, {0x67, "ZBE (iDrive controller)", "ZBE (controller)"},
    {0x72, "FRM (footwell module)", "FRM (footwell)"}, {0x73, "CID (central display)", "CID (display)"},
    {0x78, "IHKA (climate)", "IHKA (climate)"}
};
#define N_UNITS ((int)(sizeof(kUnits) / sizeof(kUnits[0])))

static unsigned char g_rx[RX_CAP];
static int g_rxn = 0;
static FILE *g_out = NULL;

static long long now_ms(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (long long)tv.tv_sec * 1000 + tv.tv_usec / 1000;
}

static int wait_fd(int fd, int wr, int ms)
{
    fd_set set;
    struct timeval tv;
    if (ms < 0) ms = 0;
    FD_ZERO(&set);
    FD_SET(fd, &set);
    tv.tv_sec = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
    return select(fd + 1, wr ? NULL : &set, wr ? &set : NULL, NULL, &tv);
}

/* one line to stdout and, with -o, to the result file */
static void say(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    if (g_out) {
        va_start(ap, fmt);
        vfprintf(g_out, fmt, ap);
        va_end(ap);
    }
}

static const char *unit_name(unsigned addr)
{
    int i;
    for (i = 0; i < N_UNITS; ++i)
        if (kUnits[i].addr == addr) return kUnits[i].name;
    return "unit";
}

static const char *unit_short_name(unsigned addr)
{
    int i;
    for (i = 0; i < N_UNITS; ++i)
        if (kUnits[i].addr == addr) return kUnits[i].short_name;
    return "ECU";
}

static int is_self_hu_ident(const unsigned char *buf, int n)
{
    int i;
    for (i = 0; i + 9 <= n; ++i) {
        if (memcmp(buf + i, "DIAGADR63", 9) == 0) return 1;
        if (i + 10 <= n && memcmp(buf + i, "DIAG_ADR63", 10) == 0) return 1;
    }
    return 0;
}

struct local_iface {
    unsigned int addr;
    unsigned int bcast;
};
static struct local_iface g_ifaces[16];
static int g_nifaces = 0;

static void collect_local_ifaces(void)
{
    g_nifaces = 0;
#ifndef _WIN32
    {
        struct ifaddrs *ifa = NULL, *p;
        if (getifaddrs(&ifa) != 0) return;
        for (p = ifa; p && g_nifaces < 16; p = p->ifa_next) {
            unsigned int a, m = 0, b = 0;
            if (!p->ifa_addr || p->ifa_addr->sa_family != AF_INET) continue;
            if (!(p->ifa_flags & IFF_UP) || (p->ifa_flags & IFF_LOOPBACK)) continue;
            a = ((struct sockaddr_in *)p->ifa_addr)->sin_addr.s_addr;
            if (!a || (ntohl(a) >> 24) == 127) continue;
            if (p->ifa_netmask && p->ifa_netmask->sa_family == AF_INET)
                m = ((struct sockaddr_in *)p->ifa_netmask)->sin_addr.s_addr;
            if ((p->ifa_flags & IFF_BROADCAST) && p->ifa_broadaddr && p->ifa_broadaddr->sa_family == AF_INET)
                b = ((struct sockaddr_in *)p->ifa_broadaddr)->sin_addr.s_addr;
            if (!b && m) b = (a & m) | ~m;
            g_ifaces[g_nifaces].addr = a;
            g_ifaces[g_nifaces].bcast = b;
            ++g_nifaces;
        }
        freeifaddrs(ifa);
    }
#endif
}

static int is_own_ip(unsigned int addr)
{
    int i;
    if (!addr || (ntohl(addr) >> 24) == 127) return 1;
    for (i = 0; i < g_nifaces; ++i)
        if (g_ifaces[i].addr == addr) return 1;
    return 0;
}

/* HSFZ identification query (broadcast or unicast) on UDP 6811, optionally bound to a specific local interface IP so
 * QNX io-pkt routes out the car's OABR interface even when a USB-Ethernet adapter holds the default route.
 * Ignores replies from the head unit's own NbtDiagHuHighApp (DIAGADR63 / own IP) so only an external gateway matches. */
static int discover_bound(unsigned int bind_addr, unsigned int dest_addr, int wait_ms, struct in_addr *gw)
{
    static const unsigned char ident[6] = {0, 0, 0, 0, 0x00, 0x11};
    unsigned char buf[512];
    struct sockaddr_in loc, to, from;
    long long deadline;
#ifdef _WIN32
    int len = sizeof(from);
    char on = 1;
#else
    socklen_t len = sizeof(from);
    int on = 1;
#endif
    int s;
    if (!dest_addr || dest_addr == INADDR_NONE) return -1;
    s = (int)socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return -1;
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, (void *)&on, sizeof(on));
    if (bind_addr) {
        memset(&loc, 0, sizeof(loc));
        loc.sin_family = AF_INET;
        loc.sin_addr.s_addr = bind_addr;
        loc.sin_port = 0;
        if (bind(s, (struct sockaddr *)&loc, sizeof(loc)) < 0) {
            sock_close(s);
            return -1;
        }
    }
    memset(&to, 0, sizeof(to));
    to.sin_family = AF_INET;
    to.sin_port = htons(6811);
    to.sin_addr.s_addr = dest_addr;
    if (sendto(s, (const char *)ident, sizeof(ident), 0, (struct sockaddr *)&to, sizeof(to)) < 0) {
        sock_close(s);
        return -1;
    }
    deadline = now_ms() + wait_ms;
    for (;;) {
        long long left = deadline - now_ms();
        int r;
        if (left <= 0 || wait_fd(s, 0, (int)left) <= 0) break;
        len = sizeof(from);
        r = (int)recvfrom(s, (char *)buf, sizeof(buf), 0, (struct sockaddr *)&from, &len);
        if (r <= 0) break;
        if (!is_own_ip(from.sin_addr.s_addr) && !is_self_hu_ident(buf, r)) {
            sock_close(s);
            *gw = from.sin_addr;
            return 0;
        }
    }
    sock_close(s);
    return -1;
}

static int discover_all_ifaces(struct in_addr *gw)
{
    int i;
    unsigned int bcast_ll = inet_addr("169.254.255.255");
    unsigned int bcast_all = inet_addr("255.255.255.255");
    for (i = 0; i < g_nifaces; ++i) {
        unsigned int a = g_ifaces[i].addr, b = g_ifaces[i].bcast;
        if (b && discover_bound(a, b, 450, gw) == 0) return 0;
        if ((ntohl(a) >> 16) == 0xA9FEu && b != bcast_ll && discover_bound(a, bcast_ll, 350, gw) == 0) return 0;
        if (b != bcast_all && discover_bound(a, bcast_all, 300, gw) == 0) return 0;
    }
    if (discover_bound(0, bcast_ll, 450, gw) == 0) return 0;
    if (discover_bound(0, bcast_all, 350, gw) == 0) return 0;
    return -1;
}

/* the gateway address stored in path (one line), -1 if none */
static int gateway_from_path(const char *path, struct in_addr *gw)
{
    char line[64];
    size_t n;
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    if (!fgets(line, sizeof(line), f)) { fclose(f); return -1; }
    fclose(f);
    n = strlen(line);
    while (n && (line[n - 1] == '\n' || line[n - 1] == '\r' || line[n - 1] == ' ')) line[--n] = 0;
    gw->s_addr = inet_addr(line);
    return gw->s_addr == INADDR_NONE || !n || is_own_ip(gw->s_addr) ? -1 : 0;
}

static void save_ram_gw(struct in_addr gw)
{
    FILE *f = fopen(RAM_GW_CACHE, "w");
    if (f) {
        fprintf(f, "%s\n", inet_ntoa(gw));
        fclose(f);
    }
}

static int connect_gateway_timeout(struct sockaddr_in *gw, int timeout_ms)
{
    int s = (int)socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return -1;
#ifdef _WIN32
    (void)timeout_ms;
    if (connect(s, (struct sockaddr *)gw, sizeof(*gw)) != 0) { sock_close(s); return -1; }
#else
    {
        int flags = fcntl(s, F_GETFL, 0), err = 0;
        socklen_t elen = sizeof(err);
        fcntl(s, F_SETFL, flags | O_NONBLOCK);
        if (connect(s, (struct sockaddr *)gw, sizeof(*gw)) < 0 && errno != EINPROGRESS) { sock_close(s); return -1; }
        if (wait_fd(s, 1, timeout_ms) <= 0) { sock_close(s); errno = ETIMEDOUT; return -1; }
        getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &elen);
        if (err) { sock_close(s); errno = err; return -1; }
        fcntl(s, F_SETFL, flags);
    }
#endif
    return s;
}

static int connect_gateway(struct sockaddr_in *gw)
{
    return connect_gateway_timeout(gw, 5000);
}

static int request(int s, unsigned ecu, const unsigned char *uds, int udslen, unsigned char *ans, int cap, int wait_ms);

/* Test whether ip:6801 is an HSFZ gateway that actually routes to ZGM (0x10) */
static int verify_zgw_addr(unsigned int ip, struct in_addr *out_addr)
{
    static const unsigned char kRead[3] = {0x19, 0x02, 0xFF};
    unsigned char ans[256];
    struct sockaddr_in cand;
    struct in_addr tmp;
    int s, n;
    if (!ip || ip == INADDR_NONE || is_own_ip(ip)) return -1;
    if ((ntohl(ip) & 0xFFu) == 0xFFu) return -1;
    if (discover_bound(0, ip, 180, &tmp) == 0) {
        *out_addr = tmp;
        return 0;
    }
    memset(&cand, 0, sizeof(cand));
    cand.sin_family = AF_INET;
    cand.sin_port = htons(6801);
    cand.sin_addr.s_addr = ip;
    s = connect_gateway_timeout(&cand, 350);
    if (s < 0) return -1;
    g_rxn = 0;
    n = request(s, 0x10, kRead, 3, ans, sizeof(ans), 400);
    sock_close(s);
    g_rxn = 0;
    if (n > 0) {
        *out_addr = cand.sin_addr;
        return 0;
    }
    return -1;
}

/* Check NBT's ARP table (for an already-known 169.254.x.y ZGW entry when broadcasts are blocked) + fixed candidates */
static int probe_arp_and_internal(struct in_addr *out_addr)
{
    static const char *const fixed[] = { "169.254.199.98", "160.48.199.98", "160.48.199.97", "160.48.199.1" };
    unsigned int seen[32];
    int nseen = 0, i;
#ifndef _WIN32
    {
        FILE *fp = popen("/sbin/arp -an 2>/dev/null || arp -an 2>/dev/null", "r");
        if (fp) {
            char line[256];
            while (fgets(line, sizeof(line), fp) && nseen < 24) {
                char *lp = strchr(line, '('), *rp = lp ? strchr(lp + 1, ')') : NULL;
                if (lp && rp && rp > lp + 1 && (rp - lp - 1) < 32) {
                    char ipstr[32];
                    unsigned int ip;
                    int dup = 0, j;
                    memcpy(ipstr, lp + 1, (size_t)(rp - lp - 1));
                    ipstr[rp - lp - 1] = 0;
                    ip = inet_addr(ipstr);
                    if (!ip || ip == INADDR_NONE || is_own_ip(ip)) continue;
                    for (j = 0; j < nseen; ++j) if (seen[j] == ip) dup = 1;
                    if (!dup) seen[nseen++] = ip;
                }
            }
            pclose(fp);
        }
    }
#endif
    for (i = 0; i < (int)(sizeof(fixed) / sizeof(fixed[0])) && nseen < 32; ++i) {
        unsigned int ip = inet_addr(fixed[i]);
        int dup = 0, j;
        for (j = 0; j < nseen; ++j) if (seen[j] == ip) dup = 1;
        if (!dup) seen[nseen++] = ip;
    }
    for (i = 0; i < nseen; ++i) {
        if (verify_zgw_addr(seen[i], out_addr) == 0) return 0;
    }
    return -1;
}

/* next HSFZ frame into body (up to cap bytes; longer bodies are cut, the rest is skipped).
 * Returns the body length (>= 0) with *ctrl set, -1 at the deadline, -2 on a broken connection or framing. */
static int get_frame(int s, long long deadline, unsigned *ctrl, unsigned char *body, int cap)
{
    for (;;) {
        if (g_rxn >= 6) {
            unsigned len = ((unsigned)g_rx[0] << 24) | ((unsigned)g_rx[1] << 16) | ((unsigned)g_rx[2] << 8) | g_rx[3];
            if (len > RX_CAP - 6) return -2;
            if ((unsigned)g_rxn >= 6 + len) {
                int n = (int)len < cap ? (int)len : cap;
                *ctrl = ((unsigned)g_rx[4] << 8) | g_rx[5];
                memcpy(body, g_rx + 6, (size_t)n);
                memmove(g_rx, g_rx + 6 + len, (size_t)(g_rxn - 6 - (int)len));
                g_rxn -= 6 + (int)len;
                return n;
            }
        }
        {
            long long left = deadline - now_ms();
            int r;
            if (left <= 0 || wait_fd(s, 0, (int)left) <= 0) return -1;
            r = recv(s, (char *)g_rx + g_rxn, RX_CAP - g_rxn, 0);
            if (r <= 0) return -2;
            g_rxn += r;
        }
    }
}

/* one UDS request to ecu; the answer's UDS bytes go to ans. Returns their count, 0 = no unit / no answer,
 * -2 = connection lost */
static int request(int s, unsigned ecu, const unsigned char *uds, int udslen, unsigned char *ans, int cap, int wait_ms)
{
    unsigned char req[64], body[RX_CAP];
    long long deadline;
    int len = 2 + udslen;
    req[0] = 0; req[1] = 0; req[2] = (unsigned char)(len >> 8); req[3] = (unsigned char)len;
    req[4] = 0x00; req[5] = 0x01; req[6] = TESTER; req[7] = (unsigned char)ecu;
    memcpy(req + 8, uds, (size_t)udslen);
    if (send(s, (const char *)req, 6 + len, 0) != 6 + len) return -2;
    deadline = now_ms() + wait_ms;
    for (;;) {
        unsigned ctrl = 0;
        int n = get_frame(s, deadline, &ctrl, body, sizeof(body));
        if (n == -2) return -2;
        if (n < 0) return 0;
        if (ctrl == 0x0002) continue;                       /* the gateway's ack of our request */
        if (ctrl != 0x0001) return 0;                       /* HSFZ error (e.g. unknown target): no such unit */
        if (n < 3 || body[0] != ecu || body[1] != TESTER) continue;   /* a late answer of an earlier unit */
        if (n >= 5 && body[2] == 0x7F && body[3] == uds[0] && body[4] == 0x78) {
            deadline = now_ms() + (wait_ms > 5000 ? wait_ms : 5000);   /* responsePending */
            continue;
        }
        n -= 2;
        if (n > cap) n = cap;
        memcpy(ans, body + 2, (size_t)n);
        return n;
    }
}

static const char *nrc_text(unsigned nrc)
{
    switch (nrc) {
    case 0x10: return "general reject";
    case 0x11: return "service not supported";
    case 0x12: return "sub-function not supported";
    case 0x13: return "wrong length";
    case 0x22: return "conditions not correct";
    case 0x31: return "request out of range";
    case 0x33: return "security access denied";
    case 0x7E: case 0x7F: return "not supported in this session";
    }
    return "?";
}

static void status_words(unsigned st, char *out, size_t size)
{
    static const char *const names[8] = {"testFailed", "failedThisCycle", "pending", "confirmed",
                                         "notCompletedSinceClear", "failedSinceClear", "notCompletedThisCycle",
                                         "warningLamp"};
    int i;
    out[0] = 0;
    for (i = 0; i < 8; ++i)
        if (st & (1u << i)) {
            if (out[0]) strncat(out, ",", size - strlen(out) - 1);
            strncat(out, names[i], size - strlen(out) - 1);
        }
    if (!out[0]) strncat(out, "-", size - 1);
}

#define MAX_COMPACT_LINES 256
static char g_fault_lines[MAX_COMPACT_LINES][64];
static int g_nfault_lines = 0;
static char g_other_lines[MAX_COMPACT_LINES][64];
static int g_nother_lines = 0;

static void add_compact(char dst[][64], int *cnt, const char *fmt, ...)
{
    va_list ap;
    if (*cnt >= MAX_COMPACT_LINES) return;
    va_start(ap, fmt);
    vsnprintf(dst[*cnt], 64, fmt, ap);
    va_end(ap);
    (*cnt)++;
}

int main(int argc, char **argv)
{
    static const unsigned char kRead[3] = {0x19, 0x02, 0xFF};
    unsigned char ans[RX_CAP];
    unsigned char only[128];
    int n_only = 0, all = 0, compact = 0, wait_ms = 1500, i, s, found = 0, with_faults = 0, total = 0, lost = 0;
    const char *gw_arg = NULL, *out_path = NULL;
    char tmp_path[300];
    struct sockaddr_in gw;
    time_t t = time(NULL);
    char when[32];

    for (i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "-a")) all = 1;
        else if (!strcmp(argv[i], "-c")) compact = 1;
        else if (!strcmp(argv[i], "-e") && i + 1 < argc && n_only < 128) only[n_only++] = (unsigned char)strtoul(argv[++i], NULL, 16);
        else if (!strcmp(argv[i], "-t") && i + 1 < argc) wait_ms = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-o") && i + 1 < argc) out_path = argv[++i];
        else if (argv[i][0] != '-') gw_arg = argv[i];
        else {
            fprintf(stderr, "usage: %s [-a] [-c] [-e XX]... [-t ms] [-o file] [gateway-ip]\n", argv[0]);
            return 2;
        }
    }
    if (wait_ms < 100) wait_ms = 100;
#ifdef _WIN32
    {
        WSADATA w;
        WSAStartup(MAKEWORD(2, 2), &w);
    }
#endif
    if (out_path) {
        snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", out_path);
        g_out = fopen(tmp_path, "w");
        if (!g_out) fprintf(stderr, "cannot write %s: %s\n", tmp_path, strerror(errno));
    }
    collect_local_ifaces();
    memset(&gw, 0, sizeof(gw));
    gw.sin_family = AF_INET;
    gw.sin_port = htons(6801);
    if (gw_arg) {
        gw.sin_addr.s_addr = inet_addr(gw_arg);
    } else {
        int have_gw = 0;
        if (gateway_from_path(GATEWAY_FILE, &gw.sin_addr) == 0 ||
            gateway_from_path(RAM_GW_CACHE, &gw.sin_addr) == 0) {
            int ts = connect_gateway_timeout(&gw, 600);
            if (ts >= 0) { sock_close(ts); have_gw = 1; }
        }
        if (!have_gw && (discover_all_ifaces(&gw.sin_addr) == 0 || probe_arp_and_internal(&gw.sin_addr) == 0)) {
            save_ram_gw(gw.sin_addr);
            have_gw = 1;
        }
        if (!have_gw) {
            /* fallback to local NbtDiagHuHighApp (reads 0x63 head unit + MOST 0x60 KOMBI when ZGW OBD ENET PHY is off) */
            gw.sin_addr.s_addr = inet_addr("127.0.0.1");
        }
    }
    strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", localtime(&t));
    if (!compact) say("gateway %s, %s\n", inet_ntoa(gw.sin_addr), when);
    fflush(stdout);
    s = connect_gateway(&gw);
    if (s < 0) {
        say("Gateway error (%s): %s\n", inet_ntoa(gw.sin_addr), strerror(errno));
        if (g_out) { fclose(g_out); remove(out_path); rename(tmp_path, out_path); }
        return 1;
    }

    {
        int count = n_only ? n_only : all ? 0x80 : N_UNITS, k;
        for (k = 0; k < count; ++k) {
            unsigned ecu = n_only ? only[k] : all ? (unsigned)k : kUnits[k].addr;
            const char *name = unit_name(ecu);
            const char *sname = unit_short_name(ecu);
            int n = request(s, ecu, kRead, 3, ans, sizeof(ans), wait_ms);
            if (n == -2) {
                if (compact) lost = 1;
                else say("connection to the gateway lost\n");
                break;
            }
            if (n == 0) { printf("  %02X %-28s no answer\n", ecu, name); fflush(stdout); continue; }
            ++found;
            if (ans[0] == 0x7F) {
                unsigned nrc = n > 2 ? ans[2] : 0;
                if (compact) add_compact(g_other_lines, &g_nother_lines, "%02X %s: refused (%02X)", ecu, sname, nrc);
                else say("  %02X %-28s refused: 7F 19 %02X (%s)\n", ecu, name, nrc, nrc_text(nrc));
                continue;
            }
            if (n < 3 || ans[0] != 0x59 || ans[1] != 0x02) {
                if (compact) add_compact(g_other_lines, &g_nother_lines, "%02X %s: unexpected (%dB)", ecu, sname, n);
                else say("  %02X %-28s unexpected answer (%d bytes, %02X %02X)\n", ecu, name, n, ans[0], n > 1 ? ans[1] : 0);
                continue;
            }
            {
                int recs = (n - 3) / 4, r;
                if (!recs) {
                    if (compact) add_compact(g_other_lines, &g_nother_lines, "%02X %s: OK", ecu, sname);
                    else say("  %02X %-28s no faults\n", ecu, name);
                    continue;
                }
                ++with_faults;
                total += recs;
                if (compact) add_compact(g_fault_lines, &g_nfault_lines, "%02X %s: %d fault%s", ecu, sname, recs, recs == 1 ? "" : "s");
                else say("  %02X %-28s %d fault(s)\n", ecu, name, recs);
                for (r = 0; r < recs; ++r) {
                    const unsigned char *p = ans + 3 + 4 * r;
                    unsigned st = p[3];
                    char words[160];
                    const char *state = (st & 0x01) ? "ACTIVE" : (st & 0x08) ? "stored" : (st & 0x04) ? "pending" : "inactive";
                    if (compact) {
                        add_compact(g_fault_lines, &g_nfault_lines, "  %02X%02X%02X %s [%02X]", p[0], p[1], p[2], state, st);
                    } else {
                        status_words(st, words, sizeof(words));
                        say("        %02X%02X%02X  %-8s status %02X (%s)\n", p[0], p[1], p[2], state, st, words);
                    }
                }
            }
            fflush(stdout);
        }
    }
    sock_close(s);
    if (compact) {
        const int is_local_hu = (gw.sin_addr.s_addr == inet_addr("127.0.0.1"));
        if (total == 0) say("No faults (%d units OK)\n", found);
        else say("%d fault%s in %d/%d units\n", total, total == 1 ? "" : "s", with_faults, found);
        if (is_local_hu && found <= 4)
            say("Note: OBD ENET off (HU+KOMBI only)\n");
        if (lost) say("Warning: gateway connection lost\n");
        for (i = 0; i < g_nfault_lines; ++i) say("%s\n", g_fault_lines[i]);
        for (i = 0; i < g_nother_lines; ++i) say("%s\n", g_other_lines[i]);
    } else {
        say("\n%d unit(s) answered, %d with faults, %d fault(s) in total\n", found, with_faults, total);
    }
    if (g_out) {
        fclose(g_out);
        remove(out_path);                                  /* Windows' rename does not replace; QNX's does */
        if (rename(tmp_path, out_path) != 0) fprintf(stderr, "cannot write %s: %s\n", out_path, strerror(errno));
    }
    return 0;
}
