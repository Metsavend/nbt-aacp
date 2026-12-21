/* oneplus_native host test: wireless Android Auto's Bluetooth trigger (aa_bt.c).
 * SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
 *
 *   gcc -std=gnu99 -Wall -Wextra src/android_auto/test_aa_bt_host.c -lpthread -o test_aa_bt
 *   ./test_aa_bt      (exit 0 = every check passed)
 *
 * The two frames the phone gets over RFCOMM, byte for byte. Then the stop: /dev/scp_pss is a socket pair whose other
 * end plays WICOME, one message per read as on the car. It answers the start-up calls and aa_bt_stop()'s wake-up call
 * (BSS_GAP_SupportedServicesGet) but nothing after it: a WICOME that stays quiet. aa_bt_stop() must still return
 * (native_service kills the program 5 s after its SIGTERM, nbt_native_service.c end()) and the UUID's deregister must
 * have gone out. Stopped once registered, and once while the register's answer is still awaited.
 */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

static int fake_open(const char* path, int flags, ...);
#define open fake_open
#include "aa_bt.c"
#undef open

/* aa_video_capture.cpp's protobuf reader: only the RFCOMM worker reads with it, and no phone connects here */
int pb_field(const unsigned char* p, size_t len, unsigned num, unsigned long long* v, const unsigned char** d,
             size_t* n)
{
    (void)p, (void)len, (void)num, (void)v, (void)d, (void)n;
    return -1;
}

static int g_quiet_register;                   /* the UUID register gets no answer */
static volatile int g_got_register, g_got_dereg;
static pthread_t g_wicome;

static void* wicome(void* arg)
{
    const int fd = (int)(long)arg;
    char m[512];
    ssize_t r;
    while ((r = read(fd, m, sizeof(m) - 1)) > 0) {
        const char* answer = NULL;
        m[r] = '\0';
        if (strstr(m, "CTRL REGS"))
            answer = "CTRL CNFG " AA_BT_CLIENT " ;";
        else if (strstr(m, "BSS_GAP_RegisterEvents"))
            answer = "RESP " AA_BT_CLIENT ":1 BSS_GAP_RegisterEvents BSS_GAP_ERROR_NONE ;";
        else if (strstr(m, "BSS_GAP_SppUuidRegister")) {
            g_got_register = 1;
            answer = g_quiet_register ? NULL : "RESP " AA_BT_CLIENT ":2 BSS_GAP_SppUuidRegister BSS_GAP_ERROR_NONE ;";
        } else if (strstr(m, "BSS_GAP_SupportedServicesGet"))
            answer = "RESP " AA_BT_CLIENT ":0 BSS_GAP_SupportedServicesGet BSS_GAP_ERROR_NONE ;";
        else if (strstr(m, "BSS_GAP_SppUuidDeregister"))
            g_got_dereg = 1;   /* never answered */
        if (answer && write(fd, answer, strlen(answer)) < 0)
            break;
    }
    close(fd);
    return NULL;
}

static int fake_open(const char* path, int flags, ...)
{
    int sv[2];
    (void)flags;
    if (strcmp(path, AA_BT_SCP_PATH) || socketpair(AF_UNIX, SOCK_SEQPACKET, 0, sv) ||
        pthread_create(&g_wicome, NULL, wicome, (void*)(long)sv[1])) {
        errno = ENOENT;
        return -1;
    }
    return sv[0];
}

static void on_alarm(int s)
{
    static const char m[] = "FAIL aa_bt_stop() still waits for WICOME after 5 s\n";
    (void)s;
    if (write(1, m, sizeof(m) - 1) < 0)
        _exit(2);
    _exit(1);
}

static int same(const char* what, const unsigned char* got, size_t n, const char* want, size_t wn)
{
    const int ok = n == wn && !memcmp(got, want, wn);
    printf("%s %s: %u bytes\n", ok ? "PASS" : "FAIL", what, (unsigned)n);
    return ok;
}

static int stop(int quiet_register)
{
    struct wl_up up;
    struct timespec a, b;
    long ms;
    int ok;
    memset(&up, 0, sizeof(up));
    g_quiet_register = quiet_register;
    g_got_register = g_got_dereg = 0;
    alarm(5);
    aa_bt_start(&up, 5277);
    while (!g_got_register)
        usleep(1000);
    usleep(100000);   /* bt_thread blocks in read() */
    clock_gettime(CLOCK_MONOTONIC, &a);
    aa_bt_stop();
    clock_gettime(CLOCK_MONOTONIC, &b);
    alarm(0);
    pthread_join(g_wicome, NULL);
    ms = (b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000;
    ok = ms < 1000 && g_got_dereg;
    printf("%s stop %s: aa_bt_stop() took %ld ms, deregister %s\n", ok ? "PASS" : "FAIL",
           quiet_register ? "while registering" : "once registered", ms, g_got_dereg ? "sent" : "missing");
    return ok;
}

int main(void)
{
    static const unsigned char ip[4] = {192, 168, 105, 1};
    static const char start[] = "\x00\x12\x00\x01\x0a\x0d" "192.168.105.1" "\x10\x9d\x29";   /* port 5277 */
    static const char info[] = "\x00\x29\x00\x03\x0a\x06" "NBT-AA" "\x12\x08" "pass1234" "\x1a\x11"
                               "02:1A:2B:3C:4D:5E" "\x20\x08\x28\x00";   /* WPA2_PERSONAL, STATIC */
    struct wl_up up = {36, {0x02, 0x1a, 0x2b, 0x3c, 0x4d, 0x5e}, 2, "NBT-AA", "pass1234", {192, 168, 105, 1}, {0}};
    unsigned char f[300];
    int ok = 1;
    setvbuf(stdout, NULL, _IOLBF, 0);
    signal(SIGALRM, on_alarm);
    ok &= same("WifiStartRequest", f, encode_start_request(f, sizeof(f), ip, 5277), start, sizeof(start) - 1);
    ok &= same("WifiInfoResponse", f, encode_info_response(f, sizeof(f), &up), info, sizeof(info) - 1);
    ok &= stop(0);
    ok &= stop(1);
    puts(ok ? "ALL PASSED" : "FAILED");
    return !ok;
}
