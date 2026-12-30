/* nbt_btlink host test: the phones' Bluetooth side of wireless Android Auto and CarPlay (aa_bt.c).
 * SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
 *
 *   gcc -std=gnu99 -Wall -Wextra src/android_auto/test_aa_bt_host.c -lpthread -o test_aa_bt
 *   ./test_aa_bt      (exit 0 = every check passed)
 *
 * The two frames the phone gets over RFCOMM, byte for byte. Then the stop: /dev/scp_pss is a socket pair whose other
 * end plays WICOME, one message per read as on the car. aa_bt_stop() must return in time (native_service kills the
 * program 5 s after its SIGTERM, nbt_native_service.c end()) and the UUID's deregister must have gone out. Stopped once
 * registered, and once while the register's answer is still awaited.
 * And whose phone gets the service: only one ticked for wireless (aa_bt_allowed; its tick files in /tmp/nbt-tests).
 * Then whole runs (addresses made up): a ticked Android phone asks while nbt_carplay waits, and while no program does;
 * the ticked and connected iPhone, and only that phone, is asked for its iAP, in the address form of the device list;
 * the service renewed while a phone is waited for, also after a failed join, never during a link or a session;
 * the same without a usable list; a car with BTAS_IAP coded (the UUID is there already): never asked. How WICOME writes
 * a device list is assumed here, not seen.
 * And no connect for a UUID that WICOME's port table does not have (the car's scp crashes on that one): each goes out
 * right after its service was taken out and registered anew, also when that table lost it while the name stayed, and
 * not at all when the register is refused.
 */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define AA_BT_TICK_DIR "/tmp/nbt-tests/aa-bt"
#define NBT_BT_WAIT "/tmp/nbt-tests/aa-bt-wait"
#define AA_BT_PHONE_FILE "/tmp/nbt-tests/aa-bt-phone"
#define AA_BT_ACTIVE_FILE "/tmp/nbt-tests/aa-bt-active"
#define IAP_DEV_PATH "/tmp/nbt-tests/aa-bt-IAP1"
#define AA_BT_RENEW_MS 1000
static int fake_open(const char* path, int flags, ...);
static ssize_t late_write(int fd, const void* data, size_t n);
#define open fake_open
#define write late_write
#include "aa_bt.c"
#undef open
#undef write

static volatile int g_late;                    /* WICOME's answer is read before the thread that asked runs on */
static ssize_t late_write(int fd, const void* data, size_t n)
{
    const ssize_t w = write(fd, data, n);
    if (g_late)
        usleep(20000);
    return w;
}

static int g_quiet_register;                   /* the UUID register gets no answer */
static volatile int g_got_register, g_got_dereg;
static pthread_t g_wicome;

static int g_iap_opens, g_link_stays;          /* the iPhone's link opens (handle 8); it never answers a disconnect */
static volatile int g_closed, g_early;         /* handle 8 closed; a deregister came before that */
static volatile int g_out, g_renewals, g_iap_out;   /* AAW is out; out and in again; NBTIAP taken out while running */
static int g_coded, g_bad_list;                /* BTAS_IAP coded; a device list that cannot be read */
static int g_2012;                             /* NBT_C12341I: a register with an empty uuidReg is refused */
static volatile int g_own_uuid;                /* registers of the iPhone's service with the car's own UUID */
static volatile int g_asks_first;              /* a phone asks before the iPhone's service is registered */
static volatile int g_no_aaw;                  /* so many registers of AAW are refused */
static volatile int g_mute;                    /* WICOME takes what is sent and answers nothing */
static volatile int g_wicome_fd = -1, g_phone_fd = -1, g_lists, g_iap_asked, g_aa_accepted, g_aa_let_go;
static char g_iap_call_text[256], g_aa_call_text[256];
/* WICOME's two tables, [0] the iPhone's service, [1] Android Auto's: the names (a register of one that is there:
 * ERROR_DEFAULT) and the ports' UUIDs (a connect for one that is not there crashes the car's scp: counted) */
