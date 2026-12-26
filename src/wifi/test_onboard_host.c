/* nbt_wifi host test: the head unit's own Wi-Fi module (wifi_onboard.c) against a fake uaputl and a fake uap0.
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Build and run on a PC (Linux). <net/bpf.h> and <net/if_dl.h> are QNX's: empty ones here, what is used of them below.
 *   mkdir -p /tmp/qnx/net && touch /tmp/qnx/net/bpf.h /tmp/qnx/net/if_dl.h
 *   gcc -std=gnu99 -Wall -Wextra -Isrc/wifi -I/tmp/qnx src/wifi/test_onboard_host.c -o test_onboard && ./test_onboard
 *
 * - "there" only when the module answers: a driver that ends every command in EIO (slog: mv8688uap_arm_command_func()
 *   /1705: END(EIO)) is not, though uaputl and uap0 exist;
 * - no access point when its name or WPA2 could not be set (it would come up with the module's earlier security);
 * - every uaputl in a process group of its own: a stop of ours never cuts it short.
 */
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* QNX's, as far as wifi_onboard.c uses them */
struct inheritance {
    unsigned long flags;
    pid_t pgroup;
    sigset_t sigmask, sigdefault;
};
#define SPAWN_SETGROUP 4
#define SPAWN_NEWPGROUP 0
#define SPAWN_SETSIGDEF 1
#define SPAWN_SETSIGMASK 2
struct sockaddr_dl {
    unsigned char sdl_len, sdl_family;
    unsigned short sdl_index;
    unsigned char sdl_type, sdl_nlen, sdl_alen, sdl_slen;
    char sdl_data[12];
};
#define AF_LINK 18
#define LLADDR(s) ((s)->sdl_data + (s)->sdl_nlen)
struct bpf_hdr {
    struct timeval bh_tstamp;
    unsigned bh_caplen, bh_datalen;
    unsigned short bh_hdrlen;
};
struct bpf_stat {
    unsigned bs_recv, bs_drop;
};
enum { BIOCSBLEN = 1, BIOCSETIF, BIOCGBLEN, BIOCGDLT, BIOCIMMEDIATE, BIOCSRTIMEOUT, BIOCSHDRCMPLT, BIOCSSEESENT,
       BIOCGSTATS, DLT_EN10MB };

static pid_t fake_spawn(const char* path, int n, const int map[], const struct inheritance* inh, char* const argv[],
                        char* const env[]);
static pid_t fake_waitpid(pid_t pid, int* status, int options);
static int fake_access(const char* path, int mode);
static int fake_getifaddrs(struct ifaddrs** all);
static void fake_freeifaddrs(struct ifaddrs* all);
#define spawn fake_spawn
#define waitpid fake_waitpid
#define access fake_access
#define getifaddrs fake_getifaddrs
#define freeifaddrs fake_freeifaddrs
#include "wifi_onboard.c"
#undef spawn
#undef waitpid
#undef access
#undef getifaddrs
#undef freeifaddrs

/* the fake module */
static const char* g_fails;   /* this uaputl command fails: it prints "ERR:..." and ends with g_fail_status */
static int g_fail_status;     /* (a uaputl may end with 0 all the same) */
static int g_status;          /* how the last command ended */
static char g_ran[1024];      /* the commands run: "uaputl bss_stop;uaputl sys_cfg_ssid;..." */
static const unsigned char GOOD[6] = {0x02, 0x11, 0x22, 0x33, 0x44, 0x55};   /* made up, locally administered */
static unsigned char g_uap0[6];
static struct sockaddr_dl g_dl;
static struct ifaddrs g_if;
static int g_in_group;        /* a program was started in our process group */
static int g_failed, g_checks;

void say(const char* fmt, ...)
{
    (void)fmt;
}

static pid_t fake_spawn(const char* path, int n, const int map[], const struct inheritance* inh, char* const argv[],
                        char* const env[])
{
    const char* text = "";
    const size_t at = strlen(g_ran);
    (void)path;
    (void)n;
    (void)env;
    g_in_group |= !(inh->flags & SPAWN_SETGROUP) || inh->pgroup != SPAWN_NEWPGROUP;
    if (argv[1] && strstr(argv[1], "mac_address"))
        snprintf(g_ran + at, sizeof(g_ran) - at, "%s %s %s;", argv[0], argv[1], argv[2] ? argv[2] : "");
    else
        snprintf(g_ran + at, sizeof(g_ran) - at, "%s %s;", argv[0], argv[1] ? argv[1] : "");
    g_status = 0;
    if (g_fails && argv[1] && !strcmp(argv[1], g_fails)) {
        text = "ERR:Command sending failed!\n";
        g_status = g_fail_status;
    } else if (argv[1] && !strcmp(argv[1], "sys_cfg_channel") && !argv[2])
        text = "Mode    = Manual\nChannel = 6\n";
    return write(map[1], text, strlen(text)) == (ssize_t)strlen(text) ? 4242 : -1;
}

