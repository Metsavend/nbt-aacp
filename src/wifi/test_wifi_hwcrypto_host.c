/* nbt_wifi host test: WPA2 (CCMP) in an RTL8821AU stick. The whole nbt_wifi.c with the ported driver runs on
 * a pretend stick: its registers, its key memory (CAM), its transmit queue and its Rx descriptors, as FreeBSD's rtwn and Linux's
 * rtw88 use them; behind it a phone that goes through the WPA2 handshake and checks every frame it gets. Time is made here, so
 * every run is the same.
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Build and run on a PC (Linux, Mbed TLS 3.6.7 built with "make lib" in M; the FreeBSD headers as scripts/wifi_deps.py puts
 * them into src/wifi/rtwn/ of a copy of the sources):
 *   gcc -std=gnu99 -Wall -Wextra -Wno-sign-compare -Isrc/wifi -I$M/include src/wifi/test_wifi_hwcrypto_host.c \
 *       src/wifi/rtwn/rtwn_r21au.c src/wifi/wifi_ap.c src/wifi/wifi_crypto.c src/wifi/wifi_dhcp.c src/wifi/wifi_link.c \
 *       src/wifi/wifi_conf.c $M/library/libmbedcrypto.a -o test_hwcrypto && ./test_hwcrypto
 *
 * With wifi-no-hwcrypto there everything has to be as it was before the stick did it. "./test_hwcrypto trace FILE" writes every
 * control transfer (reads too), every frame handed to the stick and every log line of a session with that file. The same test
 * built with -DTRACE_ONLY against the sources of a commit before has to write the same FILE (cmp).
 */
#include <endian.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
#undef htole16
#undef htole32
#undef le16toh
#undef le32toh

/* ---- what nbt_wifi.c gets instead of the system's: the clock, its log, its files, its threads ---- */

static long long t_us = 5000000;      /* now */
static char t_log[1 << 20];
static unsigned t_log_n;
static int t_off_file;                /* wifi-no-hwcrypto is there */

static int t_clock(int which, struct timespec* t)
{
    (void)which;
    t->tv_sec = (time_t)(t_us / 1000000);
    t->tv_nsec = (long)(t_us % 1000000) * 1000;
    return 0;
}
static int t_vprintf(const char* fmt, va_list a)
{
    const int n = vsnprintf(t_log + t_log_n, sizeof(t_log) - t_log_n, fmt, a);
    t_log_n += (unsigned)n;
    return n;
}
static int t_printf(const char* fmt, ...)
{
    va_list a;
    int n;
    va_start(a, fmt);
    n = t_vprintf(fmt, a);
    va_end(a);
    return n;
}
static int t_open(const char* path, int flags)
{
    (void)path;
    return open("/dev/zero", flags);   /* the "random" bytes: the same in every run */
}
static int t_access(const char* path, int mode)
{
    (void)mode;
    return t_off_file && strstr(path, "/wifi-no-hwcrypto") ? 0 : -1;
}
static int t_thread(void);
static void t_usleep(unsigned us);

#define clock_gettime(c, t) t_clock(c, t)
#define vprintf(f, a) t_vprintf(f, a)
#define printf(...) t_printf(__VA_ARGS__)
#define putchar(c) t_printf("%c", c)
#define open(p, f) t_open(p, f)
#define access(p, m) t_access(p, m)
#define usleep(us) t_usleep(us)
#define pthread_setschedparam(t, p, s) ((void)(s))
#define pthread_create(t, a, f, x) (memset(t, 0, sizeof(*(t))), (void)f, t_thread())
#define pthread_join(t, r) ((void)(t))
#define main nbt_wifi_main
#include "nbt_wifi.c"
#undef clock_gettime
#undef vprintf
#undef printf
#undef putchar
#undef open
#undef access
#undef usleep
#undef pthread_setschedparam
#undef pthread_create
#undef pthread_join
#undef main

/* not used here: Linux's rtw88 and the head unit's own module */
int rtw88_nbt_start(struct wusb* u, const unsigned char* fw, unsigned n, unsigned ch, const char* c, unsigned char m[6])
{
    (void)u; (void)fw; (void)n; (void)ch; (void)c; (void)m;
    return -1;
}
int rtw88_nbt_beacon(const unsigned char* b, unsigned n) { (void)b; (void)n; return -1; }
void rtw88_nbt_beacon_enable(int on) { (void)on; }
int rtw88_nbt_tx(const unsigned char* f, unsigned n, int hw) { (void)f; (void)n; (void)hw; return -1; }
void rtw88_nbt_sta(const struct ap_sta* s, int joined) { (void)s; (void)joined; }
int rtw88_nbt_set_keys(const unsigned char tk[16], const unsigned char gtk[16]) { (void)tk; (void)gtk; return -1; }
void rtw88_nbt_stats(int* dbm, unsigned* rate, unsigned* failed) { *dbm = 0; *rate = *failed = 0; }
int rtw88_nbt_rx(void (*frame)(const unsigned char* f, unsigned n, int hw)) { (void)frame; return -1; }
void rtw88_nbt_stop(void) {}
int onboard_present(void) { return 0; }
int onboard_start(const struct wifi_conf* c, unsigned char m[6], unsigned* ch) { (void)c; (void)m; (void)ch; return -1; }
void onboard_stop(void) {}
int onboard_read(void (*frame)(const unsigned char* f, unsigned n)) { (void)frame; return -1; }
int onboard_write(const unsigned char* f, unsigned n) { (void)f; (void)n; return -1; }
unsigned long long onboard_dropped(void) { return 0; }
void onboard_stations(void) {}
int wusb_start(void) { return -1; }
void wusb_stop(void) {}
const struct wusb_id* wusb_present(void) { return 0; }

static int g_failed, g_checks;

static void check(const char* what, int ok)
{
    ++g_checks;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        g_failed = 1;
}

/* ---- the pretend stick ---- */

struct wusb {
    int unused;
};
static struct wusb g_stick;
static int g_stick_gone;
static unsigned g_pipes = 3;                 /* bulk-out pipes */
static unsigned char g_reg[0x10000];
static unsigned char g_efuse[512];
static unsigned g_cam[64 * 8];               /* the key memory: 64 entries of 8 words */
static struct {
    unsigned addr, n, v;
} g_w[1 << 17];                              /* the register writes */
static unsigned g_nw;
static FILE* g_trace;
static int g_fail_cam;                       /* this write to the key memory's registers (counted from 1) and all after it fail */
static unsigned g_fail_addr;                 /* writes to this register fail */
static unsigned g_reg_us = 125;              /* one control transfer */

#define REG_CR 0x100
#define REG_RQPN 0x200
#define REG_FIFOPAGE 0x204
#define REG_NPQ 0x214
#define REG_TXPAUSE 0x522
#define REG_RCR 0x608
#define REG_CAMCMD 0x670
#define REG_CAMWRITE 0x674
#define REG_SECCFG 0x680

static unsigned reg4(unsigned a)
{
    return g_reg[a] | (unsigned)g_reg[a + 1] << 8 | (unsigned)g_reg[a + 2] << 16 | (unsigned)g_reg[a + 3] << 24;
}
static int chip_crypto(unsigned bit)   /* the security block is on, and this direction */
{
    return (g_reg[REG_CR + 1] & 0x02) && (reg4(REG_SECCFG) & bit);
}