static volatile int g_name[2], g_tab[2], g_fresh[2], g_crashes, g_stale, g_busy;
static const char LIST[] = "BSS_GAP_DeviceListGet error=BSS_GAP_ERROR_NONE name_list={'A phone, mine','Other','Third'} "
    "address_list={'02:1A:2B:3C:4D:5E','02:1A:2B:3C:4D:5F','02:1A:2B:3C:4D:60'} class_of_device_list={1,2,3} "
    "connection_list={BSS_GAP_CONNECTION_IN_RANGE,BSS_GAP_CONNECTION_SERVICE_CONNECTED,"
    "BSS_GAP_CONNECTION_SERVICE_CONNECTED} ;";

static void* wicome(void* arg)
{
    const int fd = (int)(long)arg;
    char m[1024], a[1024];
    ssize_t r;
    g_wicome_fd = fd;
    while ((r = read(fd, m, sizeof(m) - 1)) > 0) {
        const char* what = NULL;
        const char* c;
        m[r] = '\0';
        a[0] = '\0';
        if (g_mute)
            continue;
        c = strstr(m, AA_BT_CLIENT ":");
        if (strstr(m, "CTRL REGS"))
            strcpy(a, "CTRL CNFG " AA_BT_CLIENT " ;");
        else if (strstr(m, "BSS_GAP_RegisterEvents"))
            what = "BSS_GAP_RegisterEvents BSS_GAP_ERROR_NONE ;";
        else if (strstr(m, "BSS_GAP_SppUuidRegister")) {
            const int k = strstr(m, "'AAW'") != NULL;
            g_got_register = 1;
            if (!k && g_asks_first) {
                static const char ask[] = "EVNT BSSService BSS_GAP_SERVICE_REQUEST name='x' address='02:1A:2B:3C:4D:5F' service='AAW' ;";
                g_asks_first = 0;
                if (write(fd, ask, sizeof(ask) - 1) < 0)
                    break;
            }
            g_own_uuid += strstr(m, "uuidReg='00000000-deca-fade-deca-deafdecacaff' uuidCon='" IAP_UUID "'") != NULL;
            if (k && g_out) {
                g_out = 0;
                ++g_renewals;
            }
            if (g_quiet_register)
                what = NULL;
            else if (g_2012 && strstr(m, "uuidReg=''"))
                what = "BSS_GAP_SppUuidRegister error=BSS_GAP_ERROR_INVALID_PARAM ;";
            else if (k && g_no_aaw && g_no_aaw--)
                what = "BSS_GAP_SppUuidRegister error=BSS_GAP_ERROR_DEFAULT ;";
            else if (g_busy)
                what = "BSS_GAP_SppUuidRegister error=BSS_GAP_ERROR_BUSY ;";
            else if ((g_coded && !k) || g_name[k])
                what = "BSS_GAP_SppUuidRegister error=BSS_GAP_ERROR_DEFAULT ;";
            else {
                g_name[k] = g_tab[k] = g_fresh[k] = 1;
                what = "BSS_GAP_SppUuidRegister error=BSS_GAP_ERROR_NONE ;";
            }
        } else if (strstr(m, "BSS_GAP_SupportedServicesGet"))
            what = "BSS_GAP_SupportedServicesGet BSS_GAP_ERROR_NONE ;";
        else if (strstr(m, "BSS_GAP_SppUuidDeregister")) {
            const int k = strstr(m, "'AAW'") != NULL;
            g_name[k] = g_tab[k] = g_fresh[k] = 0;
            if (g_stop) {
                g_got_dereg = 1;
                if (g_iap_opens && !g_closed)
                    g_early = 1;
                what = "BSS_GAP_SppUuidDeregister error=BSS_GAP_ERROR_NONE ;";
            } else {
                if (strstr(m, "'AAW'"))
                    g_out = 1;
                else
                    ++g_iap_out;
                what = "BSS_GAP_SppUuidDeregister error=BSS_GAP_ERROR_NONE ;";
            }
        } else if (strstr(m, "BSS_GAP_DeviceListGet")) {
            ++g_lists;
            what = g_bad_list ? "BSS_GAP_DeviceListGet error=BSS_GAP_ERROR_NONE devices=3 ;" : LIST;
        } else if (strstr(m, "BSS_USPP_Connect") && strstr(m, "'IAP1'")) {
            snprintf(g_iap_call_text, sizeof(g_iap_call_text), "%.250s", m);
            g_crashes += !g_tab[0];
            g_stale += !g_fresh[0];
            g_fresh[0] = 0;
            ++g_iap_asked;
            what = g_iap_opens ? "BSS_USPP_Connect error=BSS_USPP_OK handle=8 ;"
                               : "BSS_USPP_Connect error=BSS_USPP_ERROR_DEFAULT ;";
        } else if (strstr(m, "BSS_USPP_Connect")) {
            snprintf(g_aa_call_text, sizeof(g_aa_call_text), "%.250s", m);
            g_crashes += !g_tab[1];
            ++g_aa_accepted;
            what = "BSS_USPP_Connect error=BSS_USPP_OK handle=7 ;";
        } else if (strstr(m, "BSS_USPP_Disconnect handle=7")) {
            ++g_aa_let_go;
            what = "BSS_USPP_Disconnect result=BSS_USPP_OK ;";
        } else if (strstr(m, "BSS_USPP_Disconnect handle=8") && !g_link_stays) {
            usleep(300000);   /* the port goes first, then the answer */
            g_closed = 1;
            what = "BSS_USPP_Disconnect result=BSS_USPP_OK ;";
        }
        if (what && c)
            snprintf(a, sizeof(a), "RESP %.*s %s", (int)strcspn(c, " "), c, what);
        if (a[0] && write(fd, a, strlen(a)) < 0)
            break;
    }
    g_wicome_fd = -1;
    close(fd);
    return NULL;
}

