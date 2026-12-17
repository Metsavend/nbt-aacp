/* The NBT's own Wi-Fi module (wifi_onboard.h).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 * (license and the section 7 permission for the head unit's libraries: NOTICE.md, "GPLv3 parts")
 */
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <poll.h>
#include <signal.h>
#include <stddef.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <net/if.h>
#include <net/bpf.h>
#include <net/if_dl.h>
#include "wifi_onboard.h"

void say(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

static const char* const DIRS[] = {"/opt/conn/bin", "/sbin", "/bin", "/usr/sbin", "/usr/bin", "/opt/sys/bin", 0};
static char LIBS[] = "LD_LIBRARY_PATH=/lib:/usr/lib:/lib/dll:/opt/sys/lib:/opt/conn/lib:/opt/mm/lib:/fs/sda0/lib:/boot/lib:"
                     "/opt/share/lib";
static char PATHS[] = "PATH=/bin:/sbin:/usr/bin:/usr/sbin:/opt/conn/bin";

/* a record's header up to bh_hdrlen (sizeof(struct bpf_hdr) may have 2 bytes of padding the kernel does not write) */
#define BPF_HDR (offsetof(struct bpf_hdr, bh_hdrlen) + sizeof(((struct bpf_hdr*)0)->bh_hdrlen))

static int g_bpf = -1;
static unsigned char* g_buf;
static unsigned g_len;
static unsigned char g_mac[6];
static int g_started;

static const char* program(const char* name, char* path, size_t size)
{
    int i;
    for (i = 0; DIRS[i]; ++i) {
        snprintf(path, size, "%s/%s", DIRS[i], name);
        if (access(path, X_OK) == 0)
            return path;
    }
    return 0;
}

/* argv[0] (looked for in DIRS) run for at most 10 s, what it prints into out; its exit status, -1 = not run, killed. No
 * shell: the name and the passphrase are arguments as they are. spawn(): QNX has no fork() in a program with threads.
 * secret: nothing of what it prints in the log */
static int run(char* argv[], char* out, size_t size, int secret)
{
    char path[64];
    char* env[] = {PATHS, LIBS, 0};
    struct inheritance inh;
    int p[2], map[3], status = 0, left = 10000, nul;
    size_t n = 0;
    pid_t pid;
    out[0] = 0;
    if (!program(argv[0], path, sizeof(path))) {
        say("onboard: %s not found", argv[0]);
        return -1;
    }
    nul = open("/dev/null", O_RDONLY);
    if (nul < 0 || pipe(p)) {
        if (nul >= 0)
            close(nul);
        return -1;
    }
    fcntl(p[0], F_SETFD, FD_CLOEXEC);
    map[0] = nul;
    map[1] = map[2] = p[1];
    memset(&inh, 0, sizeof(inh));
    inh.flags = SPAWN_SETSIGDEF | SPAWN_SETSIGMASK;
    sigfillset(&inh.sigdefault);
    sigemptyset(&inh.sigmask);
    pid = spawn(path, 3, map, &inh, argv, env);
    close(p[1]);
    close(nul);
    if (pid < 0) {
        say("onboard: %s: %s", path, strerror(errno));
        close(p[0]);
        return -1;
    }
    while (left > 0) {
        struct pollfd q;
        char b[256];
        ssize_t r;
        q.fd = p[0];
        q.events = POLLIN;
        q.revents = 0;
        if (poll(&q, 1, 200) <= 0) {
            left -= 200;
            continue;
        }
        r = read(p[0], b, sizeof(b));
        if (r <= 0)
            break;
        if ((size_t)r > size - 1 - n)
            r = (ssize_t)(size - 1 - n);
        memcpy(out + n, b, (size_t)r);
        n += (size_t)r;
        out[n] = 0;
    }
    close(p[0]);
    if (left <= 0) {
        say("onboard: %s %s does not end: stopped", argv[0], argv[1] ? argv[1] : "");
        kill(pid, SIGKILL);
    }
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
    }
    status = left > 0 && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    {
        char line[200];
        size_t i, k = 0;
        for (i = 0; out[i] && k < sizeof(line) - 1; ++i) {
            const char c = out[i] == '\n' || out[i] == '\t' || out[i] == '\r' ? ' ' : out[i];
            if (c != ' ' || (k && line[k - 1] != ' '))
                line[k++] = c;
        }
        line[k] = 0;
        say("onboard: %s %s: %d%s%s", argv[0], argv[1] ? argv[1] : "", status, k && !secret ? ": " : "", secret ? "" : line);
    }
    return status;
}
#define RUN(secret, ...) run((char*[]){__VA_ARGS__, 0}, out, sizeof(out), secret)