static void trace(const char* kind, const void* p, unsigned n)
{
    unsigned i;
    if (!g_trace)
        return;
    fprintf(g_trace, "%s", kind);
    for (i = 0; i < n; ++i)
        fprintf(g_trace, "%02x", ((const unsigned char*)p)[i]);
    fputc('\n', g_trace);
}

struct wusb* wusb_open(void)
{
    memset(g_reg, 0, sizeof(g_reg));
    memset(g_cam, 0xff, sizeof(g_cam));   /* whatever was in it */
    g_stick_gone = 0;
    return &g_stick;
}
int wusb_close(struct wusb* u) { (void)u; return 0; }
int wusb_gone(const struct wusb* u) { (void)u; return g_stick_gone; }
int wusb_wedged(const struct wusb* u) { (void)u; return 0; }
unsigned wusb_nout(const struct wusb* u) { (void)u; return g_pipes; }
void wusb_spin_us(unsigned us) { t_us += us; }

static unsigned g_waiting;                   /* frames in the best-effort queue */

int wusb_reg(struct wusb* u, int in, unsigned addr, void* buf, unsigned n)
{
    unsigned char* b = (unsigned char*)buf;
    char kind[32];
    (void)u;
    t_us += g_reg_us;
    if (g_stick_gone)
        return ENXIO;
    if (in) {
        memcpy(b, g_reg + addr, n);
        if (addr == R92C_EFUSE_CTRL) {
            const unsigned at = reg4(addr) >> 8 & 0x1ff;
            b[0] = g_efuse[at];
            b[3] |= 0x80;
        } else if (addr == R92C_MCUFWDL && n == 4)
            b[0] |= 0x44;                    /* the checksum is right, the firmware is ready */
        else if (addr == R92C_APS_FSMCO)
            memcpy(b, "\0\0\2", n < 3 ? n : 3);   /* power is up, nothing pending */
        else if (addr == R92C_TDECTRL && n == 4)
            b[2] |= 1;                       /* the beacon is in */
        else if (addr == R92C_HMETFR)
            b[0] = 0;
        else if (addr == R12A_TXPKT_EMPTY)
            b[0] = 0x30;
        else if (addr == R92C_LLT_INIT)
            b[3] = 0;
        else if (addr == REG_FIFOPAGE || addr == REG_FIFOPAGE + 1 || addr == REG_NPQ + 1) {
            /* pages free of the queue: what it has, less those in use (best effort: low, normal or high) */
            const unsigned be = g_pipes >= 3 ? REG_FIFOPAGE + 1 : g_pipes == 2 ? REG_NPQ + 1 : REG_FIFOPAGE;
            const unsigned has = addr == REG_NPQ + 1 ? REG_NPQ : addr - REG_FIFOPAGE + REG_RQPN;
            b[0] = (unsigned char)(g_reg[has] - (addr == be ? g_waiting : 0));
        }
        snprintf(kind, sizeof(kind), "r %04x ", addr);
        trace(kind, b, n);
        return 0;
    }
    if (g_fail_addr && addr == g_fail_addr) {
        t_us += 2600000;                     /* wifi_usb.c's tries */
        return EIO;
    }
    if (g_fail_cam && (addr == REG_CAMWRITE || addr == REG_CAMCMD) && --g_fail_cam <= 0) {
        g_fail_cam = 1;
        t_us += 2600000;
        return EIO;
    }
    snprintf(kind, sizeof(kind), "w %04x ", addr);
    trace(kind, b, n);
    memcpy(g_reg + addr, b, n);
    if (n <= 4 && g_nw < sizeof(g_w) / sizeof(g_w[0])) {
        unsigned v = 0, i;
        for (i = 0; i < n; ++i)
            v |= (unsigned)b[i] << (8 * i);
        g_w[g_nw].addr = addr;
        g_w[g_nw].n = n;
        g_w[g_nw++].v = v;
    }
    if (addr == REG_CAMCMD) {
        const unsigned c = reg4(REG_CAMCMD);
        if (c & 0x40000000)
            memset(g_cam, 0, sizeof(g_cam));
        else if (c & 0x00010000)
            g_cam[c & 0x1ff] = reg4(REG_CAMWRITE);
    }
    return 0;
}

/* the entry with this address, as the chip finds it: valid, AES; its key. 0: none */
static int cam_key(const unsigned char* mac, unsigned char tk[16])
{
    unsigned e, i;
    for (e = 0; e < 64; ++e) {
        const unsigned* c = g_cam + 8 * e;
        if ((c[0] & 0xffff) != 0x8010 || (c[0] >> 16) != (mac[0] | (unsigned)mac[1] << 8) ||
            c[1] != (mac[2] | (unsigned)mac[3] << 8 | (unsigned)mac[4] << 16 | (unsigned)mac[5] << 24))
            continue;
        for (i = 0; i < 16; ++i)
            tk[i] = (unsigned char)(c[2 + i / 4] >> (8 * (i % 4)));
        return 1;
    }
    return 0;
}

/* ---- the transmit queue and the air ---- */

static struct {
    unsigned char b[2500];
    unsigned n;
} g_q[64];                                   /* best-effort frames the chip has not sent yet, with their descriptors */
static int g_hold;                           /* it does not get to send them */
/* data frames; CCMP by the chip; data without CCMP; wrong descriptors */
static unsigned g_on_air, g_by_chip, g_in_clear, g_bad_desc;
static void phone_hears(const unsigned char* f, unsigned n, int by_chip);

static void air(const unsigned char* b, unsigned n)
{
    const unsigned dw1 = b[4] | (unsigned)b[5] << 8 | (unsigned)b[6] << 16 | (unsigned)b[7] << 24;
    const unsigned cipher = dw1 >> 22 & 3;
    const unsigned char* f = b + 40;
    unsigned char out[2500], plain[2500], tk[16];
    n -= 40;
    if ((f[0] & 0x0c) != 0x08) {             /* management */
        if (cipher)
            ++g_bad_desc;
        phone_hears(f, n, 0);
        return;
    }
    {
        const unsigned hl = ieee80211_hdrlen(f, n);
        const int eapol = !(f[1] & 0x40) && !memcmp(f + hl, "\xaa\xaa\x03\x00\x00\x00\x88\x8e", 8);
        ++g_on_air;
        if (cipher) {
            unsigned long long pn;
            int r;
            if (cipher != 3 || eapol)
                ++g_bad_desc;
            if (!chip_crypto(0x0004) || !cam_key(f + 4, tk)) {   /* nothing to encrypt it with */
                ++g_in_clear;
                return;
            }
            pn = f[hl] | (unsigned)f[hl + 1] << 8 | (unsigned long long)f[hl + 4] << 16 |
                 (unsigned long long)f[hl + 5] << 24 | (unsigned long long)f[hl + 6] << 32 |
                 (unsigned long long)f[hl + 7] << 40;
            memcpy(plain, f, hl);
            memcpy(plain + hl, f + hl + 8, n - hl - 8);
            r = ccmp_encrypt(tk, plain, hl, n - 8, pn, f[hl + 3] >> 6, out);
            ++g_by_chip;
            phone_hears(out, (unsigned)r, 1);
            return;
        }
        if (!eapol && !(f[1] & 0x40))
            ++g_in_clear;
        phone_hears(f, n, 0);
    }
}

