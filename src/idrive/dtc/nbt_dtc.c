/* nbt_dtc - read the fault memory (DTCs) of the car's control units from the head unit itself. READ ONLY.
 * Sends only UDS 19 02 FF (ReadDTCInformation, reportDTCByStatusMask) to each unit through the gateway's HSFZ port 6801,
 * the same channel as nbt_reset (UDS 11 01) and the laptop script scripts/read_dtc.py. Never clears codes, never
 * changes a diagnostic session, never writes anything to a control unit.
 *
 *   nbt_dtc                     gateway from the file "gateway" in the package folder, else the 6811 broadcast;
 *                               reads the usual F-series units
 *   nbt_dtc <ip>                use this gateway address
 *   nbt_dtc -a                  ask every address 0x00..0x7F (slower)
 *   nbt_dtc -e 12 -e 60         only these addresses (hex)
 *   nbt_dtc -t 1500             wait up to this many ms for each unit (default 1500)
 *   nbt_dtc -o /fs/ram3/nbt-dtc.txt   also write the result to this file (written atomically: tmp + rename)
 *
 * HSFZ frame: u32 payload length | u16 control (0x0001 diagnostic, 0x0002 ack) | u8 source | u8 target | UDS bytes.
 * Run with the car parked. The descriptions of BMW's codes are not public: the code (e.g. 480A12) and its status are
 * shown. On the head unit: LD_LIBRARY_PATH=/lib:/opt/sys/lib:/boot/lib:/opt/hmi/lib ./nbt_dtc  (libsocket.so.3).
 * Also builds on Windows (MinGW, -lws2_32) for tests against a fake gateway; that is not used on the car.
 */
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
#define sock_close close
#endif

#define TESTER 0xF4
#define GATEWAY_FILE "/var/opt/hmi/data/rw/NbtAndroidAutoRT/gateway"
#define RX_CAP 8192

struct unit { unsigned char addr; const char *name; };
/* usual diagnostic addresses in F-series cars; names for orientation only (equipment differs), -a asks all */
static const struct unit kUnits[] = {
    {0x01, "ACSM (airbags)"}, {0x10, "ZGM (central gateway)"}, {0x12, "DME (engine)"},
    {0x13, "DME2 (engine, 2nd bank)"}, {0x18, "EGS (gearbox)"}, {0x1C, "ICM (chassis management)"},
    {0x29, "DSC (stability control)"}, {0x30, "EPS (steering)"}, {0x3D, "HUD (head-up display)"},
    {0x40, "CAS (car access)"}, {0x56, "FZD (roof functions)"}, {0x5D, "KAFAS (camera)"},
    {0x60, "KOMBI (instrument cluster)"}, {0x63, "NBT / CIC (head unit)"}, {0x64, "PDC (park distance)"},
    {0x67, "ZBE (iDrive controller)"}, {0x72, "FRM (footwell module)"}, {0x73, "CID (central display)"},
    {0x78, "IHKA (climate)"}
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

/* HSFZ identification broadcast to one address; the gateway answers from its own address */
static int discover_at(const char *bcast, struct in_addr *gw)
{
    static const unsigned char ident[6] = {0, 0, 0, 0, 0x00, 0x11};
    unsigned char buf[512];
    struct sockaddr_in to, from;
#ifdef _WIN32
    int len = sizeof(from);
    char on = 1;
#else
    socklen_t len = sizeof(from);
    int on = 1;
#endif
    int s = (int)socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return -1;
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, (void *)&on, sizeof(on));
    memset(&to, 0, sizeof(to));
    to.sin_family = AF_INET;
    to.sin_port = htons(6811);
    to.sin_addr.s_addr = inet_addr(bcast);
    if (sendto(s, (const char *)ident, sizeof(ident), 0, (struct sockaddr *)&to, sizeof(to)) < 0) {
        sock_close(s);
        return -1;
    }
    if (wait_fd(s, 0, 4000) <= 0 || recvfrom(s, (char *)buf, sizeof(buf), 0, (struct sockaddr *)&from, &len) <= 0) {
        sock_close(s);
        return -1;
    }
    sock_close(s);
    *gw = from.sin_addr;
    return 0;
}

/* the gateway address the installer stored for nbt_reset (one line), 0 if none */
static int gateway_from_file(struct in_addr *gw)
{
    char line[64];
    size_t n;
    FILE *f = fopen(GATEWAY_FILE, "r");
    if (!f) return -1;
    if (!fgets(line, sizeof(line), f)) { fclose(f); return -1; }
    fclose(f);
    n = strlen(line);
    while (n && (line[n - 1] == '\n' || line[n - 1] == '\r' || line[n - 1] == ' ')) line[--n] = 0;
    gw->s_addr = inet_addr(line);
    return gw->s_addr == INADDR_NONE || !n ? -1 : 0;
}