/* the interface's Ethernet address: 0, -1 = no such interface */
static int address(unsigned char mac[6])
{
    struct ifaddrs *all = 0, *a;
    int rc = -1;
    if (getifaddrs(&all))
        return -1;
    for (a = all; a; a = a->ifa_next) {
        const struct sockaddr_dl* d = (const struct sockaddr_dl*)a->ifa_addr;
        if (strcmp(a->ifa_name, ONBOARD_IF) || !d || d->sdl_family != AF_LINK || d->sdl_alen != 6)
            continue;
        memcpy(mac, LLADDR(d), 6);
        rc = 0;
    }
    freeifaddrs(all);
    return rc;
}

int onboard_present(void)
{
    char path[64];
    unsigned char mac[6];
    return program("uaputl", path, sizeof(path)) && address(mac) == 0;
}

static int bpf_open(void)
{
    struct ifreq ifr;
    unsigned on = 1, off = 0, type = DLT_EN10MB;
    struct timeval t = {0, 500000};
    int i;
    char name[16];
    g_bpf = open("/dev/bpf", O_RDWR);
    for (i = 0; g_bpf < 0 && i < 4; ++i) {
        snprintf(name, sizeof(name), "/dev/bpf%d", i);
        g_bpf = open(name, O_RDWR);
    }
    if (g_bpf < 0) {
        say("onboard: /dev/bpf: %s", strerror(errno));
        return -1;
    }
    fcntl(g_bpf, F_SETFD, FD_CLOEXEC);
    g_len = 262144;   /* a burst of picture must not push the sound's packets out; less if the stack does not give it */
    if (ioctl(g_bpf, BIOCSBLEN, &g_len) < 0)
        say("onboard: BIOCSBLEN: %s", strerror(errno));
    memset(&ifr, 0, sizeof(ifr));
    snprintf(ifr.ifr_name, sizeof(ifr.ifr_name), "%s", ONBOARD_IF);
    if (ioctl(g_bpf, BIOCSETIF, &ifr) < 0 || ioctl(g_bpf, BIOCGBLEN, &g_len) < 0 || g_len < 2048 || g_len > 1048576) {
        say("onboard: BPF on %s: %s", ONBOARD_IF, strerror(errno));
        return -1;
    }
    if (ioctl(g_bpf, BIOCGDLT, &type) == 0 && type != DLT_EN10MB) {
        say("onboard: BPF on %s: link type %u, not Ethernet", ONBOARD_IF, type);
        return -1;
    }
    if (ioctl(g_bpf, BIOCIMMEDIATE, &on) < 0 || ioctl(g_bpf, BIOCSRTIMEOUT, &t) < 0 || ioctl(g_bpf, BIOCSHDRCMPLT, &on) < 0) {
        say("onboard: BPF's settings: %s", strerror(errno));
        return -1;
    }
    if (ioctl(g_bpf, BIOCSSEESENT, &off) < 0)   /* ours are left out in onboard_read too */
        say("onboard: BIOCSSEESENT: %s", strerror(errno));
    say("onboard: BPF buffer %u bytes", g_len);
    g_buf = (unsigned char*)malloc(g_len);
    return g_buf ? 0 : -1;
}