static void queue_run(void)
{
    static unsigned char b[2500];
    while (g_waiting && !g_hold) {
        const unsigned n = g_q[0].n;
        memcpy(b, g_q[0].b, n);
        --g_waiting;
        memmove(g_q, g_q + 1, g_waiting * sizeof(g_q[0]));
        air(b, n);
    }
}

int wusb_out(struct wusb* u, unsigned i, const void* buf, unsigned n, unsigned ms)
{
    const unsigned char* b = (const unsigned char*)buf;
    unsigned sum = 0, k;
    char kind[32];
    (void)u;
    (void)ms;
    t_us += 200;
    if (g_stick_gone)
        return ENXIO;
    snprintf(kind, sizeof(kind), "out %u ", i);
    trace(kind, b, n);
    for (k = 0; k < 16; ++k)
        sum ^= b[2 * k] | (unsigned)b[2 * k + 1] << 8;
    if (sum || (b[0] | (unsigned)b[1] << 8) != n - 40 || b[2] != 40)
        ++g_bad_desc;
    if ((b[40] & 0xfc) == 0x80)              /* the beacon */
        return 0;
    if ((b[40] & 0x0c) == 0x08) {            /* the data's queue, in its order */
        if ((b[5] & 0x1f) != 0)              /* QSEL: TID 0, best effort */
            ++g_bad_desc;
        if (g_waiting < 64) {
            memcpy(g_q[g_waiting].b, b, n);
            g_q[g_waiting++].n = n;
        }
        queue_run();
    } else
        air(b, n);
    return 0;
}

/* what comes from the air: the chip's part, then the Rx transfer */
enum { CHIP_GOOD, CHIP_LEAVES_IT, CHIP_WRONG_MIC, CHIP_LIES, CHIP_GARBLES };
static int g_chip;
static struct {
    unsigned char b[2600];
    unsigned n;
} g_rx[256];
static unsigned g_nrx, g_rx_at, g_icv_dropped;

static void from_air(const unsigned char* f, unsigned n)
{
    unsigned char *b = g_rx[g_nrx].b, *o = b + 24, plain[2500], tk[16];
    unsigned dw0 = n + 4, len = n;
    if (g_stick_gone || g_nrx == 256)
        return;
    memset(b, 0, 24);
    memcpy(o, f, n);
    if ((f[0] & 0x0c) == 0x08 && (f[1] & 0x40)) {
        const unsigned hl = ieee80211_hdrlen(f, n);
        dw0 |= 4u << 20;                     /* CCMP, by the frame's header */
        if (!chip_crypto(0x0008) || !cam_key(f + 10, tk) || g_chip == CHIP_LEAVES_IT)
            dw0 |= 1u << 27;                 /* left to the software */
        else if (g_chip == CHIP_WRONG_MIC || g_chip == CHIP_GARBLES) {
            memset(o + hl + 8, 0x5c, n - hl - 8);
            if (g_chip == CHIP_WRONG_MIC)
                dw0 |= 1u << 15;
        } else if (g_chip == CHIP_GOOD) {
            unsigned long long pn;
            const int r = ccmp_decrypt(tk, f, hl, n, plain, &pn);
            if (r < 0)
                dw0 |= 1u << 15;
            else
                memcpy(o + hl + 8, plain + hl, (unsigned)r - hl);   /* the CCMP header and the MIC stay */
        }
        if ((dw0 & 1u << 15) && !(reg4(REG_RCR) & 0x200)) {
            ++g_icv_dropped;
            return;
        }
    }
    memset(o + len, 0xfc, 4);                /* the FCS */
    b[0] = (unsigned char)dw0;
    b[1] = (unsigned char)(dw0 >> 8);
    b[2] = (unsigned char)(dw0 >> 16);
    b[3] = (unsigned char)(dw0 >> 24);
    g_rx[g_nrx++].n = 24 + len + 4;
}

int wusb_in(struct wusb* u, void* buf, unsigned n, unsigned ms)
{
    (void)u;
    (void)n;
    (void)ms;
    if (g_rx_at == g_nrx) {
        g_rx_at = g_nrx = 0;
        return -1;                           /* ends this turn of rx_thread() */
    }
    memcpy(buf, g_rx[g_rx_at].b, g_rx[g_rx_at].n);
    return (int)g_rx[g_rx_at++].n;
}

/* ---- run() and the test take turns: go(ms) lets it run for so long ---- */

static ucontext_t g_test_uc, g_run_uc;
static char g_run_stack[1 << 20];
static long long g_go_until;
static int g_running, g_run_rc;
static struct wifi_conf g_conf;
static unsigned char g_fw[4096];

static int t_thread(void) { return 0; }

static void t_usleep(unsigned us)
{
    t_us += us;
    if (us != 20000 || !g_running)
        return;
    rx_thread(0);                            /* the thread's work, between two turns of run()'s loop */
    if (t_us >= g_go_until)
        swapcontext(&g_run_uc, &g_test_uc);
}

static void run_entry(void)
{
    static const struct wusb_id id = {0x2357, 0x011e, "RTL8821AU", 0};
    int need_exit = 0;
    g_run_rc = run(&g_conf, g_fw, sizeof(g_fw), &id, &need_exit);
    g_running = 0;
    swapcontext(&g_run_uc, &g_test_uc);
}

static void go(int ms)
{
    if (!g_running)
        return;
    g_go_until = t_us + ms * 1000LL;
    swapcontext(&g_test_uc, &g_run_uc);
}

/* ---- the phone ---- */

struct phone {
    unsigned char mac[6], snonce[32], ptk[48];
    unsigned long long pn, last_pn;
    int connected;
    unsigned heard, heard_hw, bad;            /* data frames with the right MIC and a new packet number; by the chip; others */
    unsigned char tag;                        /* the last one's first byte */
};
static struct phone g_p[2] = {{{0x5a, 0, 0, 0, 0, 0x0a}, {1}, {0}, 0, 0, 0, 0, 0, 0, 0},
                              {{0x5e, 1, 2, 3, 4, 0x0b}, {2}, {0}, 0, 0, 0, 0, 0, 0, 0}};
static unsigned char g_bssid[6] = {0x02, 0x11, 0x22, 0x33, 0x44, 0x55};
static unsigned char g_pmk[32];
static unsigned g_deauth;

static unsigned ph_head(const struct phone* p, unsigned char* f, unsigned fc0, unsigned fc1)
{
    memset(f, 0, 26);
    f[0] = (unsigned char)fc0;
    f[1] = (unsigned char)fc1;
    memcpy(f + 4, g_bssid, 6);
    memcpy(f + 10, p->mac, 6);
    memcpy(f + 16, g_bssid, 6);
    return (fc0 & 0x80) && (fc0 & 0x0c) == 0x08 ? 26 : 24;
}

static void ph_eapol(struct phone* p, unsigned info, const unsigned char* replay, const unsigned char* data, unsigned n)
{
    unsigned char f[300], *e = f + 32;
    ph_head(p, f, 0x08, 0x01);
    memcpy(f + 24, "\xaa\xaa\x03\x00\x00\x00\x88\x8e", 8);
    memset(e, 0, 99);
    e[0] = 1;
    e[1] = 3;
    e[3] = (unsigned char)(95 + n);
    e[4] = 2;
    e[5] = (unsigned char)(info >> 8);
    e[6] = (unsigned char)info;
    memcpy(e + 9, replay, 8);
    if (!(info & 0x200))
        memcpy(e + 17, p->snonce, 32);
    e[98] = (unsigned char)n;
    if (n)
        memcpy(e + 99, data, n);
    wpa_mic(p->ptk + PTK_KCK, e, 99 + n, e + 81);
    from_air(f, 32 + 99 + n);
}