static pid_t fake_waitpid(pid_t pid, int* status, int options)
{
    (void)options;
    *status = g_status << 8;   /* ended with it */
    return pid;
}

static int fake_access(const char* path, int mode)
{
    (void)mode;
    return strncmp(path, "/opt/conn/bin/", 14) ? -1 : 0;   /* BMW's uaputl and ifconfig */
}

static int fake_getifaddrs(struct ifaddrs** all)
{
    memset(&g_if, 0, sizeof(g_if));
    memset(&g_dl, 0, sizeof(g_dl));
    g_if.ifa_name = (char*)ONBOARD_IF;
    g_if.ifa_addr = (struct sockaddr*)&g_dl;
    g_dl.sdl_family = AF_LINK;
    g_dl.sdl_alen = 6;
    memcpy(g_dl.sdl_data, g_uap0, 6);
    *all = &g_if;
    return 0;
}

static void fake_freeifaddrs(struct ifaddrs* all)
{
    (void)all;
}

static void check(const char* what, int ok)
{
    ++g_checks;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        g_failed = 1;
}

static void module(const char* fails, int status, const unsigned char mac[6])
{
    g_ran[0] = 0;
    g_fails = fails;
    g_fail_status = status;
    memcpy(g_uap0, mac, 6);
}

static void test_present(void)
{
    module(0, 0, GOOD);
    check("there: the module answers", onboard_present() == 1);
    check("there: asked of the module, read only (uaputl sys_cfg_channel)", !strcmp(g_ran, "uaputl sys_cfg_channel;"));
    module("sys_cfg_channel", 1, GOOD);
    check("not there: uaputl fails (the driver's EIO)", onboard_present() == 0);
    module("sys_cfg_channel", 0, GOOD);
    check("not there: uaputl prints an error and ends with 0", onboard_present() == 0);
}

static void test_security(void)
{
    static const char* const SECURITY[] = {"sys_cfg_ssid", "sys_cfg_protocol", "sys_cfg_pwk_cipher", "sys_cfg_gwk_cipher",
                                           "sys_cfg_wpa_passphrase"};
    struct wifi_conf conf;
    unsigned char mac[6];
    unsigned channel, i;
    char what[100];
    memset(&conf, 0, sizeof(conf));
    snprintf(conf.ssid, sizeof(conf.ssid), "test");
    snprintf(conf.passphrase, sizeof(conf.passphrase), "test-passphrase");
    for (i = 0; i < sizeof(SECURITY) / sizeof(SECURITY[0]); ++i) {
        module(SECURITY[i], 1, GOOD);
        snprintf(what, sizeof(what), "no access point: %s failed", SECURITY[i]);
        check(what, onboard_start(&conf, mac, &channel) && !strstr(g_ran, "uaputl bss_start;"));
    }
    module("sys_cfg_rates_ext", 1, GOOD);
    onboard_start(&conf, mac, &channel);
    check("the access point all the same: only the rates failed", strstr(g_ran, "uaputl bss_start;") != 0);
    module(0, 0, GOOD);
    onboard_start(&conf, mac, &channel);   /* then no /dev/bpf here */
    check("the access point: all set", strstr(g_ran, "uaputl bss_start;") != 0);
    {
        const char *up = strstr(g_ran, "ifconfig uap0;"), *own = strstr(g_ran, "mac_address ");
        check("the module's address: set after ifconfig, before the start, never asked for", up && own && up < own &&
              own < strstr(g_ran, "uaputl bss_start;") && !strstr(own + 1, "mac_address") &&
              !strncmp(own, "mac_address aa:bb:cc:dd:ee:ff;", 30));   /* no bdaddr.txt here */
    }
    module("sys_cfg_ap_mac_address", 1, GOOD);
    onboard_start(&conf, mac, &channel);
    check("the access point all the same: only the address refused", strstr(g_ran, "uaputl bss_start;") != 0);
}

int main(void)
{
    test_present();
    test_security();
    check("every program in a process group of its own", !g_in_group);
    printf("%d checks: %s\n", g_checks, g_failed ? "FAILED" : "all passed");
    return g_failed;
}