static int fake_open(const char* path, int flags, ...)
{
    int sv[2];
    (void)flags;
    if (!strcmp(path, AA_BT_DEV_PATH) && !socketpair(AF_UNIX, SOCK_STREAM, 0, sv)) {
        g_phone_fd = sv[1];
        return sv[0];
    }
    if (strcmp(path, AA_BT_SCP_PATH) || socketpair(AF_UNIX, SOCK_SEQPACKET, 0, sv) ||
        pthread_create(&g_wicome, NULL, wicome, (void*)(long)sv[1])) {
        errno = ENOENT;
        return -1;
    }
    return sv[0];
}

static void on_alarm(int s)
{
    static const char m[] = "FAIL still waits for WICOME\n";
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
    struct timespec a, b;
    long ms;
    int ok;
    g_quiet_register = quiet_register;
    g_got_register = g_got_dereg = 0;
    alarm(5);
    aa_bt_start(5277);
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

static void touch(const char* path)
{
    FILE* f = fopen(path, "w");
    if (f)
        fclose(f);
}

/* ticks (20 ms apart here) until *v reaches n, ms at most */
static int until(volatile int* v, int n, int ms)
{
    for (; ms > 0 && *v < n; ms -= 20) {
        aa_bt_tick();
        usleep(20000);
    }
    return *v >= n;
}

static int check(int ok, const char* what)
{
    printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    return ok;
}

static void begin(const struct wl_up* up, int coded, int bad_list)
{
    g_coded = coded;
    g_bad_list = bad_list;
    g_quiet_register = g_busy = 0;
    g_name[0] = g_name[1] = g_tab[0] = g_tab[1] = g_fresh[0] = g_fresh[1] = 0;
    g_out = g_renewals = g_iap_out = 0;
    g_lists = g_iap_asked = g_aa_accepted = g_aa_let_go = 0;
    g_phone_fd = -1;
    g_list_bad = 0;
    memset(g_asks, 0, sizeof(g_asks));
    unlink(NBT_BT_WAIT);
    unlink(AA_BT_PHONE_FILE);
    touch(AA_BT_ACTIVE_FILE);
    alarm(60);
    aa_bt_update(up);
    aa_bt_start(5277);
    while (!g_ready)
        usleep(1000);
}

/* started as at the car's start: no phone may be asked or answered yet */
static void begin_passive(const struct wl_up* up)
{
    unlink(AA_BT_ACTIVE_FILE);
    g_coded = 0;
    g_bad_list = 0;
    g_quiet_register = g_busy = 0;
    g_name[0] = g_name[1] = g_tab[0] = g_tab[1] = g_fresh[0] = g_fresh[1] = 0;
    g_out = g_renewals = g_iap_out = 0;
    g_lists = g_iap_asked = g_aa_accepted = g_aa_let_go = 0;
    g_phone_fd = -1;
    g_list_bad = 0;
    memset(g_asks, 0, sizeof(g_asks));
    alarm(60);
    aa_bt_update(up);
    aa_bt_start(5277);
    while (!g_ready) {
        aa_bt_tick();
        usleep(20000);
    }
}

static void finish(void)
{
    aa_bt_stop();
    pthread_join(g_wicome, NULL);
    alarm(0);
}

static void phone_asks(const char* address)
{
    char m[200];
    snprintf(m, sizeof(m), "EVNT BSSService BSS_GAP_SERVICE_REQUEST name='x' address='%s' service='AAW' ;", address);
    if (write(g_wicome_fd, m, strlen(m)) < 0)
        puts("FAIL write");
    usleep(100000);
}

static int runs(const struct wl_up* up)
{
    unsigned char b[300];
    int ok = 1;
    ssize_t n;
    /* tick files: 02:1a:2b:3c:4d:5e (not connected) and ...:5f (connected); ...:60 is connected, not ticked */
    touch(AA_BT_TICK_DIR "/021a2b3c4d5e.on");
    touch(AA_BT_TICK_DIR "/021a2b3c4d5f.on");

    begin(0, 0, 0);
    touch(NBT_BT_WAIT);
    phone_asks("02:1A:2B:3C:4D:60");
    ok &= check(!g_aa_accepted, "a phone that is not ticked gets no answer");
    phone_asks("02:1A:2B:3C:4D:5F");
    ok &= check(until(&g_aa_accepted, 1, 1000) && g_aa_accepted == 1 && strstr(g_aa_call_text, "address='02:1A:2B:3C:4D:5F'") &&
                !access(AA_BT_PHONE_FILE, F_OK), "Android: accepted while nbt_carplay waits, native_service told");
    {
        char text[64] = "";
        FILE* pf = fopen(AA_BT_PHONE_FILE, "r");
        if (pf) {
            if (!fread(text, 1, sizeof(text) - 1, pf))
                text[0] = '\0';
            fclose(pf);
        }
        ok &= check(!strcmp(text, "1\n021a2b3c4d5f\n"), "Android: native_service told whose phone, as its tick's file has it");
    }
    unlink(NBT_BT_WAIT);   /* native_service ended nbt_carplay */
    aa_bt_update(up);      /* the access point comes only now */
    n = g_phone_fd >= 0 ? read(g_phone_fd, b, sizeof(b)) : -1;
    ok &= check(n == 22 && b[3] == 1, "Android: told where to go once the access point is up");
    ok &= check(write(g_phone_fd, "\0\0\0\2", 4) == 4 && (n = read(g_phone_fd, b, sizeof(b))) > 4 && b[3] == 3,
                "Android: the network's data");
    ok &= check(write(g_phone_fd, "\0\2\0\6\x08\0", 6) == 6 && until(&g_aa_let_go, 1, 2000),
                "Android: the Bluetooth link let go after its status");
    unlink(AA_BT_PHONE_FILE);   /* the session */
    phone_asks("02:1A:2B:3C:4D:5F");
    until(&g_aa_accepted, 2, 300);
    ok &= check(g_aa_accepted == 1, "Android: not accepted during a session");
    touch(NBT_BT_WAIT);
    ok &= check(until(&g_aa_accepted, 2, 1000) && !g_iap_asked, "Android: accepted once it is over");
    finish();

    /* a failed join: the link goes, the service is renewed though native_service still gives the phone its time */
    begin(up, 0, 0);
    until(&g_renewals, 1, 1500);
    ok &= check(!g_renewals, "renewal: none while no program waits");
    touch(NBT_BT_WAIT);
    ok &= check(until(&g_renewals, 2, 6000), "renewal: while a phone is waited for");
    phone_asks("02:1A:2B:3C:4D:5F");
    until(&g_aa_accepted, 1, 1000);
    unlink(NBT_BT_WAIT);
    n = g_renewals;
    until(&g_renewals, 99, 2500);
    ok &= check(g_aa_accepted == 1 && g_renewals == n, "renewal: none while the phone's link is open");
    ok &= check(write(g_phone_fd, "\0\13\0\6\x08\xf5\xff\xff\xff\xff\xff\xff\xff\xff\x01", 15) == 15 &&
                until(&g_aa_let_go, 1, 2000) && until(&g_renewals, n + 1, 3000), "renewal: after a failed join (-11)");
    phone_asks("02:1A:2B:3C:4D:5F");
    ok &= check(until(&g_aa_accepted, 2, 1500), "Android: its second try accepted");
    finish();
    unlink(AA_BT_PHONE_FILE);

    begin(up, 0, 0);
    until(&g_lists, 1, 300);
    ok &= check(!g_lists, "iPhone: nothing asked while nbt_carplay does not wait");
    touch(NBT_BT_WAIT);
    ok &= check(until(&g_iap_asked, 1, 8000) && strstr(g_iap_call_text, "address='02:1A:2B:3C:4D:5F'") &&
                strstr(g_iap_call_text, IAP_UUID), "iPhone: the ticked and connected phone asked for its iAP");
    touch(IAP_DEV_PATH);
    n = g_iap_asked;
    until(&g_iap_asked, 99, 4000);
    ok &= check(g_iap_asked == n, "iPhone: not asked while its channel is there");
    unlink(IAP_DEV_PATH);
    finish();

    begin(up, 0, 1);
    touch(NBT_BT_WAIT);
    ok &= check(until(&g_iap_asked, 1, 15000) && strstr(g_iap_call_text, "address='02:1A:2B:3C:4D:5"),
                "iPhone: a list that cannot be read: the ticked phones asked");
    finish();

    /* the same calls from the main thread, each answered before its write() returns there */
    begin(up, 0, 1);
    g_late = 1;
    touch(NBT_BT_WAIT);
    ok &= check(until(&g_renewals, 2, 6000), "renewal: an answer that is faster than the call");
    ok &= check(until(&g_iap_asked, 1, 9000), "iPhone: the same");
    g_late = 0;
    finish();

    /* the phone unticked during CarPlay: the services go only after its link; a link that stays: not at all */
    for (n = 0; n < 2; ++n) {
        long long t;
        g_iap_opens = 1;
        g_link_stays = n;
        g_closed = g_early = g_got_dereg = 0;
        begin(up, 0, 0);
        touch(NBT_BT_WAIT);
        until(&g_iap_asked, 1, 8000);
        until(&g_iap_handle, 8, 1000);
        ok &= check(g_iap_handle == 8, "iPhone: its link is open");
        t = now_ms();
        finish();
        t = now_ms() - t;
        ok &= n ? check(!g_got_dereg && t < 4500, "stop: a link that does not close: the services stay, in time")
                : check(g_closed && g_got_dereg && !g_early && t < 2000, "stop: the link closed, then the services");
    }
    g_link_stays = 0;

    /* BugTan's car 2026-12-25: the iPhone unticked while nbt_carplay has its channel, another phone still ticked */
    g_closed = 0;
    begin(up, 0, 0);
    touch(NBT_BT_WAIT);
    until(&g_iap_asked, 1, 8000);
    touch(IAP_DEV_PATH);
    unlink(NBT_BT_WAIT);
    until(&g_closed, 1, 1000);
    ok &= check(g_iap_handle == 8 && !g_closed, "iPhone: its link stays while it is ticked");
    unlink(AA_BT_TICK_DIR "/021a2b3c4d5f.on");
    ok &= check(until(&g_closed, 1, 2000), "iPhone: unticked: its link is closed");
    unlink(IAP_DEV_PATH);
    n = g_iap_asked;
    touch(NBT_BT_WAIT);
    until(&g_iap_asked, 99, 5000);
    ok &= check(g_iap_asked == n, "iPhone: not asked again");
    touch(AA_BT_TICK_DIR "/021a2b3c4d5f.on");
    ok &= check(until(&g_iap_asked, n + 1, 8000), "iPhone: asked once it is ticked again");
    finish();
    g_iap_opens = 0;

    /* the port table lost iAP's UUID while its name stayed: a register alone says "there already".
     * AAW connects directly on incoming SERVICE_REQUEST (deregistering AAW while a request is pending fails on real WICOME). */
    begin(up, 0, 0);
    g_tab[0] = 0;
    touch(NBT_BT_WAIT);
    ok &= check(until(&g_iap_asked, 1, 8000) && g_tab[0], "iPhone: asked with its service registered anew");
    phone_asks("02:1A:2B:3C:4D:5F");
    ok &= check(until(&g_aa_accepted, 1, 3000) && g_tab[1], "Android: accepted directly on incoming SERVICE_REQUEST");
    finish();
    unlink(AA_BT_PHONE_FILE);

    begin(up, 0, 0);
    g_busy = 1;
    touch(NBT_BT_WAIT);
    until(&g_iap_asked, 1, 6000);
    ok &= check(g_lists && !g_iap_asked, "a register that is refused: no iAP connect");
    finish();
    unlink(AA_BT_PHONE_FILE);
    ok &= check(!g_crashes && !g_stale, "no connect for a UUID that is not there, iAP right after its register");

    begin(up, 1, 0);
    touch(NBT_BT_WAIT);
    until(&g_lists, 1, 1000);
    ok &= check(!g_lists && !g_iap_asked && g_iap_ours == 2, "BTAS_IAP coded: left to the car");
    finish();
    ok &= check(!g_own_uuid, "iPhone: the car's own UUID only where the empty field is refused");

    g_2012 = 1;
    begin(up, 0, 0);
    touch(NBT_BT_WAIT);
    ok &= check(until(&g_iap_asked, 1, 8000) && g_iap_ours == 1 && g_own_uuid >= 2 && !g_crashes && !g_stale,
                "NBT of 2012: registered with the car's own UUID, then the iPhone asked");
    finish();
    g_2012 = 0;
    unlink(NBT_BT_WAIT);
    unlink(AA_BT_PHONE_FILE);

    /* passive mode: AAW stays registered with zero renewals and zero iAP polling;
     * a request from a ticked phone is held while passive and accepted once active. */
    begin_passive(up);
    touch(NBT_BT_WAIT);
    until(&g_renewals, 1, 1500);
    ok &= check(g_tab[1] && !g_lists && !g_iap_asked && !g_renewals,
                "passive: AAW registered, no iAP polling and no deregister blink");
    ok &= check(!g_tab[0], "passive: the iPhone's service is not ours yet (a coded car registers it itself)");
    phone_asks("02:1A:2B:3C:4D:5F");
    until(&g_aa_accepted, 1, 300);
    ok &= check(!g_aa_accepted, "passive: incoming AAW request held, not accepted");
    touch(AA_BT_ACTIVE_FILE);
    ok &= check(until(&g_aa_accepted, 1, 1000), "passive -> active: held AAW request accepted");
    finish();
    unlink(AA_BT_PHONE_FILE);

    /* the car's own software registers the iPhone's service after us (BTAS_IAP coded): it stays the car's */
    begin_passive(up);
    g_coded = 1;
    touch(NBT_BT_WAIT);
    touch(AA_BT_ACTIVE_FILE);
    until(&g_iap_asked, 1, 6000);
    ok &= check(g_iap_ours == 2 && !g_iap_asked && g_tab[1], "BTAS_IAP coded, we were first: left to the car");
    finish();

    /* the cable and back: the iPhone asked like after a fresh start, whatever failed before */
    begin_passive(up);
    ask_of("02:1A:2B:3C:4D:5F")->fails = 5;
    ask_of("02:1A:2B:3C:4D:5F")->next = now_ms() + 60000;
    ask_of("02:1A:2B:3C:4D:5F")->seen = 1;
    touch(NBT_BT_WAIT);
    touch(AA_BT_ACTIVE_FILE);
    ok &= check(until(&g_iap_asked, 1, 8000) && g_iap_ours == 1 && !g_crashes,
                "passive -> active: the iPhone's service registered, the iPhone asked without the old wait");
    finish();

    /* Android let down while passive (the wired session): the service made anew once active, access point or not */
    begin_passive(0);
    phone_asks("02:1A:2B:3C:4D:5F");
    g_request_at -= 13000;
    aa_bt_tick();
    touch(AA_BT_ACTIVE_FILE);
    ok &= check(!g_request[0] && until(&g_renewals, 1, 1000), "passive -> active: a phone let down gets the service anew at once");
    finish();

    /* nor does one have to have asked: on the cable a connected phone may not */
    begin_passive(0);
    touch(AA_BT_ACTIVE_FILE);
    ok &= check(until(&g_renewals, 1, 1000), "passive -> active: a phone that did not ask gets the service anew at once");
    finish();

    /* asked 8 s before the change, the program waits 8 s after it: still held */
    begin_passive(up);
    phone_asks("02:1A:2B:3C:4D:5F");
    g_request_at -= 8000;
    touch(AA_BT_ACTIVE_FILE);
    aa_bt_tick();
    g_request_at -= 8000;
    aa_bt_tick();
    touch(NBT_BT_WAIT);
    ok &= check(until(&g_aa_accepted, 1, 1000), "passive -> active: a held request has its 12 s from then on");
    finish();
    unlink(AA_BT_PHONE_FILE);

    /* a phone asks while bt_thread waits for the answer to the iPhone's service */
    begin_passive(up);
    g_asks_first = 1;
    touch(NBT_BT_WAIT);
    touch(AA_BT_ACTIVE_FILE);
    ok &= check(until(&g_aa_accepted, 1, 1500) && g_iap_ours == 1, "passive -> active: a request during the iPhone's registration is not lost");
    finish();
    unlink(AA_BT_PHONE_FILE);

    /* the same, and nbt_carplay comes later: AAW is not taken out under the held request */
    begin_passive(up);
    unlink(NBT_BT_WAIT);
    g_asks_first = 1;
    touch(AA_BT_ACTIVE_FILE);
    until(&g_renewals, 1, 1500);
    ok &= check(!g_renewals && !g_out && g_request[0], "passive -> active: no renewal under a request that waits");
    touch(NBT_BT_WAIT);
    ok &= check(until(&g_aa_accepted, 1, 1000), "... and it is accepted once the program waits");
    finish();
    unlink(AA_BT_PHONE_FILE);

    /* a phone asks at the start, then AAW is refused twice: a connect for it would crash scp */
    g_asks_first = 1;
    g_no_aaw = 2;
    begin(up, 0, 0);
    touch(NBT_BT_WAIT);
    until(&g_aa_accepted, 1, 1000);
    ok &= check(!g_no_aaw && !g_asks_first && !g_crashes, "asked at the start, AAW not registered: no connect for it");
    finish();
    unlink(AA_BT_PHONE_FILE);

    /* /dev/scp_pss is there before the stack answers */
    g_mute = 1;
    unlink(AA_BT_ACTIVE_FILE);
    g_name[0] = g_name[1] = g_tab[0] = g_tab[1] = 0;
    alarm(60);
    aa_bt_start(5277);
    until(&g_ready, 1, 2000);
    g_mute = 0;
    ok &= check(until(&g_ready, 1, 15000) && g_tab[1], "a stack that answers nothing at first: registered once it does");
    finish();

    unlink(NBT_BT_WAIT);
    unlink(AA_BT_PHONE_FILE);
    unlink(AA_BT_ACTIVE_FILE);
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
    {   /* whose phone: the tick of Settings > Connections > Wireless (addresses made up) */
        char shape[32];
        FILE* t;
        int tick;
        mkdir("/tmp/nbt-tests", 0755);
        mkdir(AA_BT_TICK_DIR, 0755);
        unlink(AA_BT_TICK_DIR "/021a2b3c4d5f.on");
        t = fopen(AA_BT_TICK_DIR "/021a2b3c4d5e.on", "w");
        if (t)
            fclose(t);
        tick = aa_bt_allowed("02:1A:2B:3C:4D:5E", shape, sizeof(shape)) == 1 && !strcmp(shape, "hh:hh:hh:hh:hh:hh") &&
               aa_bt_allowed("021a2b3c4d5e", 0, 0) == 1 && aa_bt_allowed("0x021A2B3C4D5E", 0, 0) == 1 &&
               aa_bt_allowed("02-1A-2B-3C-4D-5E", 0, 0) == 1 && aa_bt_allowed("02:1A:2B:3C:4D:5F", 0, 0) == 0 &&
               aa_bt_allowed("a phone", shape, sizeof(shape)) == -1 && !strcmp(shape, "h?phonh") &&
               aa_bt_allowed("", 0, 0) == -1;
        if (!tick)
            puts("FAIL the tick for wireless (aa_bt_allowed)");
        ok &= tick;
    }
    {
        char l[4][64];
        ok &= check(gcf_list("X a={'p, q','r'} b={ C D } ;", "a", l, 4) == 2 && !strcmp(l[0], "p, q") &&
                    gcf_list("X a={'p'} b={ C D } ;", "b", l, 4) == 2 && !strcmp(l[1], "D") &&
                    gcf_list("X a={} ;", "a", l, 4) == 0 && gcf_list("X a=1 ;", "a", l, 4) == -1, "lists");
    }
    mkdir(AA_BT_TICK_DIR, 0755);
    ok &= runs(&up);
    puts(ok ? "ALL PASSED" : "FAILED");
    return !ok;
}