static void phone_hears(const unsigned char* f, unsigned n, int by_chip)
{
    static const unsigned char RSN[22] = {48, 20, 1, 0, 0, 0x0f, 0xac, 4, 1, 0, 0, 0x0f, 0xac, 4, 1, 0, 0, 0x0f, 0xac, 2, 0, 0};
    struct phone* p = !memcmp(f + 4, g_p[0].mac, 6) ? &g_p[0] : !memcmp(f + 4, g_p[1].mac, 6) ? &g_p[1] : 0;
    unsigned char plain[2500];
    unsigned long long pn = 0;
    unsigned hl;
    int r;
    if (!p)
        return;
    if (f[0] == 0xc0) {
        ++g_deauth;
        return;
    }
    if ((f[0] & 0x0c) != 0x08)
        return;
    hl = ieee80211_hdrlen(f, n);
    if (!(f[1] & 0x40)) {                    /* the handshake */
        const unsigned char* e = f + hl + 8;
        const unsigned info = (unsigned)e[5] << 8 | e[6];
        if (memcmp(f + hl, "\xaa\xaa\x03\x00\x00\x00\x88\x8e", 8))
            return;
        if (!(info & 0x0100)) {              /* message 1 */
            ++p->snonce[31];
            wpa_ptk(g_pmk, g_bssid, p->mac, e + 17, p->snonce, p->ptk);
            ph_eapol(p, 0x010a, e + 9, RSN, 22);
        } else {
            ph_eapol(p, 0x030a, e + 9, 0, 0);
            p->pn = p->last_pn = 0;
            p->connected = 1;
        }
        return;
    }
    r = ccmp_decrypt(p->ptk + PTK_TK, f, hl, n, plain, &pn);
    if (r < 0 || pn <= p->last_pn) {
        ++p->bad;
        return;
    }
    p->last_pn = pn;
    ++p->heard;
    p->heard_hw += by_chip;
    p->tag = plain[hl + 8];
}

static void ph_leave(struct phone* p)
{
    unsigned char f[40];
    ph_head(p, f, 0xc0, 0);
    f[24] = 3;
    f[25] = 0;
    p->connected = 0;
    from_air(f, 26);
}

static void ph_assoc(struct phone* p, int re)
{
    unsigned char f[300];
    unsigned n = ph_head(p, f, re ? 0x20 : 0x00, 0);
    p->connected = 0;
    memcpy(f + n, "\x11\x00\x0a\x00", 4);
    n += 4;
    if (re) {
        memcpy(f + n, g_bssid, 6);
        n += 6;
    }
    f[n++] = 0;
    f[n++] = (unsigned char)strlen(g_conf.ssid);
    memcpy(f + n, g_conf.ssid, strlen(g_conf.ssid));
    n += (unsigned)strlen(g_conf.ssid);
    memcpy(f + n, "\x30\x14\x01\x00\x00\x0f\xac\x04\x01\x00\x00\x0f\xac\x04\x01\x00\x00\x0f\xac\x02\x00\x00", 22);
    n += 22;
    f[n++] = 45;
    f[n++] = 26;
    memset(f + n, 0, 26);
    f[n] = 0x20;
    f[n + 3] = 0xff;
    n += 26;
    memcpy(f + n, "\xdd\x07\x00\x50\xf2\x02\x00\x01\x00", 9);
    n += 9;
    from_air(f, n);
}

static void ph_join(struct phone* p)
{
    unsigned char f[40];
    ph_head(p, f, 0xb0, 0);
    memcpy(f + 24, "\0\0\1\0\0\0", 6);
    from_air(f, 30);
    go(20);
    ph_assoc(p, 0);
    go(20);
}

/* a data frame of the phone's; pn 0: the next one */
static void ph_says(struct phone* p, unsigned char tag, unsigned long long pn, int doze)
{
    unsigned char f[200], out[250];
    const unsigned hl = ph_head(p, f, 0x88, doze ? 0x11 : 0x01);
    memcpy(f + hl, "\xaa\xaa\x03\x00\x00\x00\x08\x00", 8);
    memset(f + hl + 8, 0x77, 60);
    f[hl + 8] = tag;
    from_air(out, (unsigned)ccmp_encrypt(p->ptk + PTK_TK, f, hl, hl + 68, pn ? pn : ++p->pn, 0, out));
}

/* ---- nbt_carplay's side: what came for it, a frame of its own ---- */

static unsigned g_got;
static unsigned char g_got_tag;

static void got_look(void)
{
    static struct wl_reader r;
    unsigned type, len;
    const unsigned char* p;
    wl_init(&r);
    while (g_lq_n) {
        const unsigned at = g_lq_at;
        g_lq_at = (g_lq_at + 1) % LINKQ;
        --g_lq_n;
        wl_feed(&r, g_lq + at, 1);
        while (wl_next(&r, &type, &p, &len) == 1)
            if (type == WL_FRAME_TO_STACK) {
                ++g_got;
                g_got_tag = p[14];
            }
    }
}

static void stack_says(const unsigned char* da, unsigned char tag)
{
    unsigned char e[80];
    memcpy(e, da, 6);
    memcpy(e + 6, "\x02\x00\x00\x00\x00\x01\x08\x00", 8);
    memset(e + 14, 0x33, 66);
    e[14] = tag;
    pthread_mutex_lock(&g_ap_m);
    ap_from_stack(&g_ap, e, sizeof(e));
    pthread_mutex_unlock(&g_ap_m);
}

/* both ways once: 1, the other side got each */
static int talk(struct phone* p, unsigned char tag)
{
    const unsigned heard = p->heard;
    got_look();
    g_got = 0;
    ph_says(p, tag, 0, 0);
    go(20);
    stack_says(p->mac, (unsigned char)(tag + 1));
    go(20);
    got_look();
    return g_got == 1 && g_got_tag == tag && p->heard == heard + 1 && p->tag == (unsigned char)(tag + 1);
}

static void efuse_make(void)
{
    const unsigned at = offsetof(struct r12a_rom, macaddr_21a);
    unsigned char rom[1024];
    unsigned b, n = 0;
    memset(rom, 0xff, sizeof(rom));
    memcpy(rom + at, g_bssid, 6);
    memset(g_efuse, 0xff, sizeof(g_efuse));
    for (b = at / 8; b <= (at + 5) / 8; ++b) {   /* one 8-byte block each, the long header */
        g_efuse[n++] = (unsigned char)(0x0f | (b & 7) << 5);
        g_efuse[n++] = (unsigned char)((b >> 3) << 4);
        memcpy(g_efuse + n, rom + 8 * b, 8);
        n += 8;
    }
}