static int connect_gateway(struct sockaddr_in *gw)
{
    int s = (int)socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return -1;
#ifdef _WIN32
    if (connect(s, (struct sockaddr *)gw, sizeof(*gw)) != 0) { sock_close(s); return -1; }
#else
    {
        int flags = fcntl(s, F_GETFL, 0), err = 0;
        socklen_t elen = sizeof(err);
        fcntl(s, F_SETFL, flags | O_NONBLOCK);
        if (connect(s, (struct sockaddr *)gw, sizeof(*gw)) < 0 && errno != EINPROGRESS) { sock_close(s); return -1; }
        if (wait_fd(s, 1, 5000) <= 0) { sock_close(s); errno = ETIMEDOUT; return -1; }
        getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &elen);
        if (err) { sock_close(s); errno = err; return -1; }
        fcntl(s, F_SETFL, flags);
    }
#endif
    return s;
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

int main(int argc, char **argv)
{
    static const unsigned char kRead[3] = {0x19, 0x02, 0xFF};
    unsigned char ans[RX_CAP];
    unsigned char only[128];
    int n_only = 0, all = 0, wait_ms = 1500, i, s, found = 0, with_faults = 0, total = 0;
    const char *gw_arg = NULL, *out_path = NULL;
    char tmp_path[300];
    struct sockaddr_in gw;
    time_t t = time(NULL);
    char when[32];

    for (i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "-a")) all = 1;
        else if (!strcmp(argv[i], "-e") && i + 1 < argc && n_only < 128) only[n_only++] = (unsigned char)strtoul(argv[++i], NULL, 16);
        else if (!strcmp(argv[i], "-t") && i + 1 < argc) wait_ms = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-o") && i + 1 < argc) out_path = argv[++i];
        else if (argv[i][0] != '-') gw_arg = argv[i];
        else {
            fprintf(stderr, "usage: %s [-a] [-e XX]... [-t ms] [-o file] [gateway-ip]\n", argv[0]);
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
    memset(&gw, 0, sizeof(gw));
    gw.sin_family = AF_INET;
    gw.sin_port = htons(6801);
    if (gw_arg) gw.sin_addr.s_addr = inet_addr(gw_arg);
    else if (gateway_from_file(&gw.sin_addr) != 0 &&
             discover_at("169.254.255.255", &gw.sin_addr) != 0 && discover_at("255.255.255.255", &gw.sin_addr) != 0) {
        fprintf(stderr, "no gateway: pass its address (nbt_dtc <ip>) or let the installer store it\n");
        return 1;
    }
    if (out_path) {
        snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", out_path);
        g_out = fopen(tmp_path, "w");
        if (!g_out) fprintf(stderr, "cannot write %s: %s\n", tmp_path, strerror(errno));
    }
    strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", localtime(&t));
    say("gateway %s, %s\n", inet_ntoa(gw.sin_addr), when);
    fflush(stdout);
    s = connect_gateway(&gw);
    if (s < 0) {
        say("cannot connect to the gateway's diagnostic port: %s\n", strerror(errno));
        if (g_out) { fclose(g_out); rename(tmp_path, out_path); }
        return 1;
    }

    {
        int count = n_only ? n_only : all ? 0x80 : N_UNITS, k;
        for (k = 0; k < count; ++k) {
            unsigned ecu = n_only ? only[k] : all ? (unsigned)k : kUnits[k].addr;
            const char *name = unit_name(ecu);
            int n = request(s, ecu, kRead, 3, ans, sizeof(ans), wait_ms);
            if (n == -2) { say("connection to the gateway lost\n"); break; }
            if (n == 0) { printf("  %02X %-28s no answer\n", ecu, name); fflush(stdout); continue; }
            ++found;
            if (ans[0] == 0x7F) {
                unsigned nrc = n > 2 ? ans[2] : 0;
                say("  %02X %-28s refused: 7F 19 %02X (%s)\n", ecu, name, nrc, nrc_text(nrc));
                continue;
            }
            if (n < 3 || ans[0] != 0x59 || ans[1] != 0x02) {
                say("  %02X %-28s unexpected answer (%d bytes, %02X %02X)\n", ecu, name, n, ans[0], n > 1 ? ans[1] : 0);
                continue;
            }
            {
                int recs = (n - 3) / 4, r;
                if (!recs) { say("  %02X %-28s no faults\n", ecu, name); continue; }
                ++with_faults;
                total += recs;
                say("  %02X %-28s %d fault(s)\n", ecu, name, recs);
                for (r = 0; r < recs; ++r) {
                    const unsigned char *p = ans + 3 + 4 * r;
                    unsigned st = p[3];
                    char words[160];
                    const char *state = (st & 0x01) ? "ACTIVE" : (st & 0x08) ? "stored" : (st & 0x04) ? "pending" : "inactive";
                    status_words(st, words, sizeof(words));
                    say("        %02X%02X%02X  %-8s status %02X (%s)\n", p[0], p[1], p[2], state, st, words);
                }
            }
            fflush(stdout);
        }
    }
    sock_close(s);
    say("\n%d unit(s) answered, %d with faults, %d fault(s) in total\n", found, with_faults, total);
    if (g_out) {
        fclose(g_out);
        remove(out_path);                                  /* Windows' rename does not replace; QNX's does */
        if (rename(tmp_path, out_path) != 0) fprintf(stderr, "cannot write %s: %s\n", out_path, strerror(errno));
    }
    return 0;
}