int onboard_start(const struct wifi_conf* conf, unsigned char mac[6], unsigned* channel)
{
    char out[2048], number[8];
    const int set = conf->channel >= 1 && conf->channel <= 13;   /* in wifi.conf; else the module's own */
    int bad = 0;
    onboard_stop();
    g_started = 1;
    RUN(0, "uaputl", "bss_stop");   /* fails when none runs */
    bad += RUN(0, "uaputl", "sys_cfg_ssid", (char*)conf->ssid) != 0;
    bad += RUN(0, "uaputl", "sys_cfg_protocol", "32") != 0;                 /* WPA2 */
    bad += RUN(0, "uaputl", "sys_cfg_pwk_cipher", "32", "8") != 0;          /* CCMP */
    bad += RUN(0, "uaputl", "sys_cfg_gwk_cipher", "8") != 0;
    bad += RUN(1, "uaputl", "sys_cfg_wpa_passphrase", (char*)conf->passphrase) != 0;
    bad += RUN(0, "uaputl", "sys_cfg_eapol_pwk_hsk", "1000", "3") != 0;
    bad += RUN(0, "uaputl", "sys_cfg_rates_ext", "rates", "0x82", "0x84", "0x0b", "0x16", "0x8c", "0x12", "0x98", "0x24",
               "0xb0", "0x48", "0x60", "0x6c") != 0;
    if (set) {
        snprintf(number, sizeof(number), "%u", conf->channel);
        bad += RUN(0, "uaputl", "sys_cfg_channel", number) != 0;
    }
    bad += RUN(0, "ifconfig", ONBOARD_IF, ONBOARD_ADDRESS, "netmask", "255.255.255.0", "up") != 0;
    bad += RUN(0, "uaputl", "sys_cfg_radio_ctl", "0") != 0;                 /* the radio on */
    if (bad)
        say("onboard: %d settings failed (above); trying all the same", bad);
    if (RUN(0, "uaputl", "bss_start")) {
        say("onboard: the access point did not start");
        goto fail;
    }
    RUN(0, "uaputl", "sys_cfg_channel");
    *channel = onboard_channel(out);
    if (!*channel) {
        *channel = set ? conf->channel : ONBOARD_CHANNEL;
        say("onboard: the channel in use is not known, taken as %u", *channel);
    }
    if (address(g_mac)) {
        say("onboard: %s has no address", ONBOARD_IF);
        goto fail;
    }
    if (bpf_open())
        goto fail;
    memcpy(mac, g_mac, 6);
    return 0;
fail:
    onboard_stop();
    return -1;
}

void onboard_stop(void)
{
    char out[512];
    if (g_bpf >= 0)
        close(g_bpf);
    g_bpf = -1;
    free(g_buf);
    g_buf = 0;
    if (g_started)
        RUN(0, "uaputl", "bss_stop");
    g_started = 0;
}

int onboard_read(void (*frame)(const unsigned char* f, unsigned n))
{
    const ssize_t n = read(g_bpf, g_buf, g_len);
    unsigned at = 0;
    int count = 0;
    if (n < 0) {
        if (errno == EINTR || errno == EAGAIN || errno == ETIMEDOUT)
            return 0;
        say("onboard: BPF read: %s", strerror(errno));
        return -1;
    }
    if (!n) {   /* the time is up; should the stack answer at once without a frame: no busy loop */
        usleep(2000);
        return 0;
    }
    while (at + BPF_HDR <= (unsigned)n) {
        struct bpf_hdr h;
        const unsigned char* f;
        unsigned fn, step;
        memset(&h, 0, sizeof(h));
        memcpy(&h, g_buf + at, BPF_HDR);
        step = onboard_record(g_buf + at, (unsigned)n - at, h.bh_caplen, h.bh_hdrlen, &f, &fn);
        if (!step)
            break;
        if (fn >= 14 && fn == h.bh_datalen && memcmp(f + 6, g_mac, 6)) {
            frame(f, fn);
            ++count;
        }
        at += step;
    }
    return count;
}

int onboard_write(const unsigned char* f, unsigned n)
{
    return g_bpf >= 0 && write(g_bpf, f, n) == (ssize_t)n ? 0 : -1;
}

unsigned long long onboard_dropped(void)
{
    struct bpf_stat st;
    memset(&st, 0, sizeof(st));
    return g_bpf >= 0 && ioctl(g_bpf, BIOCGSTATS, &st) == 0 ? (unsigned long long)st.bs_drop : 0;
}

void onboard_stations(void)
{
    char out[1024];
    RUN(0, "uaputl", "sta_list");
}