static void start(int by_stick)   /* 0: with wifi-no-hwcrypto */
{
    memset(&g_conf, 0, sizeof(g_conf));
    strcpy(g_conf.ssid, "NBT-Test");
    strcpy(g_conf.passphrase, "correct horse battery");
    strcpy(g_conf.country, "DE");
    g_conf.channel = 36;
    wpa_pmk(g_conf.passphrase, (const unsigned char*)g_conf.ssid, (unsigned)strlen(g_conf.ssid), g_pmk);
    memset(g_fw, 0x90, sizeof(g_fw));
    efuse_make();
    t_off_file = !by_stick;
    g_chip = CHIP_GOOD;
    g_hold = 0;
    g_waiting = g_nrx = g_rx_at = 0;
    g_nw = 0;
    g_on_air = g_by_chip = g_in_clear = g_bad_desc = g_icv_dropped = g_deauth = 0;
    g_p[0].connected = g_p[1].connected = 0;
    g_p[0].heard = g_p[0].heard_hw = g_p[0].bad = g_p[1].heard = g_p[1].heard_hw = g_p[1].bad = 0;
    g_fail_cam = 0;
    g_fail_addr = 0;
    g_reg_us = 125;
    g_stop = 0;
    g_client = 1;                            /* somebody listens (got_look) */
    g_lq_n = 0;
    t_log_n = 0;
    t_log[0] = 0;
    getcontext(&g_run_uc);
    g_run_uc.uc_stack.ss_sp = g_run_stack;
    g_run_uc.uc_stack.ss_size = sizeof(g_run_stack);
    g_run_uc.uc_link = 0;
    makecontext(&g_run_uc, run_entry, 0);
    g_running = 1;
    go(100);
}

static void stop(void)
{
    g_stop = 1;
    go(1000);
}

static int logged(const char* s)
{
    return strstr(t_log, s) != 0;
}

/* ---- with wifi-no-hwcrypto ---- */

/* a session with most of what happens in one: two phones, data both ways, a replay, dozing, silence, group frames */
static void session(void)
{
    unsigned i;
    start(0);
    ph_join(&g_p[0]);
    for (i = 0; i < 60; ++i)
        talk(&g_p[0], (unsigned char)i);
    stack_says((const unsigned char*)"\xff\xff\xff\xff\xff\xff", 1);
    ph_says(&g_p[0], 1, 3, 0);
    ph_says(&g_p[0], 2, 0, 1);
    go(20);
    stack_says(g_p[0].mac, 3);
    stack_says(g_p[0].mac, 4);
    go(60);
    ph_says(&g_p[0], 5, 0, 0);
    go(31000);
    ph_assoc(&g_p[0], 1);
    go(40);
    talk(&g_p[0], 6);
    ph_leave(&g_p[0]);
    go(300);
    ph_join(&g_p[1]);
    talk(&g_p[1], 7);
    go(65000);
    ph_join(&g_p[1]);
    talk(&g_p[1], 8);
    stop();
}

#ifndef TRACE_ONLY

/* ---- what the register writes were ---- */

static unsigned writes_to(unsigned addr, unsigned from)
{
    unsigned i, n = 0;
    for (i = from; i < g_nw; ++i)
        n += g_w[i].addr == addr;
    return n;
}
static unsigned written(unsigned addr)   /* the last value */
{
    unsigned i;
    for (i = g_nw; i--;)
        if (g_w[i].addr == addr)
            return g_w[i].v;
    return 0xdeadbeef;
}

/* the key memory writes from g_w[from] on: exactly these (word in the key memory, value), each as data then command */
static int cam_writes(unsigned from, const unsigned (*want)[2], unsigned n)
{
    unsigned i, k = 0;
    for (i = from; i < g_nw; ++i) {
        if (g_w[i].addr != REG_CAMWRITE && g_w[i].addr != REG_CAMCMD)
            continue;
        if (k == 2 * n || g_w[i].n != 4 ||
            g_w[i].addr != (k % 2 ? REG_CAMCMD : REG_CAMWRITE) ||
            g_w[i].v != (k % 2 ? 0x80010000u | want[k / 2][0] : want[k / 2][1]))
            return 0;
        ++k;
    }
    return k == 2 * n;
}

static unsigned le4(const unsigned char* b)
{
    return b[0] | (unsigned)b[1] << 8 | (unsigned)b[2] << 16 | (unsigned)b[3] << 24;
}

static int key_words(const struct phone* p, unsigned (*w)[2], int with_old)
{
    static const unsigned char ORDER[8] = {6, 7, 2, 3, 4, 5, 1, 0};
    int i, n = 0;
    if (with_old)
        for (i = 0; i < 6; ++i, ++n) {
            w[n][0] = (unsigned)i;
            w[n][1] = 0;
        }
    for (i = 0; i < 8; ++i, ++n) {
        const unsigned k = ORDER[i];
        w[n][0] = k;
        w[n][1] = k >= 6 ? 0 : k >= 2 ? le4(p->ptk + PTK_TK + 4 * (k - 2)) : k == 1 ? le4(p->mac + 2)
                  : 0x8010u | (unsigned)p->mac[0] << 16 | (unsigned)p->mac[1] << 24;
    }
    return n;
}

static const unsigned GONE[6][2] = {{0, 0}, {1, 0}, {2, 0}, {3, 0}, {4, 0}, {5, 0}};

static int key_in_chip(void)   /* anything of a key */
{
    unsigned i;
    for (i = 0; i < 64 * 8; ++i)
        if (g_cam[i])
            return 1;
    return 0;
}

static void test_off(void)
{
    session();
    check("with wifi-no-hwcrypto: the security block off, no key, no decryption asked for, no cipher in a descriptor",
          !writes_to(REG_CAMWRITE, 0) && writes_to(REG_CAMCMD, 0) == 1 && writes_to(REG_SECCFG, 0) == 1 &&
          written(REG_SECCFG) == 0 && !(written(REG_RCR) & 0x200) && !g_by_chip && !g_bad_desc && !g_in_clear);
    check("... CCMP in software, and the log says no more than before",
          logged("handshake done (ccmp=sw, ampdu-rx=off)") && !logged("ccmp=hw") && !logged("stick en") &&
          !logged("by the stick"));
    check("... the phones got everything", g_p[0].heard == 64 && g_p[1].heard == 2 && !g_p[0].bad && !g_p[1].bad);
}

/* ---- with it ---- */

static void test_session(void)
{
    unsigned w[20][2], at, n, i, ok;
    struct phone* p = &g_p[0];
    start(1);
    check("the security block on (CR ENSEC), the key memory cleared once, no key yet",
          (g_reg[REG_CR + 1] & 0x02) && writes_to(REG_CAMCMD, 0) == 1 && written(REG_CAMCMD) == 0xc0000000u &&
          !key_in_chip());
    check("... SECCFG 0x0027: encryption by the key memory, no search for group frames, no decryption yet",
          written(REG_SECCFG) == 0x0027 && !(written(REG_RCR) & 0x200));
    check("... said once at the start", logged("wifi: the stick encrypts and decrypts the phone's frames"));
    at = g_nw;
    ph_join(p);
    n = (unsigned)key_words(p, w, 0);
    check("after the handshake the key's eight words, in FreeBSD's order, the valid bit last", cam_writes(at, w, n));
    check("... AES 4, key id 0, valid, the phone's address (both sources' layout) in entry 0",
          g_cam[0] == (0x8010u | (unsigned)p->mac[0] << 16 | (unsigned)p->mac[1] << 24) && g_cam[1] == le4(p->mac + 2) &&
          !g_cam[6] && !g_cam[7] && !memcmp(g_cam + 2, p->ptk + PTK_TK, 16));
    check("... then SECCFG 0x002f and the frames with a wrong MIC asked for",
          written(REG_SECCFG) == 0x002f && (written(REG_RCR) & 0x200));
    check("... the log's line says hw", logged("handshake done (ccmp=hw, ampdu-rx=off)"));
    at = g_by_chip;
    stack_says(p->mac, 0x11);
    go(20);
    check("before the chip has decrypted anything we encrypt", p->heard == 1 && p->tag == 0x11 && g_by_chip == at);
    for (ok = 1, i = 0; i < 100; ++i)
        ok &= (unsigned)talk(p, (unsigned char)i);
    check("100 frames each way: every one arrives, the chip did them all",
          ok && g_by_chip == 100 && p->heard_hw == 100 && !p->bad && !g_in_clear && !g_bad_desc &&
          g_ap.sta.hw_rx_frames == 100 && g_ap.sta.hw_tx_frames == 100 && g_ap.sta.sw_rx_frames == 0 &&
          g_ap.sta.sw_tx_frames == 1);
    got_look();
    g_got = 0;
    ph_says(p, 0x55, p->pn, 0);
    ph_says(p, 0x55, p->pn - 7, 0);
    go(20);
    got_look();
    check("the packet numbers are checked: the last frame again and an older one are dropped",
          g_got == 0 && g_ap.sta.rx_replays == 2 && g_ap.sta.state == 3);
    at = p->heard_hw;
    stack_says((const unsigned char*)"\x01\x00\x5e\x00\x00\xfb", 0x66);
    go(20);
    check("a group frame goes to the phone's own address under its key, by the chip", p->tag == 0x66 && p->heard_hw == at + 1);
    ph_says(p, 1, 0, 1);
    go(20);
    at = g_by_chip;
    n = p->heard;
    stack_says(p->mac, 0x71);
    stack_says(p->mac, 0x72);
    go(20);
    ok = p->heard == n;
    ph_says(p, 2, 0, 0);
    go(20);
    check("frames for a dozing phone wait, and are encrypted by us", ok && p->heard == n + 2 && g_by_chip == at && !p->bad);
    check("... after that the chip again", talk(p, 0x20) && g_by_chip == at + 1);
    go(31000);
    check("the statistics line has the chip's and our frames",
          logged("; by the stick 105 in / 102 out, in software 0 / 3, not decrypted by it 0; to nbt_carplay"));

    /* it leaves while the chip still has frames for it */
    g_hold = 1;
    for (i = 0; i < 5; ++i)
        stack_says(p->mac, (unsigned char)(0x30 + i));
    n = p->heard;
    at = g_nw;
    ph_leave(p);
    go(40);
    check("the phone leaves: no more decryption at once (SECCFG 0x0027)", written(REG_SECCFG) == 0x0027 &&
                                                                         !(written(REG_RCR) & 0x200));
    go(3000);
    check("... the key stays while the chip has frames to encrypt with it", key_in_chip() && !writes_to(REG_CAMWRITE, at));
    g_hold = 0;
    queue_run();
    check("... they go out encrypted", p->heard == n + 5 && !p->bad && !g_in_clear);
    go(300);
    check("... then it is taken out, the valid bit first", !key_in_chip() && cam_writes(at, GONE, 6));
    stop();
}

/* a new key while the old one is still in the chip: another phone, the same one without leaving */
static void test_next_key(void)
{
    unsigned w[20][2], at;
    int ok;
    start(1);
    ph_join(&g_p[0]);
    ok = talk(&g_p[0], 1) && talk(&g_p[0], 3) && g_by_chip == 2;
    ph_leave(&g_p[0]);
    go(20);
    ok = ok && key_in_chip();
    at = g_nw;
    ph_join(&g_p[1]);
    check("another phone at once: the old key out, the new one in",
          ok && cam_writes(at, w, (unsigned)key_words(&g_p[1], w, 1)) && written(REG_SECCFG) == 0x002f);
    check("... and used", talk(&g_p[1], 5) && talk(&g_p[1], 7) && g_by_chip == 4 && !g_p[1].bad && !g_p[0].bad && !g_in_clear);
    at = g_nw;
    ph_assoc(&g_p[1], 1);
    go(20);
    check("the same phone again without leaving: the old key out, the new one in",
          g_ap.sta.state == 3 && cam_writes(at, w, (unsigned)key_words(&g_p[1], w, 1)));
    ok = 0;
    for (; at < g_nw && ok < 2; ++at)        /* 0x0027 comes before the first key memory write */
        if (g_w[at].addr == REG_SECCFG && ok == 0)
            ok = g_w[at].v == 0x0027 ? 1 : 3;
        else if (g_w[at].addr == REG_CAMWRITE)
            ok = ok == 1 ? 2 : 3;
    check("... with the decryption off in between", ok == 2 && written(REG_SECCFG) == 0x002f);
    check("... and used", talk(&g_p[1], 9) && talk(&g_p[1], 11) && g_by_chip == 6 && !g_p[1].bad && !g_in_clear);
    stop();
}

/* wifi-no-hwcrypto comes and goes while the access point runs */
static void test_file_changes(void)
{
    unsigned at;
    int ok;
    struct phone* p = &g_p[0];
    start(1);
    ph_join(p);
    ok = talk(p, 1) && g_by_chip == 1;
    t_off_file = 1;
    check("wifi-no-hwcrypto comes: the connection goes on with the chip", ok && talk(p, 3) && g_by_chip == 2);
    ph_leave(p);
    go(1500);
    ok = !key_in_chip();
    at = g_nw;
    ph_join(p);
    ok = ok && talk(p, 1) && talk(p, 3);
    check("... the next one is in software, nothing written, not a word of an error",
          ok && g_by_chip == 2 && !writes_to(REG_CAMWRITE, at) && !writes_to(REG_SECCFG, at) &&
          logged("handshake done (ccmp=sw") && !logged("could not be written") && !logged("does not work"));
    ph_leave(p);
    go(1500);
    t_off_file = 0;
    ph_join(p);
    check("... it is gone again: the chip again", talk(p, 1) && talk(p, 3) && g_by_chip == 4 && !p->bad && !g_in_clear);
    stop();
    start(0);
    t_off_file = 0;
    ph_join(p);
    check("there at the start and gone while the access point runs: nothing till nbt_wifi or the stick starts again",
          talk(p, 1) && !g_by_chip && !writes_to(REG_CAMWRITE, 0) && !(g_reg[REG_CR + 1] & 2));
    stop();
    setenv("NBT_WIFI_NO_HWCRYPTO", "1", 1);
    start(1);
    ph_join(p);
    check("NBT_WIFI_NO_HWCRYPTO=1: as the file", talk(p, 1) && !g_by_chip && !writes_to(REG_CAMWRITE, 0));
    stop();
    unsetenv("NBT_WIFI_NO_HWCRYPTO");
}

/* the chip's decryption never works: 8 s, then software for good, the connection stays */
static void test_no_proof(int how, const char* name, int lost)
{
    char what[200];
    unsigned i, at;
    int ok = 1;
    struct phone* p = &g_p[0];
    start(1);
    g_chip = how;
    ph_join(p);
    for (i = 0; i < 20; ++i) {
        const int got = talk(p, (unsigned char)(2 * i));
        ok &= lost ? !got && p->heard == i + 1 : got;
    }
    go(7000);
    snprintf(what, sizeof(what), "%s: %s, ours go out in software", name,
             lost ? "the phone's frames are lost (at most 8 s)" : "every frame arrives");
    check(what, ok && !g_by_chip && g_ap.sta.hw_ccmp == 1 && !p->bad && !g_in_clear);
    go(400);
    snprintf(what, sizeof(what), "%s: after 8 s in software, one line in the log, the key out", name);
    check(what, g_ap.sta.state == 3 && !g_ap.sta.hw_ccmp && !key_in_chip() && written(REG_SECCFG) == 0x0027 &&
                logged("encryption in the stick does not work: no frame decrypted by it in 8 s (0 decrypted by it, 20 not"));
    at = g_nw;
    for (i = 0; i < 70; ++i)
        ok &= talk(p, (unsigned char)(2 * i)) || lost;
    ok &= talk(p, 0x42);
    snprintf(what, sizeof(what), "%s: the connection goes on, not a new one", name);
    check(what, ok && !g_deauth && p->connected && !g_by_chip && !p->bad);
    ph_leave(p);
    go(100);
    ph_join(&g_p[1]);
    ok = talk(&g_p[1], 1) && talk(&g_p[1], 3);
    snprintf(what, sizeof(what), "%s: the next phone: software, nothing written", name);
    check(what, ok && !writes_to(REG_CAMWRITE, at) && !writes_to(REG_SECCFG, at) && !g_by_chip &&
                logged("handshake done (ccmp=sw"));
    stop();
    start(1);
    ph_join(p);
    snprintf(what, sizeof(what), "%s: the stick started again in the same run of the program: software from the start", name);
    check(what, talk(p, 1) && !writes_to(REG_CAMWRITE, 0) && written(REG_SECCFG) == 0 && !(g_reg[REG_CR + 1] & 2) &&
                !logged("wifi: the stick encrypts"));
    stop();
    g_hw_gave_up = 0;
}

/* it works and then no more */
static void test_fails_later(int how, const char* name, int lost)
{
    char what[200];
    unsigned i, chip;
    int ok = 1;
    struct phone* p = &g_p[0];
    start(1);
    ph_join(p);
    for (i = 0; i < 10; ++i)
        ok &= talk(p, (unsigned char)(2 * i));
    chip = g_by_chip;
    ok &= chip == 10;
    g_chip = how;
    for (i = 0; i < 50; ++i)
        ok &= talk(p, (unsigned char)(2 * i)) == !lost;
    ok &= g_ap.sta.hw_ccmp == 1 && g_by_chip == chip;
    g_chip = CHIP_GOOD;
    ok &= talk(p, 1) && g_by_chip == chip + 1;
    g_chip = how;
    for (i = 0; i < 50; ++i)
        ok &= talk(p, (unsigned char)(2 * i)) == !lost;
    snprintf(what, sizeof(what), "%s after a while: 50 frames in a row, ours in software from the first; one good one: the "
             "chip again", name);
    check(what, ok && g_ap.sta.hw_ccmp == 1 && !logged("does not work") && !p->bad && !g_in_clear);
    ph_says(p, 1, 0, 0);
    go(20);
    snprintf(what, sizeof(what), "%s: at the 51st software for good", name);
    check(what, !g_ap.sta.hw_ccmp &&
                logged("does not work: 51 frames in a row not decrypted by it (11 decrypted by it, 101 not"));
    go(1200);
    for (ok = 1, i = 0; i < 20; ++i)
        ok &= talk(p, (unsigned char)(2 * i));
    snprintf(what, sizeof(what), "%s: the connection goes on", name);
    check(what, ok && !key_in_chip() && !g_deauth && !p->bad && !g_in_clear && g_by_chip == chip + 1);
    stop();
    g_hw_gave_up = 0;
}

/* register writes that fail or are slow */
static void test_bad_bus(void)
{
    static const unsigned ADDR[2] = {REG_RCR, REG_SECCFG};
    int i, ok = 1, later = 1;
    long long t;
    struct phone* p = &g_p[0];
    for (i = 1; i <= 18; ++i) {              /* each of the sixteen; then the two after them */
        const char* line;
        start(1);
        if (i <= 16)
            g_fail_cam = i;
        else
            g_fail_addr = ADDR[i - 17];
        ph_join(p);
        ok &= g_ap.sta.state == 3 && !g_ap.sta.hw_ccmp && logged("handshake done (ccmp=sw") &&
              (line = strstr(t_log, "the key could not be written (5): this connection in software")) != 0 &&
              !strstr(line + 40, "could not be written");
        ok &= talk(p, 1) && talk(p, 3) && !g_by_chip && !g_in_clear && !p->bad;
        g_fail_cam = 0;
        g_fail_addr = 0;
        go(5000);
        later &= !key_in_chip() && written(REG_SECCFG) == 0x0027 && g_sc.hwkey == RTWN_HWKEY_NONE && talk(p, 5) && !g_by_chip;
        ph_leave(p);
        go(40);
        ph_join(p);
        later &= g_ap.sta.hw_ccmp == 1 && talk(p, 1) && g_by_chip == 1;
        stop();
    }
    check("a register write of the key fails, whichever: one line in the log, this connection in software", ok);
    check("... what was written is taken out again later, the next connection has its key in the chip", later);
    start(1);
    g_reg_us = 200000;
    ph_join(p);
    ok = !g_ap.sta.hw_ccmp && logged("the key could not be written (110)");
    pthread_mutex_lock(&g_ap_m);
    while (rtwn_r21au_key_del(&g_sc, 1))
        ;
    t = t_us;
    ok &= rtwn_r21au_key_set(&g_sc, p->mac, p->ptk + PTK_TK) == ETIMEDOUT;
    t = t_us - t;
    pthread_mutex_unlock(&g_ap_m);
    g_reg_us = 125;
    check("a slow bus: given up after 1 s (and the registers under way)", ok && t < 1500000);
    go(3000);
    check("... software, and the half key taken out", talk(p, 1) && !g_by_chip && !key_in_chip());
    stop();
    start(1);
    t = t_us;
    ph_join(p);
    ok = g_ap.sta.hw_ccmp == 1;
    stop();
    check("a healthy bus: the key is in within the handshake", ok && t_us - t < 1500000);
}

/* the wait for the chip's queue, for sticks with one to four pipes; its end when the chip never reports it empty */
static void test_queue(void)
{
    unsigned i;
    struct phone* p = &g_p[0];
    for (i = 1; i <= 4; ++i) {
        char what[120];
        int ok;
        g_pipes = i;
        start(1);
        ph_join(p);
        ok = talk(p, 1) && g_by_chip == 1;
        g_hold = 1;
        stack_says(p->mac, 0x44);
        ph_leave(p);
        go(3000);
        ok &= key_in_chip();
        g_hold = 0;
        queue_run();
        go(200);
        ok &= !key_in_chip() && g_by_chip == 2 && !g_in_clear && !p->bad;
        snprintf(what, sizeof(what), "%u bulk-out pipe%s: the key waits for the data's own queue", i, i > 1 ? "s" : "");
        check(what, ok);
        stop();
    }
    g_pipes = 3;
    start(1);
    ph_join(p);
    talk(p, 1);
    g_hold = 1;
    stack_says(p->mac, 0x44);
    ph_leave(p);
    go(9500);
    i = (unsigned)key_in_chip();
    go(1000);
    check("a queue that never gets empty: the key goes after 10 s", i && !key_in_chip());
    g_waiting = 0;
    stop();
}

static void test_ends(void)
{
    unsigned i, pause = 0, cam = 0, off = 0, at;
    start(1);
    ph_join(&g_p[0]);
    talk(&g_p[0], 1);
    at = g_nw;
    i = (unsigned)key_in_chip();
    stop();
    check("the program ends: the key is out of the chip", i && !key_in_chip() && !g_running);
    for (i = at; i < g_nw; ++i) {
        if (g_w[i].addr == REG_TXPAUSE && !pause)
            pause = i;
        if (g_w[i].addr == REG_CAMWRITE && !cam)
            cam = i;
        if (g_w[i].addr == REG_CR && !g_w[i].v && !off)
            off = i;
    }
    check("... after the sending has stopped, before the power goes", pause && pause < cam && cam < off);
    start(1);
    ph_join(&g_p[0]);
    talk(&g_p[0], 1);
    at = g_nw;
    g_stick_gone = 1;
    go(100);
    check("the stick is pulled out: the access point ends, nothing is written", !g_running && g_nw == at);
    start(1);
    ph_join(&g_p[0]);
    check("... plugged in again: a new key", talk(&g_p[0], 1) && g_by_chip == 1);
    stop();
}

static void test_bits(void)
{
    static const struct {
        unsigned dw0;
        int want;
    } RX[] = {{4u << 20, 1}, {4u << 20 | 1u << 23 | 1u << 26 | 0x04001234, 1}, {4u << 20 | 1u << 27, 0},
              {4u << 20 | 1u << 15, 0}, {4u << 20 | 1u << 14, 0}, {0, 0}, {1u << 20, 0}, {2u << 20, 0}, {3u << 20, 0},
              {5u << 20, 0}, {7u << 20, 0}};
    unsigned char b[2600], before[64], f[100];
    int ok = 1, used, flen, rssi, c2h;
    unsigned i, sent;
    for (i = 0; i < sizeof(RX) / sizeof(RX[0]); ++i) {
        memset(b, 0, 24);
        memcpy(b, &RX[i].dw0, 4);
        ok &= rtwn_r21au_rx_decrypted(b) == RX[i].want;
    }
    check("Rx descriptor: decrypted = cipher 4 (CCMP), not SWDEC, no ICV or CRC error", ok);
    start(1);
    memset(b, 0, 200);
    b[0] = 100;
    b[1] = 0x80;                             /* ICV error */
    ok = rtwn_r21au_rx_next(&g_sc, b, 200, &used, &flen, &rssi, &c2h) == b + 24 && flen == 96;
    g_sc.sc_hwcrypto = RTWN_CRYPTO_SW;
    ok &= rtwn_r21au_rx_next(&g_sc, b, 200, &used, &flen, &rssi, &c2h) == 0;
    g_sc.sc_hwcrypto = RTWN_CRYPTO_PAIR;
    check("... a frame with an ICV error comes up only when the stick may decrypt", ok);
    rtwn_r21au_tx_desc(&g_sc, b, 90, 0, 0, 19, 1);
    memcpy(before, b, 40);
    ok = rtwn_r21au_tx_desc_ccmp(&g_sc, b) == -1 && !memcmp(before, b, 40);
    sent = g_on_air;
    memset(f, 0, sizeof(f));
    f[0] = 0x88;
    f[1] = 0x42;
    g_ap.tx_hw = 1;
    ok &= ap_send(0, f, 90, 0, 0, 19, 1) == -1 && g_on_air == sent;
    g_ap.tx_hw = 0;
    check("a frame meant for the chip is not sent when the key is not there", ok);
    ph_join(&g_p[0]);
    ok = rtwn_r21au_tx_desc_ccmp(&g_sc, b) == 0;
    for (i = 0; i < 40; ++i)                 /* bits 23:22 of the second word, and the checksum over them */
        ok &= b[i] == (unsigned char)(i == 6 ? before[i] | 0xc0 : i == 28 ? before[i] ^ 0xc0 : before[i]);
    check("Tx descriptor: the cipher bits are 3 (AES), the checksum with them, nothing else changes", ok);
    stop();
}

/* anything in any order: nothing in the clear, nothing a phone cannot decrypt */
static void test_any_order(void)
{
    unsigned i, given_up = 0, chip = 0;
    int ok = 1;
    srand(1);
    for (i = 0; i < 40; ++i) {
        unsigned k;
        start(1);
        for (k = 0; k < 250; ++k) {
            struct phone* p = &g_p[g_p[1].connected ? 1 : 0];
            const int r = rand() % 100;
            if (r < 40 && p->connected)
                ph_says(p, (unsigned char)k, 0, rand() % 10 == 0);
            else if (r < 80 && p->connected)
                stack_says(p->mac, (unsigned char)k);
            else if (r < 82)
                g_chip = rand() % 2 ? CHIP_GOOD : rand() % 5;
            else if (r < 85)
                g_hold = !g_hold;
            else if (r < 87)
                g_fail_cam = rand() % 3 ? 0 : 1 + rand() % 20;
            else if (r < 88 && p->connected)
                ph_leave(p);
            else if (r < 89 && p->connected)
                ph_assoc(p, 1);
            else if (r < 92 && !g_p[0].connected && !g_p[1].connected)
                ph_join(&g_p[rand() % 2]);
            else
                go(rand() % 10 ? 20 : 1500);
            if (!g_hold)
                queue_run();
            ok &= !g_in_clear && !g_bad_desc && !g_p[0].bad && !g_p[1].bad;
        }
        g_hold = 0;
        g_fail_cam = 0;
        queue_run();
        stop();
        ok &= !g_in_clear && !key_in_chip();
        given_up += (unsigned)g_hw_gave_up;
        chip += g_by_chip;
        g_hw_gave_up = 0;
    }
    printf("     40 sessions of 250 steps: %u frames encrypted by the chip, given up in %u\n", chip, given_up);
    check("40 sessions in any order: nothing in the clear, nothing a phone cannot decrypt, no key left at the end",
          ok && chip > 500 && given_up > 0 && given_up < 40);
}

#endif

int main(int argc, char** argv)
{
    if (argc == 3 && !strcmp(argv[1], "trace")) {
        g_trace = fopen(argv[2], "w");
        if (!g_trace)
            return 2;
        session();
        fprintf(g_trace, "%s", t_log);
        fclose(g_trace);
        printf("%u bytes of log, %u register writes, %u data frames\n", t_log_n, g_nw, g_on_air);
        return 0;
    }
#ifndef TRACE_ONLY
    test_off();
    test_session();
    test_next_key();
    test_file_changes();
    test_no_proof(CHIP_LEAVES_IT, "the chip decrypts nothing", 0);
    test_no_proof(CHIP_LIES, "the chip says decrypted and has not", 0);
    test_no_proof(CHIP_WRONG_MIC, "the chip finds every MIC wrong", 1);
    test_no_proof(CHIP_GARBLES, "the chip makes garbage and says decrypted", 1);
    test_fails_later(CHIP_LEAVES_IT, "nothing decrypted", 0);
    test_fails_later(CHIP_LIES, "said to be decrypted", 0);
    test_fails_later(CHIP_WRONG_MIC, "every MIC wrong", 1);
    test_fails_later(CHIP_GARBLES, "garbage", 1);
    test_bad_bus();
    test_queue();
    test_ends();
    test_bits();
    test_any_order();
    printf("%d checks: %s\n", g_checks, g_failed ? "FAILED" : "all passed");
#endif
    return g_failed;
}
