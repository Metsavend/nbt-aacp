/* native_service: the supervisor of Android Auto on the NBT (installed as NbtAndroidAutoRT/native_service).
 *
 * Started by boot.sh in /fs/ram3/nbt-aa-native (RAM). It owns only its own child processes and RAM files; the stock
 * io-nme media service and the HMI are never signalled.
 *
 * What it does, in a loop for as long as it runs:
 *   1. find exactly one phone on USB that is ticked in Settings > Connections > USB (find_phone, nbt_devices.h)
 *   2. switch it to Android Open Accessory mode   (oneplus_native --switch-aa <bus> <device>)
 *   3. start the video chain for one session:
 *        fifo_http      serves annexb.fifo (H.264 from the phone) on http://127.0.0.1:18765
 *        decode_runner  plays that URL with the stock Cinemo player into the stock video window
 *        nbt_hwvideo    asks VideoApp (MOST) to show that window in front of iDrive
 *   4. run the Android Auto session                (oneplus_native --capture-video <bus> <device>)
 *   5. when the session ends, stop the chain and start over.
 * nbt_knob (iDrive controller) and accessory_window (keeps the stock USB stack away from the phone) run for the whole
 * service life.
 *
 * Behaviour switches are files in the runtime directory (written by boot.sh / the HMI plugin):
 *   hw.mode     hardware video path (the normal mode today)
 *   center800   phone canvas 800x480 1:1 in the middle of the display      split800  same, at the left edge
 *   anamorph    phone canvas 800x480 stretched 1.6x horizontally ("wide")  res720    1280x720 canvas, cropped
 *   gate.mode   only touch the phone after the HMI page was opened
 *   decoder.mode  with nbt_decoder present (boot.sh: always, unless decoder.off in the package): it decodes and shows
 *               the picture instead of fifo_http + decode_runner + nbt_hwvideo; decoder.60fps = ask the phone for 60 fps
 *               (boot.sh: unless decoder.30fps)
 *   peer.pin    pin the phone's TLS certificate instead of checking the chain
 *   shadow.path, wal.args   old experimental modes (see experiments/), not used by the installed package
 *
 * Status for the HMI: status.txt (private) and /fs/ram3/nbt-aa-state (world readable), see report().
 * Exit status: 2 = wrong arguments, not root, runtime directory missing or service already running; otherwise 0.
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <stdarg.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <utime.h>
#include <dirent.h>
#include <strings.h>
#include "nbt_devices.h"

#define RUNTIME_DIR "/fs/ram3/nbt-aa-native"
#define CARPLAY_HOLD RUNTIME_DIR "/carplay.go"   /* nbt_carplay --hold: iDrive is up */
#define HMI_STATE_FILE "/fs/ram3/nbt-aa-state"
#define HMI_STEP_FILE "/fs/ram3/nbt-aa-step"
#define NBT_CP_BT_WAIT "/fs/ram3/nbt-cp-bt-wait"   /* BT_WAIT_FLAG (cp.h): there while nbt_carplay waits for a phone */
#define NBT_CP_SESSION "/fs/ram3/nbt-cp-session"   /* SESSION_FLAG (cp.h): there once the iPhone's session has opened */
#define HMI_REQUEST_FILE "/fs/ram3/nbt-aa-request"
#define NBT_MIRROR_ACTIVE "/fs/ram3/nbt-mirror-active"
#define NBT_MIRROR_READY "/fs/ram3/nbt-mirror-ready"
#define DISPLAY_SIZE_PKG "/var/opt/hmi/data/rw/NbtAndroidAutoRT/display-size"
#define DISPLAY_TRIAL_FILE "/fs/ram3/nbt-display-trial"
#define DISPLAY_PREV_FILE "/fs/ram3/nbt-display-prev"
#define DISPLAY_RELOAD "/fs/ram3/nbt-display-reload"
#define CINEMO_LIBRARY_PATH "/opt/mm/lib/cinemo:/opt/mm/lib:/lib:/usr/lib"
#define SYSTEM_LIBRARY_PATH "/opt/sys/lib:/lib:/usr/lib"
#define DECODER_LIBRARY_PATH "/proc/boot:/lib:/usr/lib:/opt/sys/lib"

static volatile sig_atomic_t stopping;

static void stopped(int signal_number)
{
    (void)signal_number;
    stopping = 1;
}

static long long ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static int mirror_active(void)
{
    struct stat st;
    return stat(NBT_MIRROR_ACTIVE, &st) == 0 && time(0) - st.st_mtime <= 5;
}

/* a native.log line with the uptime in front: the clock of nbt_carplay's and the AA capture's logs */
static void logt(const char* format, ...)
{
    const long long t = ms();
    va_list a;
    printf("[native] %lld.%03lld ", t / 1000, t % 1000);
    va_start(a, format);
    vprintf(format, a);
    va_end(a);
}

/* ---- child processes ------------------------------------------------------------------------------------------- */

typedef struct {
    pid_t pid; /* 0 = not running */
    int status;
    int adopted; /* not our child: nbt_decoder kept from the previous service run (keep_decoder) */
} Child;

/* 1 while the child runs; reaps it (pid = 0) once it has ended */
static int alive(Child* c)
{
    int s;
    pid_t r;
    if (!c->pid)
        return 0;
    if (c->adopted) {
        if (kill(c->pid, 0) == 0)
            return 1;
        c->pid = 0;
        c->adopted = 0;
        return 0;
    }
    r = waitpid(c->pid, &s, WNOHANG);
    if (r == c->pid) {
        c->pid = 0;
        c->status = s;
        return 0;
    }
    return r == 0;
}

/* stop a child and its whole process group: SIGTERM, up to grace ms, then SIGKILL */
static void end_within(Child* c, int grace)
{
    long long until;
    if (!alive(c))
        return;
    kill(-c->pid, SIGTERM);
    until = ms() + grace;
    while (alive(c) && ms() < until)
        usleep(20000);
    if (alive(c)) {
        kill(-c->pid, SIGKILL);
        while (!c->adopted && waitpid(c->pid, &c->status, 0) < 0 && errno == EINTR) {
        }
        c->pid = 0;
        c->adopted = 0;
    }
}

static void end(Child* c)
{
    end_within(c, 5000);
}

/* ---- the programs' logs ------------------------------------------------------------------------------------------
 * Each log starts with one line saying what wrote it (user 2026-12-07: "so we know what we are debugging"): the log's
 * name, the date, the package version and slot (NBT_AA_VERSION / NBT_AA_SLOT, from boot.sh) and the command line.
 * Persistent logging (Advanced > Logging, user 2026-12-07, off by default; boot.sh sets NBT_AA_LOG_DIR to the package's
 * logs folder when it is on): the session programs' logs go there instead of RAM, written as they happen, so they
 * survive a crash or a sudden restart of the head unit (car 2026-12-07: a graphics driver crash, and the session's logs
 * were gone with the RAM). */
static const char* g_log_dir;   /* NBT_AA_LOG_DIR, or 0: every log in RAM (the runtime directory) */
#define LOG_SESSIONS 20         /* then the names start over (carplay-0.log), so a phone that connects over and over fills nothing */

/* The logs in dir whose names begin with prefix take more than limit together: the biggest loses its middle. /fs/ram3 is
 * 35 MB, shared with iDrive (simex31, PR 205); a drive writes about 1 MB an hour (car 2026-12). In place, so it works on a
 * full disk; the writer goes on at the new end (O_APPEND). */
static void log_limit(const char* dir, const char* prefix, off_t limit)
{
    char b[16384], path[256], big[256];
    off_t total = 0, size = 0, from, to = sizeof(b);   /* its first 16 KB stay: what wrote it, how it started */
    struct stat st;
    struct dirent* e;
    DIR* d = opendir(dir);
    int fd, n;
    while (d && (e = readdir(d))) {
        if (!strstr(e->d_name, ".log") || strncmp(e->d_name, prefix, strlen(prefix)))
            continue;
        snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
        if (stat(path, &st))
            continue;
        if (st.st_size >= size) {
            size = st.st_size;
            strcpy(big, path);
        }
        total += st.st_size;
    }
    if (d)
        closedir(d);
    if (total <= limit || (fd = open(big, O_RDWR)) < 0)
        return;
    from = size - (size / 2 < limit / 4 ? size / 2 : limit / 4);
    n = sprintf(b, "\n=== %ld KB cut out here\n", (long)(from - to) / 1024);
    do {
        to += pwrite(fd, b, (size_t)n, to);
        n = (int)pread(fd, b, sizeof(b), from);
        from += n;
    } while (n > 0);
    if (ftruncate(fd, to)) {
    }
    close(fd);
}

/* where log goes (RAM, or the persistent folder for a session log) and the line it starts with */
static const char* log_place(char* const args[], const char* log, char* path, size_t size, char* head, size_t hsize)
{
    /* a session's: carplay-1.log, and the phones' Bluetooth: a crash of BMW's scp restarts the head unit */
    const int kept = g_log_dir && (strchr(log, '-') || !strcmp(log, "btlink.log"));
    const char* version = getenv("NBT_AA_VERSION");
    const char* slot = getenv("NBT_AA_SLOT");
    time_t now = time(0);
    char date[32] = "";
    size_t n;
    int i;
    snprintf(path, size, "%s%s%s", kept ? g_log_dir : "", kept ? "/" : "", log);
    strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", gmtime(&now));
    n = (size_t)snprintf(head, hsize, "=== %s %s UTC, version %s (%s)%s:", log, date, version ? version : "unknown",
                         slot ? slot : "no slot", kept ? ", persistent" : "");
    for (i = 0; args[i] && n < hsize; ++i)
        n += (size_t)snprintf(head + n, hsize - n, " %s", args[i]);
    if (n < hsize)
        snprintf(head + n, hsize - n, "\n");
    else
        head[hsize - 2] = '\n';
    return path;
}

/* start args[0] in its own process group, stdin from input (or /dev/null), stdout+stderr to log (or /dev/null);
 * the log begins with log_place's line */
static Child spawn(char* const args[], const char* input, const char* log)
{
    Child c = {0, 0, 0};
    char path[200], head[400];
    if (log)
        log = log_place(args, log, path, sizeof(path), head, sizeof(head));
    c.pid = fork();
    if (!c.pid) {
        int fd;
        if (setpgid(0, 0))
            _exit(125);
        signal(SIGINT, SIG_DFL);
        signal(SIGTERM, SIG_DFL);
        fd = open(input ? input : "/dev/null", O_RDONLY);
        if (fd < 0)
            _exit(126);
        dup2(fd, 0);
        if (fd > 2)
            close(fd);
        /* nbt_btlink's goes on in the same file: how the last one ended decides if the next can register (348) */
        fd = open(log ? log : "/dev/null", O_WRONLY | O_CREAT | O_APPEND | (log && strstr(log, "btlink.log") ? 0 : O_TRUNC), 0600);
        if (fd < 0)
            _exit(126);
        if (log && write(fd, head, strlen(head)) < 0) {
        }
        dup2(fd, 1);
        dup2(fd, 2);
        if (fd > 2)
            close(fd);
        execv(args[0], args);
        _exit(127);
    }
    if (c.pid < 0)
        c.pid = 0;
    else
        setpgid(c.pid, c.pid);
    return c;
}

/* ---- status for the HMI page ------------------------------------------------------------------------------------ */

/* The private status.txt plus a world-readable copy /fs/ram3/nbt-aa-state ("state=..", "phone=0|1") for the HMI plugin
 * (aa_entry_plugin). Rewritten at least every 2 s while the service runs, so a stale file means "service down".
 * States: waiting_for_phone, usb_not_enabled, several_devices, waiting_for_hmi, connecting, unsupported_device, replug_required,
 *         starting_decoder, running, draining, stopped. */
static int g_phone_present;
static int g_unticked_usb;
static int g_phone_kind; /* the found phone: 0 none / several, 1 Android, 2 iPhone (or the CarPlay bridge board) */
static int g_reboot; /* reboot.required: the picture comes back only after a reboot (decoder_ready) */
static long long g_last_report;
static char g_last_state[32];

static void report(const char* state, unsigned session)
{
    static char last[128];
    char text[128];
    struct statvfs ram;
    FILE* f;
    if (statvfs(".", &ram) || ram.f_bavail < ram.f_blocks / 2) {   /* first: on a full disk the state could not be written */
        log_limit(".", "", 6 << 20);
        log_limit("..", "nbt-", 2 << 20);   /* /fs/ram3: nbt-cluster.log, nbt-aa-plugin.log */
    }
    if (g_log_dir)
        log_limit(g_log_dir, "", 10 << 20);
    f = fopen("status.tmp", "w");
    if (f) {
        fprintf(f, "pid=%d\nstate=%s\nsession=%u\nphone=%d\nreboot=%d\n", (int)getpid(), state, session,
                g_phone_present, g_reboot);
        fclose(f);
        rename("status.tmp", "status.txt");
    }
    snprintf(text, sizeof(text), "state=%s\nphone=%d\nsession=%u\nreboot=%d\nkind=%s\n", state, g_phone_present, session,
             g_reboot, g_phone_kind == 2 ? "carplay" : g_phone_kind == 1 ? "android" : "none");
    /* the same again: only its time, so /fs/ram3 stays unchanged (nbt_knob reads the directory again at each change) */
    if ((strcmp(text, last) || utime(HMI_STATE_FILE, 0)) && (f = fopen(HMI_STATE_FILE ".tmp", "w")) != 0) {
        fputs(text, f);
        if (fclose(f) == 0) {   /* else the disk is full: the next report tries again */
            chmod(HMI_STATE_FILE ".tmp", 0644);
            rename(HMI_STATE_FILE ".tmp", HMI_STATE_FILE);
            strcpy(last, text);
        }
    }
    snprintf(g_last_state, sizeof(g_last_state), "%s", state);
    g_last_report = ms();
    /* the session's stage (step below) belongs to a session: gone when there is none */
    if (strcmp(state, "connecting") && strcmp(state, "starting_decoder") && strcmp(state, "running"))
        unlink(HMI_STEP_FILE);
}

/* The session's stage for the HMI page (2026-12-07): one line in /fs/ram3/nbt-aa-step, replaced at each stage; the
 * session programs (nbt_carplay, oneplus_native) go on writing it, "ready" once the first picture arrived (the page then
 * shows "Device connected"). Removed when native_service's state leaves the session (report). */
static void step(const char* what)
{
    FILE* f = fopen(HMI_STEP_FILE ".tmp", "w");
    logt("step: %s\n", what);
    if (!f)
        return;
    fprintf(f, "%s\n", what);
    fclose(f);
    chmod(HMI_STEP_FILE ".tmp", 0644);
    rename(HMI_STEP_FILE ".tmp", HMI_STEP_FILE);
}

static void keep_reported(unsigned session)
{
    if (ms() - g_last_report >= 2000)
        report(g_last_state, session);
}

/* nbt_carplay over Wi-Fi waits for the iPhone, for minutes or for ever: a session only once the iPhone's has opened
 * (car 2026-12-25: each wait took the audio source and MEDIA from the car) */
static void keep_wireless(unsigned session)
{
    const char* state = access(NBT_CP_SESSION, F_OK) ? "connecting" : "running";
    if (strcmp(state, g_last_state))
        report(state, session);
    keep_reported(session);
}

/* ---- phone detection --------------------------------------------------------------------------------------------- */

/* Generic phone detection (any Android phone, no list): every USB device except
 *   - the head unit's own devices: PEIKER telematics 2239:f004 (vendor 0x2239) is always on bus 0 address 1
 *   - Apple (0x05ac, no Android Auto), hubs (class 0x09), communication/HID/audio/mass-storage/video device classes
 *   - devices that already answered the AOA probe with "not supported" (ignored until they are unplugged)
 * is a candidate. Accessory mode is 18d1:2d00, or 18d1:2d01 with USB debugging on. Exactly one candidate is required.
 * Since 2026-12-21 (owner, Settings > Connections > USB, nbt_devices.h) a phone is a candidate only when it is ticked
 * there (usb/<id>.on, <id> from its USB serial string); every other one is learned (usb/<id>: its name and kind, so
 * the menu can list it) and left to the car, as if it were not plugged in. The bridge board needs no tick. */
#define USB_VENDOR_PEIKER 0x2239
#define USB_VENDOR_APPLE 0x05ac
#define USB_VENDOR_GOOGLE 0x18d1
#define AOA_PRODUCT_ACCESSORY 0x2d00
#define AOA_PRODUCT_ACCESSORY_ADB 0x2d01
#define PHONE_NONE 0
#define PHONE_NORMAL 1    /* a candidate phone in its normal USB mode: has to be switched to accessory mode */
#define PHONE_ACCESSORY 2 /* already in Android Open Accessory mode: ready for the session */
#define PHONE_CARPLAY 3   /* an iPhone, CarPlay mode on: nbt_carplay takes it */
#define PHONE_BRIDGE 4    /* the wireless CarPlay bridge board (docs/WIRELESS-BRIDGE.md): nbt_carplay --wireless */
#define USB_VENDOR_LINUX 0x1d6b /* the board's USB gadget 1d6b:0104 */
#define BRIDGE_PRODUCT 0x0104
/* Local wireless mode (2026-12-14, docs/WIRELESS-LOCAL-WIFI.md): a USB Wi-Fi stick, TP-Link 2357:011e / 2357:011f /
 * 2357:0120 (RTL8821AU) or 2357:012d / 2357:012e (RTL8812BU), nbt_wifi's WUSB_IDS (test_usb_sticks_host.c: the same list).
 * Never a phone candidate (no AOA switch tried on it); with nbt_wifi in the runtime directory it makes the access
 * point for wireless CarPlay when no phone and no board are plugged in. Precedence: an iPhone or Android phone on USB,
 * then the bridge board, then the stick. */
#define USB_VENDOR_TPLINK 0x2357
#define WIFI_STICK_PRODUCT 0x011e  /* Archer T2U Nano */
#define WIFI_STICK_PRODUCT2 0x012d /* Archer T3U */
#define WIFI_STICK_T3U_NANO 0x012e
#define WIFI_STICK_T2U_V3 0x011f
#define WIFI_STICK_T2U_PLUS 0x0120
#define USB_VENDOR_MERCUSYS 0x2c4e
#define WIFI_STICK_PRODUCT3 0x010a /* Mercusys MA30N (RTL8812BU) */
#define USB_VENDOR_REALTEK 0x0bda
#define WIFI_STICK_REALTEK 0xb812 /* no-name sticks (RTL8812BU) */
static int g_stick_present; /* find_phone saw the stick */
/* when find_phone first saw it, 0 = not there, -1 = already told to an nbt_wifi (wifi_spawn) */
static long long g_stick_since;
/* No phone of the car's is ticked for wireless (Settings > Connections > Wireless, bt/<addr>.on; owner 2026-12-21, in
 * place of wifi.off and wifi-onboard.on): no stick, no own module, at once (the bridge board is not meant) */
static int wireless_off(void) { return !nbt_bt_any(NBT_BT_DIR); }
/* The car was switched off: neither ignition nor radio (CDS driving.keyPosition, the plugin's file) for 4 s. START pressed
 * twice is off for 0.5 to 3.6 s in the logs. Only once the key was on: unlocking the car connects the phone before START.
 * Asleep it says 3 for all three: still off. BMW drops the phone's Bluetooth at the switch-off and mutes our source;
 * wireless went on till the head unit slept (discussion 453). */
#define KEY_FILE "/fs/ram3/nbt-aa-keyposition"
#define KEY_OFF_MS 4000
static int car_off(void)
{
    static int was_on;
    static long long since;   /* 0 = not off */
    char t[128] = "";
    FILE* f = fopen(KEY_FILE, "r");
    if (f) {
        if (!fgets(t, sizeof(t), f))
            t[0] = 0;
        fclose(f);
    }
    if (strstr(t, "\"running\":1") || strstr(t, "\"accessory\":1")) {
        was_on = 1;
        since = 0;
    } else if (was_on && !since && strstr(t, "\"accessory\":0"))
        since = ms();
    return since && ms() - since >= KEY_OFF_MS;
}
/* The head unit's own Wi-Fi module (2026-12-17, nbt_wifi --onboard): the access point when nothing usable is plugged in, i.e.
 * no phone of ours, no board, no stick (it needs the car's Wi-Fi antenna: with it a phone saw -43 dBm, without it -80 to
 * -87 at the head unit on one car and no phone ever joined on another; a phone ticked for wireless is the driver's say) */
/* seconds without anything usable on USB at the start before it is used (0 to 60; without the file 0) */
#define WIFI_ONBOARD_WAIT "/var/opt/hmi/data/rw/NbtAndroidAutoRT/wifi-onboard.wait"
static int g_onboard;       /* it is the local wireless mode's access point now (else the stick) */
static int g_local_wifi;    /* nbt_wifi and nbt_iapgate are there and CarPlay mode is on */

/* CarPlay mode (2026-11-23, docs/CARPLAY.md): with nbt_carplay in the runtime directory, decoder mode and no
 * carplay.off, an Apple device is a candidate too; otherwise Apple devices are left alone as before */
static int g_carplay;

typedef struct {
    int bus, addr;
    unsigned v, p; /* USB vendor and product id */
} UsbDev;

static UsbDev g_ignored[8];
static int g_ignored_n;

static int ignored(const UsbDev* u)
{
    int i;
    for (i = 0; i < g_ignored_n; ++i)
        if (g_ignored[i].bus == u->bus && g_ignored[i].addr == u->addr && g_ignored[i].v == u->v &&
            g_ignored[i].p == u->p)
            return 1;
    return 0;
}

static void ignore_dev(int bus, int addr, unsigned v, unsigned p)
{
    if (g_ignored_n < 8) {
        UsbDev u = {bus, addr, v, p};
        g_ignored[g_ignored_n++] = u;
    }
}

static unsigned found_v, found_p; /* vendor/product of the last normal-mode candidate (for NBT_PHONE_ID) */
static unsigned found_aoa;        /* product id of the last accessory-mode device (0x2d00 or 0x2d01) */
static char found_id[NBT_USB_ID_MAX + 1];   /* the <id> of the last candidate (nbt_devices.h; "" for the board) */

/* ---- per-device use (nbt_devices.h) ---- */
static char g_switched_id[NBT_USB_ID_MAX + 1];   /* the ticked phone found last in its normal mode: an accessory-mode
                                                    device is that phone */
static struct {
    int bus, addr;
    char id[NBT_USB_ID_MAX + 1];
} g_scan[16];           /* the phone-like devices of the last find_phone, ticked or not */
static int g_scan_n;
static char g_car_iphone[4][NBT_USB_ID_MAX + 1];   /* ... its iPhones that are not ticked: the car has them */
static int g_car_iphone_n;

/* the text in the brackets of the usb tool's "Product : 0x12a8 (iPhone)" */
static void usb_product(const char* line, char* out, size_t size)
{
    const char* a = strchr(line, '(');
    const char* b = a ? strrchr(a, ')') : 0;
    out[0] = 0;
    if (b && b > a + 1)
        snprintf(out, size, "%.*s", (int)(b - a - 1), a + 1);
}

/* usb/<id> for a device seen now (the menu lists these). Looked at when the device appears, when its kind is known
 * better (an Android phone in accessory mode) and when its file is gone (forgotten in the menu while plugged in). A
 * name it has stays (the car's own, below); "android" is not taken back. */
static void usb_learn(const char* id, const char* product, const char* kind)
{
    static struct {
        char id[NBT_USB_ID_MAX + 1], kind[16];
    } seen[16];
    static int seen_n;
    char name[NBT_NAME_MAX + 1], old_kind[16], path[256];
    int i, r;
    snprintf(path, sizeof(path), NBT_USB_DIR "/%s", id);
    for (i = 0; i < seen_n; ++i)
        if (!strcmp(seen[i].id, id))
            break;
    if (i < seen_n && !strcmp(seen[i].kind, kind) && access(path, F_OK) == 0)
        return;
    if (i == seen_n && seen_n < 16)
        ++seen_n;
    if (i < 16) {
        snprintf(seen[i].id, sizeof(seen[i].id), "%s", id);
        snprintf(seen[i].kind, sizeof(seen[i].kind), "%s", kind);
    }
    if (nbt_usb_read(NBT_USB_DIR, id, name, old_kind) == 0) {
        if (!kind[0])
            kind = old_kind;
        if (name[0])
            product = name;
    }
    r = nbt_usb_write(NBT_USB_DIR, id, product, kind);
    if (r)
        printf("[native] USB device ..%s (%s): %s\n", strlen(id) > 4 ? id + strlen(id) - 4 : id,
               kind[0] ? kind : "kind not known", r > 0 ? "learned for Settings > Connections > USB" : "could not be written");
}

/* an iPhone the car has (not ticked): the name the car's iPod handler learned, from its info.xml (car 2026-12-21:
 * /fs/ipod0/.FS_info./info.xml, <name>, and <serno> = the USB serial string), into usb/<id>. Every 3 s. */
static void car_iphone_names(void)
{
    static long long next;
    int k, i;
    if (!g_car_iphone_n || ms() < next)
        return;
    next = ms() + 3000;
    for (k = 0; k < 2; ++k) {
        char path[64], xml[8192], name[256], serno[128], id[NBT_USB_ID_MAX + 1];
        FILE* f;
        size_t n;
        snprintf(path, sizeof(path), "/fs/ipod%d/.FS_info./info.xml", k);
        f = fopen(path, "r");
        if (!f)
            continue;
        n = fread(xml, 1, sizeof(xml) - 1, f);
        fclose(f);
        xml[n] = 0;
        if (nbt_xml_text(xml, "name", name, sizeof(name)) || nbt_xml_text(xml, "serno", serno, sizeof(serno)) || !name[0])
            continue;
        nbt_usb_id(serno, 0, 0, id);
        for (i = 0; i < g_car_iphone_n; ++i)
            if (!strcasecmp(g_car_iphone[i], id) && nbt_usb_write(NBT_USB_DIR, g_car_iphone[i], name, "iphone") > 0)
                printf("[native] USB device ..%s: its name from the car's %s\n",
                       strlen(id) > 4 ? id + strlen(id) - 4 : id, path);
    }
}

/* the devices asked about themselves, once per plug-in */
#define USB_TOOL "LD_LIBRARY_PATH=/lib:/usr/lib:/opt/sys/lib usb"
static int log_has(const char* path, const char* token);
static struct probed {
    int bus, addr, android; /* android: -1 = not asked */
    unsigned v, p;
    char serial[80];
} g_probed[16];             /* as many as find_phone lists; it forgets the unplugged ones */
static int g_probed_n;

/* The device's entry, new ones with their serial number: the tool prints it with -vvv only (QNX's manual; with -v there
 * was none in any car, so all iPhones were one entry: discussion 497). None ("" or "N/A"): asked three times */
static struct probed* usb_probed(const UsbDev* u)
{
    char line[256];
    struct probed* d;
    size_t n;
    int i;
    FILE* f;
    for (d = g_probed; d < g_probed + g_probed_n; ++d)
        if (d->bus == u->bus && d->addr == u->addr && d->v == u->v && d->p == u->p)
            return d;
    memset(d, 0, sizeof(*d));
    d->bus = u->bus;
    d->addr = u->addr;
    d->v = u->v;
    d->p = u->p;
    d->android = -1;
    ++g_probed_n;
    for (i = 0; i < 3 && strlen(d->serial) <= 3; ++i) {
        if (i)
            usleep(100000);
        snprintf(line, sizeof(line), USB_TOOL " -vvv -b %d -d %d", u->bus, u->addr);
        f = popen(line, "r");
        while (f && fgets(line, sizeof(line), f))
            sscanf(line, "Serial Number : %79[^\r\n]", d->serial);
        if (f)
            pclose(f);
    }
    n = strlen(d->serial);
    printf("[native] USB device %04x:%04x (bus %d device %d): serial number ..%s\n", u->v, u->p, u->bus, u->addr,
           d->serial + (n > 4 ? n - 4 : 0));
    return d;
}

/* Is an unknown device (not Apple, not in accessory mode, not learned as an Android phone) an Android phone? Asked
 * once per plug-in with the Android Open Accessory protocol's version request alone (oneplus_native --query: no
 * switch; until 2026-12-21 every such device got the switch itself). Only a phone is learned, so the menu lists no
 * USB sticks; anything else is left alone until it is unplugged. */
static int usb_is_android(const UsbDev* u, struct probed* d)
{
    char bus_text[16], device_text[16], id[16];
    char* args[] = {"./oneplus_native", "--query", bus_text, device_text, 0};
    const long long limit = ms() + 8000;
    Child c;
    if (d->android >= 0)
        return d->android;
    snprintf(bus_text, sizeof(bus_text), "%d", u->bus);
    snprintf(device_text, sizeof(device_text), "%d", u->addr);
    snprintf(id, sizeof(id), "%04x:%04x", u->v, u->p);
    setenv("NBT_PHONE_ID", id, 1);
    unsetenv("NBT_RESET_AOA");
    c = spawn(args, 0, "query.log");
    while (!stopping && alive(&c) && ms() < limit)
        usleep(50000);
    end(&c);
    d->android = log_has("query.log", "AOA_PROTOCOL_OK");
    printf("[native] USB device %04x:%04x (bus %d device %d): %s\n", u->v, u->p, u->bus, u->addr,
           d->android ? "an Android phone" : "no Android phone, left alone");
    return d->android;
}

/* bus and address of the device with this <id> in the last find_phone: 1 = there */
static int scan_find(const char* id, int* bus, int* device)
{
    int i;
    for (i = 0; i < g_scan_n; ++i)
        if (!strcmp(g_scan[i].id, id)) {
            *bus = g_scan[i].bus;
            *device = g_scan[i].addr;
            return 1;
        }
    return 0;
}

/* Parses the output of the QNX "usb" tool. Returns PHONE_NORMAL / PHONE_ACCESSORY with *bus / *device set when exactly
 * one candidate is present, else PHONE_NONE. Also updates g_phone_present (any candidate seen). */
static int find_phone(int* bus, int* device)
{
    FILE* f;
    char line[256];
    int b = -1, result = 0, matches = 0, n = 0, i, j;
    UsbDev dev[16];
    unsigned cls[16];
    int have_cls[16];
    char product[16][80];
    f = popen(USB_TOOL " -v", "r");
    if (!f)
        return 0;
    while (fgets(line, sizeof(line), f)) {
        int d;
        unsigned x;
        if (sscanf(line, "USB %d", &b) == 1)
            continue;
        if (sscanf(line, "Device Address : %d", &d) == 1) {
            if (n < 16 && b >= 0 && d > 0) {
                dev[n].bus = b;
                dev[n].addr = d;
                dev[n].v = dev[n].p = 0;
                cls[n] = 0;
                have_cls[n] = 0;
                product[n][0] = 0;
                ++n;
            }
            continue;
        }
        if (!n)
            continue;
        if (sscanf(line, "Vendor : 0x%x", &x) == 1)
            dev[n - 1].v = x;
        else if (sscanf(line, "Product : 0x%x", &x) == 1) {
            dev[n - 1].p = x;
            usb_product(line, product[n - 1], sizeof(product[n - 1]));
        } else if (!have_cls[n - 1] && sscanf(line, "Class : 0x%x", &x) == 1) {
            cls[n - 1] = x; /* the first Class line is the device class */
            have_cls[n - 1] = 1;
        }
    }
    pclose(f);

    /* forget ignored devices that are gone */
    for (i = 0; i < g_ignored_n;) {
        int seen = 0;
        for (j = 0; j < n; ++j)
            if (dev[j].bus == g_ignored[i].bus && dev[j].addr == g_ignored[i].addr && dev[j].v == g_ignored[i].v &&
                dev[j].p == g_ignored[i].p)
                seen = 1;
        if (seen)
            ++i;
        else
            g_ignored[i] = g_ignored[--g_ignored_n];
    }
    for (i = 0; i < g_probed_n;) {   /* ... and the ones asked about themselves */
        int seen = 0;
        for (j = 0; j < n; ++j)
            if (dev[j].bus == g_probed[i].bus && dev[j].addr == g_probed[i].addr && dev[j].v == g_probed[i].v &&
                dev[j].p == g_probed[i].p)
                seen = 1;
        if (seen)
            ++i;
        else
            g_probed[i] = g_probed[--g_probed_n];
    }

    g_phone_present = 0;
    g_unticked_usb = 0;
    g_stick_present = 0;
    g_scan_n = 0;
    g_car_iphone_n = 0;
    for (i = 0; i < n; ++i) {
        UsbDev* u = &dev[i];
        int type = PHONE_NONE;
        unsigned c = cls[i];
        char id[NBT_USB_ID_MAX + 1] = "";
        if ((u->v == USB_VENDOR_TPLINK && (u->p == WIFI_STICK_PRODUCT || u->p == WIFI_STICK_PRODUCT2 ||
                                         u->p == WIFI_STICK_T3U_NANO || u->p == WIFI_STICK_T2U_V3 ||
                                         u->p == WIFI_STICK_T2U_PLUS)) ||
            (u->v == USB_VENDOR_MERCUSYS && u->p == WIFI_STICK_PRODUCT3) ||
            (u->v == USB_VENDOR_REALTEK && u->p == WIFI_STICK_REALTEK)) {
            g_stick_present = 1;
            continue;
        }
        if (!u->v || !u->p || u->v == USB_VENDOR_PEIKER || (u->v == USB_VENDOR_APPLE && !g_carplay))
            continue;
        /* audio, communication, HID, mass storage, hub, video (not the bridge board, whatever its class) */
        if ((c == 0x01 || c == 0x02 || c == 0x03 || c == 0x08 || c == 0x09 || c == 0x0e) &&
            !(u->v == USB_VENDOR_LINUX && u->p == BRIDGE_PRODUCT))
            continue;
        if (u->v == USB_VENDOR_LINUX && u->p == BRIDGE_PRODUCT) {
            if (!g_carplay)
                continue;
            type = PHONE_BRIDGE;
        } else {
            const int accessory =
                u->v == USB_VENDOR_GOOGLE && (u->p == AOA_PRODUCT_ACCESSORY || u->p == AOA_PRODUCT_ACCESSORY_ADB);
            const char* kind = u->v == USB_VENDOR_APPLE ? "iphone" : accessory ? "android" : "";
            struct probed* d = 0;
            int ticked;
            if (accessory && g_switched_id[0])   /* the phone we switched */
                snprintf(id, sizeof(id), "%s", g_switched_id);
            else {
                d = usb_probed(u);
                nbt_usb_id(d->serial, u->v, u->p, id);
                nbt_usb_adopt(NBT_USB_DIR, u->v, u->p, id);
            }
            ticked = nbt_usb_on(NBT_USB_DIR, id);
            if (!kind[0] && !ticked) {   /* neither an iPhone nor in accessory mode, and not ours: a phone at all? */
                char name[NBT_NAME_MAX + 1], known[16];
                if ((nbt_usb_read(NBT_USB_DIR, id, name, known) != 0 || strcmp(known, "android")) && !usb_is_android(u, d))
                    continue;
                kind = "android";
            }
            usb_learn(id, product[i], kind);
            if (g_scan_n < 16) {
                g_scan[g_scan_n].bus = u->bus;
                g_scan[g_scan_n].addr = u->addr;
                snprintf(g_scan[g_scan_n].id, sizeof(g_scan[g_scan_n].id), "%s", id);
                ++g_scan_n;
            }
            if (!ticked) {   /* the car's: not a phone of ours, also for the wireless mode */
                ++g_unticked_usb;
                if (u->v == USB_VENDOR_APPLE && g_car_iphone_n < 4)
                    snprintf(g_car_iphone[g_car_iphone_n++], sizeof(g_car_iphone[0]), "%s", id);
                continue;
            }
            if (u->v == USB_VENDOR_APPLE) {
                if (!ignored(u))
                    type = PHONE_CARPLAY;
            } else if (accessory)
                type = PHONE_ACCESSORY;
            else if (!ignored(u))
                type = PHONE_NORMAL;
        }
        if (!type)
            continue;
        g_phone_present = 1;
        ++matches;
        *bus = u->bus;
        *device = u->addr;
        result = type;
        snprintf(found_id, sizeof(found_id), "%s", id);
        if (type == PHONE_NORMAL)
            snprintf(g_switched_id, sizeof(g_switched_id), "%s", id);
        if (type == PHONE_NORMAL || type == PHONE_CARPLAY || type == PHONE_BRIDGE) {
            found_v = u->v;
            found_p = u->p;
        } else
            found_aoa = u->p;
    }
    g_stick_since = !g_stick_present ? 0 : g_stick_since ? g_stick_since : ms();
    car_iphone_names();
    g_phone_kind = matches != 1                                            ? 0
                   : result == PHONE_CARPLAY || result == PHONE_BRIDGE ? 2
                                                                       : 1;
    return matches == 1 ? result : 0;
}

/* ---- small helpers ------------------------------------------------------------------------------------------------ */

/* 1 if the file contains token on one of its lines */
static int log_has(const char* path, const char* token)
{
    FILE* f = fopen(path, "r");
    char l[256];
    int hit = 0;
    if (!f)
        return 0;
    while (!hit && fgets(l, sizeof(l), f))
        hit = strstr(l, token) != 0;
    fclose(f);
    return hit;
}

/* nbt_carplay ended early (under 60 s), car 2026-12-17 (7 captures): the next run found the iPhone still in its CarPlay
 * configuration as the failed run left it; its multiplexor answered, lockdown did not ("tcp: port 62078 did not
 * answer" in all 4 second runs, with no transfer lost in the slog then), most likely the iPhone still had the failed
 * run's state. After three such runs in 50 s the iPhone was left alone until it was unplugged. Now each early end
 * resets the iPhone's USB port first (as for Android since 2026-11-12: the software version of pulling the cable; it
 * comes back with a fresh multiplexor, and the car tries high speed again) and waits longer each time: 2, 4, 8, 16,
 * 30 s. The 6th early end in a row still leaves it alone until it is unplugged, so a phone that never works does not
 * reset and start for ever (6 runs: about 3 minutes). A real unplug (gone > 10 s) gives all 6 tries again. A run
 * ended on purpose within 60 s counts as early too, as before; it now costs a USB reset. Not car-tested. */
#define CARPLAY_TRIES 6
static int carplay_retry_s(int failures)
{
    const int s = 2 << (failures > 1 ? failures - 1 : 0);
    return s > 30 ? 30 : s;
}

/* Unsigned decimal integer after option flag `opt` (e.g. "-b" or "-d") in `s`. */
static int opt_uint(const char* s, const char* opt, unsigned* v)
{
    const size_t n = strlen(opt);
    const char* p = s;
    while ((p = strstr(p, opt)) != 0) {
        if (p == s || p[-1] == ' ' || p[-1] == '\t') {
            const char* q = p + n;
            if (*q == ' ' || *q == '\t' || (*q >= '0' && *q <= '9')) {
                char* end = 0;
                unsigned long u;
                while (*q == ' ' || *q == '\t')
                    ++q;
                if (*q >= '0' && *q <= '9') {
                    u = strtoul(q, &end, 10);
                    if (end != q && (*end == '\0' || *end == ' ' || *end == '\t' || *end == '\r' || *end == '\n')) {
                        *v = (unsigned)u;
                        return 1;
                    }
                }
            }
        }
        p += n;
    }
    return 0;
}

/* End BMW's pre-boot USB handlers holding this exact bus/device (aoap-switch and io-fs-media -dpfs).
 * Modeled after cp_usb.c:end_ipod_handlers(): called only when --switch-aa hits EBUSY (code=16) on a known
 * Android phone, and never touches handlers of other bus:dev addresses, USB sticks, or BT/iPod/qdb services. */
static int end_android_usb_handlers(int bus, int devno)
{
    FILE* f;
    char line[1024];
    pid_t pids[8];
    int n = 0, i, t;
    if (bus < 0 || devno < 0)
        return 0;
    f = popen("pidin arg", "r");
    if (!f) {
        logt("USB busy (bus %d device %d): pidin did not run\n", bus, devno);
        return 0;
    }
    while (fgets(line, sizeof(line), f) && n < 8) {
        unsigned pid = 0, b = 0, d = 0;
        int consumed = 0, match = 0;
        char exe[256];
        const char* base;
        const char* rest;
        if (sscanf(line, "%u %255s%n", &pid, exe, &consumed) < 2 || (pid_t)pid == getpid())
            continue;
        rest = line + consumed;
        base = strrchr(exe, '/');
        base = base ? base + 1 : exe;
        if (!strcmp(base, "aoap-switch")) {
            if (opt_uint(rest, "-b", &b) && opt_uint(rest, "-d", &d) &&
                b == (unsigned)bus && d == (unsigned)devno)
                match = 1;
        } else if (!strcmp(base, "io-fs-media") && strstr(rest, "-dpfs")) {
            const char* dp = strstr(rest, "device=");
            if (dp) {
                char* end1 = 0;
                char* end2 = 0;
                unsigned long ub = strtoul(dp + 7, &end1, 10);
                if (end1 != dp + 7 && *end1 == ':') {
                    unsigned long ud = strtoul(end1 + 1, &end2, 10);
                    if (end2 != end1 + 1 &&
                        (*end2 == ':' || *end2 == ',' || *end2 == ' ' || *end2 == '\t' ||
                         *end2 == '\0' || *end2 == '\r' || *end2 == '\n') &&
                        ub == (unsigned long)bus && ud == (unsigned long)devno)
                        match = 1;
                }
            }
        }
        if (!match)
            continue;
        line[strcspn(line, "\r\n")] = 0;
        logt("USB busy (bus %d device %d): ending the car's handler: %.160s\n", bus, devno, line);
        pids[n++] = (pid_t)pid;
        kill((pid_t)pid, SIGTERM);
    }
    pclose(f);
    /* Wait up to 1 s, then SIGKILL. Car 2026-12-30 (F34, 2 boots): both aoap-switch and io-fs-media -dpfs
     * ignored SIGTERM and only exited on SIGKILL (matching io-fs-media -dipod in cp_usb.c). */
    for (t = 0; t < 10 && n; ++t) {
        int alive_any = 0;
        for (i = 0; i < n; ++i)
            alive_any |= kill(pids[i], 0) == 0;
        if (!alive_any)
            break;
        usleep(100000);
    }
    for (i = 0; i < n; ++i) {
        if (kill(pids[i], 0) == 0) {
            logt("USB busy: process %d still there: SIGKILL\n", (int)pids[i]);
            kill(pids[i], SIGKILL);
        }
    }
    return n;
}

/* USB reset of the phone through oneplus_native --reset (see oneplus_aoa.c); log of the last one in reset.log */
static void reset_phone(int bus, int device, int type, int n)
{
    char bus_text[16], device_text[16];
    char* args[] = {"./oneplus_native", "--reset", bus_text, device_text, 0};
    Child c;
    long long limit;
    snprintf(bus_text, sizeof(bus_text), "%d", bus);
    snprintf(device_text, sizeof(device_text), "%d", device);
    if (type == PHONE_ACCESSORY)
        setenv("NBT_RESET_AOA", "1", 1);
    else {
        char id[16];
        snprintf(id, sizeof(id), "%04x:%04x", found_v, found_p);
        setenv("NBT_PHONE_ID", id, 1);
        unsetenv("NBT_RESET_AOA");
    }
    if (n > 0)
        printf("native_service: failed attempt, USB reset %d of 3 (bus %d device %d)\n", n, bus, device);
    else if (!n)   /* a new connection for a setting (reconnect); n < 0: the caller said why */
        printf("native_service: USB reset for a new connection (bus %d device %d)\n", bus, device);
    c = spawn(args, 0, "reset.log");
    limit = ms() + 10000;
    while (alive(&c) && ms() < limit)
        usleep(100000);
    end(&c);
    unsetenv("NBT_RESET_AOA");
}

/* read and discard everything currently in a non-blocking descriptor */
static void drain(int fd)
{
    char b[65536];
    while (read(fd, b, sizeof(b)) > 0) {
    }
}

/* split a line into at most max-1 space separated tokens in place (for the optional wal.args file) */
static int split(char* s, char** v, int max)
{
    int n = 0;
    char* p = s;
    while (*p && n < max - 1) {
        while (*p == ' ')
            p++;
        if (!*p)
            break;
        v[n++] = p;
        while (*p && *p != ' ')
            p++;
        if (*p)
            *p++ = 0;
    }
    v[n] = 0;
    return n;
}

/* center800: nbt_hwvideo hides the iDrive HMI window while Android Auto is in front; make sure it is visible again after
 * nbt_hwvideo ended (also after a crash or SIGKILL of it) */
static void hmi_visible(void)
{
    int r = system("LD_LIBRARY_PATH=/opt/sys/lib:/lib:/usr/lib ./nbt_hwvideo --hmi-visible >/dev/null 2>&1");
    (void)r;
}

/* nbt_decoder outlives the service (2026-11-24): its car stream can be set up once per boot only. A second
 * nbt_decoder after a service restart got no picture: the window server kept the first stream's window (slog
 * "window 1024 ... already allocated", "buffer increment mismatch"), the car's decoder ran out of surfaces after 41
 * pictures (VideoDecode 0x80110053); without closing the stream first the head unit went down (car, unplug iPhone,
 * restart service, plug in). So the service leaves it running when it stops and the next one takes it over when its
 * arguments are the same: decoder.pid and decoder.argv in the runtime directory. */
static void argv_text(char* const* argv, const char* skip, char* out, size_t size)
{
    size_t n = 0;
    out[0] = 0;
    for (; *argv; ++argv) {
        int w;
        if (skip && !strcmp(*argv, skip))
            continue;
        w = snprintf(out + n, size - n, "%s%s", n ? " " : "", *argv);
        if (w < 0 || (size_t)w >= size - n)
            break;
        n += (size_t)w;
    }
}

/* pid is a running nbt_decoder: its command line from "pidin -p <pid> arg" (/proc/<pid>/exefile is not there on the car) */
static int is_decoder(pid_t pid)
{
    char cmd[48], line[256];
    int found = 0;
    FILE* p;
    if (pid <= 0 || kill(pid, 0) != 0)
        return 0;
    snprintf(cmd, sizeof(cmd), "pidin -p %d arg 2>/dev/null", (int)pid);
    p = popen(cmd, "r");
    if (!p)
        return 0;
    while (fgets(line, sizeof(line), p))
        if (atoi(line) == (int)pid && strstr(line, "nbt_decoder"))
            found = 1;
    pclose(p);
    return found;
}

/* at the start: the previous run's nbt_decoder taken over (same arguments) or ended (other arguments, no decoder mode) */
static void keep_decoder(Child* ndec, char** ndargv, int dmode)
{
    char want[400], want_cpu[400], had[400];
    int pid = 0;
    FILE* f = fopen("decoder.pid", "r");
    if (f) {
        if (fscanf(f, "%d", &pid) != 1)
            pid = 0;
        fclose(f);
    }
    had[0] = 0;
    f = fopen("decoder.argv", "r");
    if (f) {
        if (!fgets(had, sizeof(had), f))
            had[0] = 0;
        fclose(f);
        had[strcspn(had, "\n")] = 0;
    }
    if (is_decoder((pid_t)pid)) {
        ndec->pid = (pid_t)pid;
        ndec->adopted = 1;
        if (dmode) {   /* ndargv is set only in decoder mode */
            argv_text(ndargv, 0, want, sizeof(want));
            argv_text(ndargv, "--hw", want_cpu, sizeof(want_cpu));   /* it gave up on --hw (decoder.hwfail) */
            if (!strcmp(want, had) || !strcmp(want_cpu, had)) {
                printf("[native] nbt_decoder %d kept from the previous run\n", pid);
                return;
            }
        }
        printf("[native] nbt_decoder %d ended (%s): the picture may need a reboot\n", pid,
               dmode ? "other arguments" : "no decoder mode");
        end(ndec);
    }
    unlink("decoder.pid");
    unlink("decoder.argv");
}

static void layout_session(void);   /* the Layout for the session about to start (below) */

/* decoder mode: nbt_decoder (started once, kept across sessions; again only if it ended), then up to 10 s until it
 * waits for a writer (http.ready). 1 = ready. A session starts here: its Layout first (layout_session). */
static int decoder_ready(Child* ndec, char** ndargv, unsigned session)
{
    layout_session();
    if (!alive(ndec)) {
        char ndecname[40];
        unlink("http.ready");
        if (access("decoder.hwfail", F_OK) == 0) {   /* nbt_decoder gave up on the hardware decoder */
            int k = 0, j = 0;
            for (; ndargv[k]; ++k)
                if (strcmp(ndargv[k], "--hw") != 0)
                    ndargv[j++] = ndargv[k];
            if (j != k)
                printf("[native] decoder.hwfail: nbt_decoder again without --hw\n");
            ndargv[j] = 0;
        }
        /* decoder.streamed (written by nbt_decoder with its car stream): one already had the stream in this boot, so
         * this one gets no picture until a reboot (iDrive's page asks for it: reboot=1 in the state file) */
        if (access("decoder.streamed", F_OK) == 0 && !g_reboot) {
            int fd = open("reboot.required", O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fd >= 0)
                close(fd);
            g_reboot = 1;
            printf("[native] nbt_decoder started again: the picture needs a reboot\n");
        }
        snprintf(ndecname, sizeof(ndecname), "nbt_decoder-%u.log", session % LOG_SESSIONS);
        setenv("LD_LIBRARY_PATH", DECODER_LIBRARY_PATH, 1);
        *ndec = spawn(ndargv, 0, ndecname);
        setenv("LD_LIBRARY_PATH", CINEMO_LIBRARY_PATH, 1);
        if (ndec->pid) {
            char text[400];
            FILE* f = fopen("decoder.pid", "w");
            if (f) {
                fprintf(f, "%d\n", (int)ndec->pid);
                fclose(f);
            }
            f = fopen("decoder.argv", "w");
            if (f) {
                argv_text(ndargv, 0, text, sizeof(text));
                fprintf(f, "%s\n", text);
                fclose(f);
            }
        }
    }
    {
        long long limit = ms() + 10000;
        while (!stopping && access("http.ready", F_OK) && alive(ndec) && ms() < limit)
            usleep(100000);
    }
    return !access("http.ready", F_OK) && alive(ndec);
}

/* ---- the car's driving side (2026-12-03, not car-tested) --------------------------------------------------------- */

/* CarPlay's dock and Android Auto's rail are on the driver's side. Decided before every session; the first one found
 * wins:
 *   NBT_DRIVE_SIDE=left|right in native_service's own environment (by hand), the package file drive-side ("left" /
 *   "right", a lasting override), DRIVE_SIDE_CAR ("left" / "right", written by whatever reads it from the car), else
 *   left with a log line.
 * CAR-INPUT(drive-side-source): where the car keeps its driving side is not known yet (vehicle order, coding, a MOST
 * or DSI property: docs/CAR_INPUTS.md), so nothing writes DRIVE_SIDE_CAR yet. The result goes to the children:
 * NBT_DRIVE_SIDE for nbt_carplay (/info rightHandDrive), NBT_DRIVER_POSITION 0 / 1 for the Android Auto core (service
 * discovery field 6, patches/nbt-aad-sdr_builder-driver-position.patch); and to DRIVE_SIDE_FILE ("left" or "right",
 * then "from=..."), where nbt_decoder places its overlays clear of the bar. */
#define DRIVE_SIDE_FILE "/fs/ram3/nbt-aa-drive-side"
#define DRIVE_SIDE_CAR "/fs/ram3/nbt-aa-drive-side-car"
#define DRIVE_SIDE_PKG "/var/opt/hmi/data/rw/NbtAndroidAutoRT/drive-side"
static int g_side_env = -1;   /* NBT_DRIVE_SIDE as native_service was started with it (read once: we set it after) */

/* 0 left, 1 right, -1 neither */
static int side_word(const char* t)
{
    if (!t)
        return -1;
    while (*t == ' ' || *t == '\t')
        ++t;
    if (!strncmp(t, "left", 4))
        return 0;
    if (!strncmp(t, "right", 5))
        return 1;
    return -1;
}

static int side_file(const char* path)
{
    char b[32];
    int side = -1;
    FILE* f = fopen(path, "r");
    if (f) {
        if (fgets(b, sizeof(b), f))
            side = side_word(b);
        fclose(f);
    }
    return side;
}

static void drive_side(void)
{
    static int last = -1;
    static const char* last_from = "";
    int side;
    const char* from;
    if (g_side_env >= 0) {
        side = g_side_env;
        from = "NBT_DRIVE_SIDE";
    } else if ((side = side_file(DRIVE_SIDE_PKG)) >= 0)
        from = "package file drive-side";
    else if ((side = side_file(DRIVE_SIDE_CAR)) >= 0)
        from = "the car";
    else {
        side = 0;
        from = "default (not known from the car)";
    }
    setenv("NBT_DRIVE_SIDE", side ? "right" : "left", 1);
    setenv("NBT_DRIVER_POSITION", side ? "1" : "0", 1);
    if (side != last || strcmp(from, last_from)) {
        FILE* f = fopen(DRIVE_SIDE_FILE ".tmp", "w");
        if (f) {
            fprintf(f, "%s\nfrom=%s\n", side ? "right" : "left", from);
            fclose(f);
            chmod(DRIVE_SIDE_FILE ".tmp", 0644);
            rename(DRIVE_SIDE_FILE ".tmp", DRIVE_SIDE_FILE);
        }
        printf("[native] driving side: %s-hand drive (%s)\n", side ? "right" : "left", from);
        last = side;
        last_from = from;
    }
}

/* "Layout" (Settings > Display, 2026-12-20): full screen, split screen (split800: the phone's 800x480 picture at the
 * left, iDrive's own split screen on the right) or the MINI's round display (mini-screen, which wins over split800, as
 * boot.sh has it). boot.sh sets the state of the boot ($R/split800, nbt_decoder's --size); from then on it is decided
 * here at each session start (decoder_ready, carplay_spawn), never during one, so a changed Layout applies from the next
 * connection (owner 2026-12-20; until then after a reboot): the RAM marker split800 (nbt_decoder takes its window width
 * from it, layout_poll), Android Auto's video (NBT_VID_RES / INSETS / PAR, as main's decoder mode) and nbt_carplay's
 * --size. Only with the car's hardware decoder (nbt_decoder --hw: its stream is reconfigured in place for the new size);
 * decoding in software, a stream's size is fixed for the boot, so the boot's layout stays (logged). */
#define PKG_DIR "/var/opt/hmi/data/rw/NbtAndroidAutoRT/"
static int g_dmode;              /* decoder mode (main) */
static int g_dmode_sharp = 1;    /* decoder mode: full width (1280x720 canvas, top rows); 0: 800x480 */
static int g_layout_hw;          /* nbt_decoder decodes on the car's hardware (main): the layout follows each session */

/* ---- Display Resolution & CarPlay Physical Size (WebUI Settings > Display) ------------------------------------------ */
static int g_disp_w = 1280, g_disp_h = 480, g_disp_wmm = 243, g_disp_hmm = 91, g_disp_custom = 0;
static char g_disp_size_arg[24] = "1280x480";
static char g_disp_phys_arg[24] = "243x91";
static char g_disp_rows_arg[16] = "480";

static void display_size_read(void)
{
    static char last_id[32] = "";
    char b[48] = "";
    int w = 1280, h = 480, wmm = 243, hmm = 91;
    FILE* f = fopen(DISPLAY_SIZE_PKG, "r");
    if (f) {
        if (fgets(b, sizeof(b), f))
            b[strcspn(b, "\r\n \t")] = 0;
        fclose(f);
    }
    if (!strcmp(b, "1280x480_uw")) {
        w = 1280; h = 480; wmm = 360; hmm = 100;
    } else if (!strcmp(b, "1440x540")) {
        w = 1440; h = 540; wmm = 274; hmm = 102;
    } else if (!strcmp(b, "1440x540_uw")) {
        w = 1440; h = 540; wmm = 360; hmm = 100;
    } else if (!strcmp(b, "1600x600")) {
        w = 1600; h = 600; wmm = 304; hmm = 114;
    } else if (!strcmp(b, "1600x600_uw")) {
        w = 1600; h = 600; wmm = 360; hmm = 100;
    } else if (b[0] && strcmp(b, "1280x480") != 0) {
        int pw = 0, ph = 0, pmw = 0, pmh = 0;
        int n = sscanf(b, "%dx%d,%dx%d", &pw, &ph, &pmw, &pmh);
        if (n >= 2 && pw >= 800 && pw <= 1920 && ph >= 480 && ph <= 720) {
            w = pw;
            h = ph;
            if (n == 4 && pmw >= 50 && pmh >= 30) {
                wmm = pmw;
                hmm = pmh;
            } else {
                wmm = (243 * w + 640) / 1280;
                hmm = (91 * h + 240) / 480;
            }
        }
    }
    g_disp_w = w;
    g_disp_h = h;
    g_disp_wmm = wmm;
    g_disp_hmm = hmm;
    g_disp_custom = (w != 1280 || h != 480 || wmm != 243 || hmm != 91);
    snprintf(g_disp_size_arg, sizeof(g_disp_size_arg), "%dx%d", w, h);
    snprintf(g_disp_phys_arg, sizeof(g_disp_phys_arg), "%dx%d", wmm, hmm);
    snprintf(g_disp_rows_arg, sizeof(g_disp_rows_arg), "%d", h <= 720 ? h : 720);
    if (strcmp(last_id, b) != 0) {
        snprintf(last_id, sizeof(last_id), "%s", b);
        printf("[native] display: %dx%d (phys %dx%d mm%s)\n", w, h, wmm, hmm,
               g_disp_custom ? ", custom" : ", OEM default");
    }
}

static void display_set_aa_insets(int mini)
{
    char ins[32];
    const int bot = g_disp_h < 720 ? 720 - g_disp_h : 0;
    const int side = (mini && g_disp_w == 1280) ? 40 : 0;
    snprintf(ins, sizeof(ins), "0,%d,%d,%d", bot, side, side);
    setenv("NBT_VID_INSETS", ins, 1);
}

/* Auto-revert an unconfirmed 30s display-resolution trial, and report whether a reload was requested. */
static int display_trial_check(void)
{
    FILE* f = fopen(DISPLAY_TRIAL_FILE, "r");
    if (f) {
        long long exp = 0;
        const int ok = fscanf(f, "%lld", &exp) == 1;
        fclose(f);
        if (!ok || (long long)time(0) >= exp) {
            char prev[48] = "1280x480";
            FILE* pf = fopen(DISPLAY_PREV_FILE, "r");
            if (pf) {
                if (fgets(prev, sizeof(prev), pf))
                    prev[strcspn(prev, "\r\n \t")] = 0;
                fclose(pf);
            }
            if (!prev[0] || !strcmp(prev, "1280x480"))
                unlink(DISPLAY_SIZE_PKG);
            else {
                FILE* df = fopen(DISPLAY_SIZE_PKG, "w");
                if (df) {
                    fprintf(df, "%s\n", prev);
                    fclose(df);
                }
            }
            unlink(DISPLAY_TRIAL_FILE);
            unlink(DISPLAY_PREV_FILE);
            {
                const int rfd = open(DISPLAY_RELOAD, O_WRONLY | O_CREAT | O_TRUNC, 0644);
                if (rfd >= 0)
                    close(rfd);
            }
            printf("[native] display: 30s trial expired without confirmation -> reverted to %s\n",
                   prev[0] ? prev : "1280x480");
            display_size_read();
        }
    }
    return access(DISPLAY_RELOAD, F_OK) == 0;
}

/* Safety fallback if nbt_decoder ever fails to become ready with a custom resolution */
static void display_revert_safe(void)
{
    if (!g_disp_custom)
        return;
    printf("[native] display: decoder failed with custom %dx%d -> auto-reverting to 1280x480\n", g_disp_w, g_disp_h);
    unlink(DISPLAY_SIZE_PKG);
    unlink(DISPLAY_TRIAL_FILE);
    unlink(DISPLAY_PREV_FILE);
    unlink(DISPLAY_RELOAD);
    display_size_read();
}

static void layout_session(void)
{
    static int last = -1;
    if (!g_dmode)
        return;
    const int mini = access(PKG_DIR "mini-screen", F_OK) == 0;
    const int split = !mini && access(PKG_DIR "split800", F_OK) == 0;
    const int layout = split ? 1 : mini ? 2 : 0;
    static const char* const name[] = {"full screen", "split screen", "MINI"};
    if (!g_layout_hw || access("decoder.hwfail", F_OK) == 0) {
        if (layout != last)
            printf("[native] layout: %s chosen; decoded in software, the boot's layout stays until a reboot\n",
                   name[layout]);
        last = layout;
        return;
    }
    const int sharp = !split && access("decoder.720", F_OK) == 0;
    if (split) {
        const int fd = open("split800", O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd >= 0)
            close(fd);
    } else
        unlink("split800");
    g_dmode_sharp = sharp;
    display_size_read();
    setenv("NBT_VID_RES", sharp ? "2" : "1", 1);
    if (sharp)
        display_set_aa_insets(0);
    else
        setenv("NBT_VID_INSETS", "0,0,0,0", 1);   /* the MINI's insets: at the Android Auto start */
    if (split || sharp)
        unsetenv("NBT_VID_PAR");
    else
        setenv("NBT_VID_PAR", "16000", 0);
    if (layout != last)
        printf("[native] layout: %s (this session on)\n", name[layout]);
    last = layout;
}

/* nbt_carplay for one session; hold: its --hold file (an iPhone plugged in while iDrive boots), or 0. sharp: the
 * caller's g_dmode_sharp, as layout_session (here first) leaves it */
static Child carplay_spawn(int wireless, int sharp, int want60, unsigned session, const char* hold)
{
    char* args[16];
    int na = 0;
    char cpname[40];
    Child c;
    layout_session();
    display_size_read();
    sharp = g_dmode ? g_dmode_sharp : sharp;
    snprintf(cpname, sizeof(cpname), "carplay-%u.log", session % LOG_SESSIONS);
    args[na++] = "./nbt_carplay";
    if (wireless)   /* waits for iPhones over the board, one session per run */
        args[na++] = "--wireless";
    if (!sharp) {   /* split800 / decoder.800: match Android Auto's 800x480 stream */
        args[na++] = "--size";
        args[na++] = "800x480";
    } else if (g_disp_custom) {
        args[na++] = "--size";
        args[na++] = g_disp_size_arg;
        args[na++] = "--phys";
        args[na++] = g_disp_phys_arg;
    }
    if (!want60) {
        args[na++] = "--fps";
        args[na++] = "30";
    }
    if (hold) {
        args[na++] = "--hold";
        args[na++] = (char*)hold;
    }
    args[na] = 0;
    unlink("/fs/ram3/nbt-aa-media");
    unlink("/fs/ram3/nbt-aa-nowplaying");   /* an Android Auto session's title (nbt_knob's track list) */
    drive_side();
    setenv("LD_LIBRARY_PATH", SYSTEM_LIBRARY_PATH, 1);
    step(wireless ? "Wireless: starting CarPlay" : "CarPlay: starting");   /* nbt_carplay goes on */
    c = spawn(args, 0, cpname);
    setenv("LD_LIBRARY_PATH", CINEMO_LIBRARY_PATH, 1);
    return c;
}

/* ---- "Audio source" (Advanced, 2026-12-13) --------------------------------------------------------------------------- */

/* Which main audio source the phone's sound plays as (Compatibility > Audio source, the plugin's selection page): F3, iDrive's
 * Online Entertainment 1 on io-amp input input_multich_0 (8 channels, 44.1 kHz; the default since 2026-12-06), or F6 on
 * input_stereo_1 (2 channels, 48 kHz; until 2026-12-06, as in 2026.12.04). A car where 2026.12.09 played no sound while
 * 2026.12.04 did can try F6 this way, without another build. Package file audio-source: "f6" = F6, else F3 (no file).
 * Read once at the start: the children (the Android Auto core's aa_media_out, nbt_carplay, nbt_knob) take it from the
 * environment set below, so a change applies after a reboot (or a service restart). Variables set by the caller win, as
 * before. With F6 (Online Entertainment 2 / OE_2) the plugin still takes over Multimedia's Online Entertainment row and
 * registers OE_2 with CHmiBestStateService, so PDC return, MEDIA, and the checkmark behave like F3. */
#define AUDIO_SOURCE_PKG "/var/opt/hmi/data/rw/NbtAndroidAutoRT/audio-source"

static int audio_source_f6(void)
{
    char b[16] = "";
    FILE* f = fopen(AUDIO_SOURCE_PKG, "r");
    if (f) {
        if (!fgets(b, sizeof(b), f))
            b[0] = 0;
        fclose(f);
    }
    return !strncmp(b, "f6", 2) || !strncmp(b, "F6", 2);
}

/* ---- "Android Auto DPI" (Advanced, user 2026-12-08) ------------------------------------------------------------------ */

/* The size of the phone's interface: the density in the service discovery (NBT_VID_DPI for the core, its fields 5 and
 * 9: patches/nbt-aad-sdr_builder-pixel-aspect.patch). Decided before every Android Auto session: the package file
 * interface-dpi (the plugin's gauge, 100 .. 200), else the DPI boot.sh started native_service with (150, 140 in the
 * classic picture mode, or mode.dpi / vid.dpi). The phone takes it only when it connects, so a change during an Android
 * Auto session comes with RECONNECT_FILE (the plugin): the session ends and the phone connects again (see main). CarPlay
 * takes no DPI (user 2026-12-08: Android Auto only). */
#define DPI_PKG "/var/opt/hmi/data/rw/NbtAndroidAutoRT/interface-dpi"
#define RECONNECT_FILE "/fs/ram3/nbt-aa-reconnect"
static char g_dpi_env[16];   /* NBT_VID_DPI as native_service was started with it (read once: we set it after) */

static void pad_cursor(void)
{
    /* a test of nbt_knob's cursor, "focus=1" in the package file touch-cursor: the touch pad declared to the phone gives
     * places, not swipes (patches/nbt-aad-zz-touch-cursor.patch); read before each session, as the dpi */
    char set[64] = "";
    FILE* f = fopen("/var/opt/hmi/data/rw/NbtAndroidAutoRT/touch-cursor", "r");
    if (f) {
        if (!fgets(set, sizeof(set), f))
            set[0] = 0;
        fclose(f);
    }
    if (strstr(set, "focus=1"))
        setenv("NBT_PAD_ABSOLUTE", "1", 1);
    else
        unsetenv("NBT_PAD_ABSOLUTE");
}

static void interface_dpi(void)
{
    static char last[16];
    char b[32];
    int dpi = 0;
    FILE* f = fopen(DPI_PKG, "r");
    if (f) {
        if (fgets(b, sizeof(b), f))
            dpi = atoi(b);
        fclose(f);
    }
    if (dpi >= 60 && dpi <= 400)
        snprintf(b, sizeof(b), "%d", dpi);
    else {
        dpi = 0;
        snprintf(b, sizeof(b), "%s", g_dpi_env);
    }
    if (b[0])
        setenv("NBT_VID_DPI", b, 1);
    else
        unsetenv("NBT_VID_DPI");
    if (strcmp(b, last)) {
        printf("[native] Android Auto DPI: %s (%s)\n", b[0] ? b : "the core's default",
               dpi ? "package file interface-dpi" : "as native_service was started");
        snprintf(last, sizeof(last), "%s", b);
    }
}

/* ---- local wireless mode: nbt_iapgate and nbt_wifi (docs/WIRELESS-LOCAL-WIFI.md) ---------------------------------- */

#define WIFI_SOCKET "/fs/ram3/nbt-aa-native/wifi.sock"

/* nbt_wifi's log of the run before stays as wifi.log.1: it says why that one ended. Its 5 s wait for a new stick
 * (LAUNCHER_MS) counts from when we first saw the stick: at the head unit's start that is long over. Only its first
 * start is told: it also ends when the stick is pulled, and one back within 2 s is not noticed here */
static Child wifi_spawn(char* const args[])
{
    char since[24];
    snprintf(since, sizeof(since), "%lld", g_stick_since);
    setenv("NBT_STICK_SINCE", since, 1);
    if (g_stick_since)   /* 0: for the own module, no stick */
        g_stick_since = -1;
    rename("wifi.log", "wifi.log.1");
    return spawn(args, 0, "wifi.log");
}

static Child g_btlink;   /* nbt_btlink: keeps AAW SDP registered; active mode accepts AAW and polls iAP1 */

static long long g_link_next;   /* it may be started (again) from then on; 0 = not started yet, or ended by us */

/* only while a phone is ticked for wireless: else nothing of ours is in the car's Bluetooth. Every loop calls it, the
 * wired sessions' too: a tick counts within 2 s */
static void btlink_up(void)
{
    static long long next;
    char* args[] = {"./nbt_btlink", 0};
    if (!g_local_wifi || ms() < next)
        return;
    next = ms() + 2000;
    if (wireless_off()) {
        end(&g_btlink);
        return;
    }
    if (alive(&g_btlink) || ms() < g_link_next)
        return;
    if (g_link_next)
        printf("[native] local wireless: nbt_btlink ended (status %d): again\n", g_btlink.status);
    g_btlink = spawn(args, 0, "btlink.log");
    g_link_next = ms() + 10000;
}

/* Wireless stops: nbt_btlink ends, before the gate. It closes the phones' links and what is still on its way (a connect
 * answered later would make /dev/IAP1 with no gate in front of it). btlink_up() starts it again, passive. */
static void btlink_passive(void)
{
    if (access(NBT_BTLINK_ACTIVE, F_OK) == 0) {
        end(&g_btlink);
        unlink(NBT_BTLINK_ACTIVE);
        g_link_next = 0;
    }
    unlink(NBT_AA_PHONE);
}

/* the phone of the Android Auto session about to start ("": unknown), for what aa_cryptor_mbedtls.cpp keeps about each one.
 * Not for a log: people post those */
static void phone_key(const char* id)
{
    if (id[0])
        setenv("NBT_AA_PHONE_KEY", id, 1);
    else
        unsetenv("NBT_AA_PHONE_KEY");
}

/* seconds since a phone last asked for Android Auto over Bluetooth and has not come yet; -1 = none */
#define AA_PHONE_S 90
static int aa_phone_age(void)
{
    struct stat st;
    const time_t now = time(0);
    if (stat(NBT_AA_PHONE, &st))
        return -1;
    if (st.st_mtime > now || now - st.st_mtime > 3600) {   /* the car's clock was set meanwhile: from now on */
        FILE* f = fopen(NBT_AA_PHONE, "w");
        if (f) {
            fputs("1\n", f);
            fclose(f);
        }
        return 0;
    }
    return (int)(now - st.st_mtime);
}

static long long g_wifi_next;   /* nbt_wifi may be started (again) from then on; 0 = not started yet */

static void nbt_wifi_up(Child* wifi)
{
    static int said_off;
    char* args[] = {"./nbt_wifi", g_onboard ? "--onboard" : 0, 0};
    if (alive(wifi) || ms() < g_wifi_next)
        return;
    if (g_wifi_next && WIFEXITED(wifi->status) && WEXITSTATUS(wifi->status) == 3) {
        if (!said_off++)
            printf("[native] local wireless: nbt_wifi is switched off (NBT_WIFI=0)\n");
        return;
    }
    if (g_wifi_next)
        printf("[native] local wireless: nbt_wifi ended (status %d): again\n", wifi->status);
    unlink(WIFI_SOCKET);   /* a stale one of a run that crashed */
    setenv("LD_LIBRARY_PATH", SYSTEM_LIBRARY_PATH, 1);
    *wifi = wifi_spawn(args);
    setenv("LD_LIBRARY_PATH", CINEMO_LIBRARY_PATH, 1);
    logt("local wireless: nbt_wifi started\n");
    g_wifi_next = ms() + 10000;
}

#define WIFI_GRACE 10000   /* ms: the own module's access point takes up to 7 s to start, and is stopped after that */

/* both running while the stick is the mode: the gate first (iDrive's iPod handler must not get /dev/IAP1 before it),
 * nbt_wifi for as long as the stick stays (its access point outlives the sessions). A program that ended is started
 * again after 10 s (nbt_wifi waits for the stick itself; exit 3 = switched off by NBT_WIFI=0: not again). */
static void local_wifi_up(Child* wifi, Child* gate)
{
    static long long gate_next;
    static int source;
    if (source != g_onboard) {   /* the stick came or went: nbt_wifi again, for the other one */
        source = g_onboard;
        if (alive(wifi))
            end_within(wifi, WIFI_GRACE);
        g_wifi_next = 0;
        printf("[native] local wireless: with %s\n", g_onboard ? "the head unit's own Wi-Fi module" : "the USB Wi-Fi stick");
    }
    if (!alive(gate) && ms() >= gate_next) {
        char* args[] = {"./nbt_iapgate", 0};
        if (gate_next)
            printf("[native] local wireless: nbt_iapgate ended (status %d): again\n", gate->status);
        *gate = spawn(args, 0, "iapgate.log");
        gate_next = ms() + 10000;
    }
    if (access(NBT_BTLINK_ACTIVE, F_OK)) {
        const int fd = open(NBT_BTLINK_ACTIVE, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd >= 0)
            close(fd);
    }
    btlink_up();
    nbt_wifi_up(wifi);
}

/* a wired phone with the stick plugged in: nbt_wifi stays (or is started) so the wired session can offer its network
 * ("set up over the cable", docs/WIRELESS-LOCAL-WIFI.md); the gate is not needed, nbt_btlink is passive */
static void local_wifi_wired(Child* wifi, Child* gate)
{
    static long long wifi_next;
    btlink_passive();
    if (alive(gate)) {
        printf("[native] local wireless: nbt_iapgate stopped (a wired phone)\n");
        end(gate);
    }
    if (!alive(wifi) && ms() >= wifi_next) {
        char* args[] = {"./nbt_wifi", 0};
        unlink(WIFI_SOCKET);
        setenv("LD_LIBRARY_PATH", SYSTEM_LIBRARY_PATH, 1);
        *wifi = wifi_spawn(args);
        setenv("LD_LIBRARY_PATH", CINEMO_LIBRARY_PATH, 1);
        printf("[native] local wireless: nbt_wifi started for the wired session's offer\n");
        wifi_next = ms() + 10000;
    }
}

static void local_wifi_down(Child* wifi, Child* gate, const char* why)
{
    const int was_active = access(NBT_BTLINK_ACTIVE, F_OK) == 0;
    if (!alive(wifi) && !alive(gate) && !was_active)
        return;
    printf("[native] local wireless: stopping nbt_wifi and nbt_iapgate (%s)\n", why);
    if (car_off())   /* the next session is the first after a start again (nbt_knob, "Open when connected") */
        unlink("/fs/ram3/nbt-aa-fav-done");
    btlink_passive();   /* the gate last, it keeps BMW's iPod driver out until then */
    end_within(wifi, WIFI_GRACE);
    end(gate);
    unlink(WIFI_SOCKET);
}

/* the head unit has a Wi-Fi module of its own: nbt_wifi looks (uaputl, uap0). Not found: again every 2 s in the first 5
 * minutes (its driver may come up later than we do), then no more */
static int onboard_there(void)
{
    static int there;
    static long long next;
    if (!there && ms() >= next && (!next || ms() < 300000)) {
        char* args[] = {"./nbt_wifi", "--onboard-probe", 0};
        const long long until = ms() + 5000;
        Child c;
        setenv("LD_LIBRARY_PATH", SYSTEM_LIBRARY_PATH, 1);
        c = spawn(args, 0, 0);
        setenv("LD_LIBRARY_PATH", CINEMO_LIBRARY_PATH, 1);
        while (!stopping && alive(&c) && ms() < until)
            usleep(20000);
        there = !alive(&c) && WIFEXITED(c.status) && WEXITSTATUS(c.status) == 0;
        end(&c);
        if (there || !next)
            printf("[native] local wireless: the head unit's own Wi-Fi module: %s\n", there ? "found" : "not there (yet)");
        next = ms() + 2000;
    }
    return there;
}

static long long onboard_wait(void)
{
    static long long w = -1;
    if (w < 0) {
        int s = 0;
        FILE* f = fopen(WIFI_ONBOARD_WAIT, "r");
        if (f) {
            if (fscanf(f, "%d", &s) != 1 || s < 0 || s > 60)
                s = 0;
            fclose(f);
        }
        printf("[native] local wireless: the own Wi-Fi module after %d s without a phone of ours, board or stick\n", s);
        w = s * 1000LL;
    }
    return w;
}

/* after find_phone: 1 = there is an access point for the local wireless mode, g_onboard says which: the stick when one is
 * plugged in, else the head unit's own module, and only while a phone is ticked for wireless (wireless_off) and the car
 * is not switched off (car_off; nbt_btlink runs on, passive: the phone looks for it as soon as it is back). The own
 * module only when nothing of ours has been plugged in for 10 s (a phone is away for a moment after our USB reset); at
 * the start, as long as nothing was on USB yet, at once (WIFI_ONBOARD_WAIT: later). A phone the car has (not ticked for
 * USB) is not plugged in for this: its cable only charges it, wireless starts all the same (owner 2026-12-21). */
static int local_source(int type)
{
    static long long quiet;
    static int seen;   /* something was on USB: always 10 s from then on (it may only be away for a moment) */
    const int off = wireless_off() || car_off();
    if (type || g_phone_present || g_stick_present) {
        quiet = 0;
        seen = 1;
        if (type || !g_stick_present || off)
            return 0;
        g_onboard = 0;
        return 1;
    }
    if (!quiet)
        quiet = ms();
    if (off || ms() - quiet < (seen ? 10000 : onboard_wait()) || !onboard_there())
        return 0;
    g_onboard = 1;
    return 1;
}

/* ---- main ------------------------------------------------------------------------------------------------------------ */

int main(int argc, char** argv)
{
    Child lease = {0, 0, 0};   /* accessory_window: keeps the stock USB stack from claiming the phone */
    Child http = {0, 0, 0};    /* fifo_http (or nbt_live_file in the old shadow mode) */
    Child decoder = {0, 0, 0}; /* decode_runner -> NmeCmdLine */
    Child frames = {0, 0, 0};  /* old modes only: native_frames (PNG) or nbt_wal_present */
    Child capture = {0, 0, 0}; /* oneplus_native --capture-video: the Android Auto session */
    Child knob = {0, 0, 0};    /* nbt_knob: iDrive controller -> input.fifo */
    Child hwv = {0, 0, 0};     /* nbt_hwvideo: shows the video window in front of iDrive */
    Child ndec = {0, 0, 0};    /* decoder mode: nbt_decoder, started once and kept across sessions */
    Child carplay = {0, 0, 0}; /* CarPlay mode: nbt_carplay, one per iPhone session */
    Child wifi = {0, 0, 0};    /* local wireless mode: nbt_wifi, while the USB Wi-Fi stick is the mode */
    Child iapgate = {0, 0, 0}; /* local wireless mode: nbt_iapgate, with nbt_wifi */
    int carplay_failures = 0;
    int kept = 0; /* nbt_decoder left running for the next service run */
    int sess_bus = -1, sess_device = -1; /* the accessory-mode device of the last Android Auto session */
    char sess_usb[NBT_USB_ID_MAX + 1] = ""; /* the session's phone on USB (its <id>): unticked in the menu ends it */
    char sess_bt[16] = "";                  /* the wireless Android Auto session's phone (NBT_AA_PHONE's second line) */
    int unticked = 0;
    int reconnect = 0; /* the session ended for a new DPI (RECONNECT_FILE): the phone again, not a failed attempt */
    (void)argv;
    int guard = -1, lock = -1, bus, device, type, attempts = 0, resets = 0, busy_tries = 0, busy_bus = -1, busy_dev = -1;
    long long absent_since = 0;
    int live = 0, wal = 0, gate = 0, hw = 0, res720 = 0, center = 0, ana = 0, right = 0, dmode = 0; /* mode switches */
    int dmode_want60 = 1; /* decoder mode frame rate (its display shape: g_dmode_sharp, layout_session) */
    unsigned session = 0;
    char bus_text[16], device_text[16], shadow[200], walargs[160], *wargv[16], ndecargs[160], *ndargv[24];

    if (argc != 1 || geteuid() != 0 || chdir(RUNTIME_DIR))
        return 2;
    setvbuf(stdout, 0, _IOLBF, 0);   /* native.log (boot.sh): each line as it happens */
    g_log_dir = getenv("NBT_AA_LOG_DIR");
    if (g_log_dir && !g_log_dir[0])
        g_log_dir = 0;
    {
        const char* version = getenv("NBT_AA_VERSION");
        const char* slot = getenv("NBT_AA_SLOT");
        time_t now = time(0);
        char date[32] = "";
        strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", gmtime(&now));
        printf("=== native.log %s UTC, version %s (%s)\n[native] session logs: %s%s\n", date,
               version ? version : "unknown", slot ? slot : "no slot", g_log_dir ? g_log_dir : "in RAM",
               g_log_dir ? " (persistent logging)" : "");
    }
    signal(SIGTERM, stopped);
    signal(SIGINT, stopped);
    signal(SIGPIPE, SIG_IGN);
    /* one instance only. The lock holds our pid: it is removed only at the end below, so a native_service that is killed
     * or crashes leaves it, and boot.sh tells such a lock from a running service by the pid (2026-12-13) */
    lock = open("service.lock", O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (lock < 0)
        return 2;
    {
        char pid[16];
        const int n = snprintf(pid, sizeof(pid), "%d\n", (int)getpid());
        if (n > 0 && write(lock, pid, (size_t)n) < 0) {
        }
    }
    close(lock);
    /* annexb.fifo stays while a kept nbt_decoder waits on it */
    if ((mkfifo("annexb.fifo", 0600) && errno != EEXIST) || (mkfifo("raw.fifo", 0600) && errno != EEXIST))
        goto done;
    /* keep a reader on raw.fifo open so a writer (shared Cinemo service in the old PNG mode) never gets SIGPIPE */
    guard = open("raw.fifo", O_RDONLY | O_NONBLOCK);
    if (guard < 0)
        goto done;
    fcntl(guard, F_SETFD, FD_CLOEXEC);

    /* ---- environment for oneplus_native and the NBT-AAD core (read by the children) ---- */
    setenv("LD_LIBRARY_PATH", CINEMO_LIBRARY_PATH, 1);
    setenv("NBT_AA_TLS_CERT", RUNTIME_DIR "/cert.pem", 1);
    setenv("NBT_AA_TLS_KEY", RUNTIME_DIR "/key.pem", 1);
    setenv("NBT_AA_TLS_CA", RUNTIME_DIR "/ca.pem", 1);
    /* Any phone: the phone's certificate must chain to ca.pem = Google Automotive Link root (valid until 2044), the root
     * behind every Android Auto phone; validity and key usage are still checked. No per-app leaf pin any more (the OnePlus
     * leaf sha256:893145f5... would break with another phone or an Android Auto app update). peer.pin restores a pin. */
    setenv("NBT_AA_TLS_PEER", "chain", 1);
    {
        FILE* f = fopen("peer.pin", "r");
        char pin[80];
        if (f) {
            if (fgets(pin, sizeof(pin), f)) {
                size_t n = strlen(pin);
                while (n && (pin[n - 1] == '\n' || pin[n - 1] == '\r'))
                    pin[--n] = 0;
                if (n == 71 && !strncmp(pin, "sha256:", 7)) /* "sha256:" + 64 hex digits */
                    setenv("NBT_AA_TLS_PEER", pin, 1);
            }
            fclose(f);
        }
    }
    setenv("NBT_AA_CAPTURE_PREFIX", RUNTIME_DIR "/session", 1);
    setenv("NBT_AA_LIVE_FIFO", RUNTIME_DIR "/annexb.fifo", 1);
    /* identity the head unit reports to the phone in the service discovery response */
    setenv("NBT_SDR_IDENTITY", "1", 1);
    setenv("NBT_CAR_MAKE", "BMW", 1);
    setenv("NBT_CAR_MODEL", "F07", 1);
    /* Phone canvas 800x480 (NBT_VID_RES=1 in capture). The reference default insets 0,240,0,0 are meant for a 1280x720 canvas
     * and left the phone only the top 240 rows (vehicle 2026-11-06: picture in the upper half only). 0,180,0,0 leaves
     * 800x300 = the 8:3 shape of the 1280x480 display, stretched 1.6x both ways. Not overwritten when the caller sets it. */
    setenv("NBT_VID_INSETS", "0,180,0,0", 0);
    /* pad each H.264 access unit to 8 KB with a filler NAL so the decoder's byte buffers fill quickly (input lag) */
    setenv("NBT_AA_PAD", "8192", 0);
    setenv("NBT_CAR_YEAR", "2014", 1);
    setenv("NBT_HU_MODEL", "HU_NBT", 1);
    g_side_env = side_word(getenv("NBT_DRIVE_SIDE"));
    drive_side();
    snprintf(g_dpi_env, sizeof(g_dpi_env), "%s", getenv("NBT_VID_DPI") ? getenv("NBT_VID_DPI") : "");
    /* Android Auto sound in the car (2026-11-18, aa_media_out.hpp): the media channel (9) is offered to the phone, its
     * sound goes into io-amp input input_multich_0, which plays as main source f3, iDrive's Online Entertainment 1
     * (since 2026-12-06, user, OrpheeGT's finding: 8 channels at 44.1 kHz; f6 with input_stereo_1 until then, which cars
     * with rear-seat screens refuse, GitHub issue #73; the car accepted f3 on 2026-11-18). The same for CarPlay
     * (nbt_carplay). nbt_knob treats f3 as the Android Auto audio source (play / NAV in Android Auto switch to it,
     * leaving it pauses the phone) and leaves iDrive's AUX alone; choosing it in iDrive (cars with Online Entertainment
     * coded have its row in Multimedia) brings the picture up (NBT_AUX_OPENS_AA). The file media-jack in
     * the runtime directory brings back the cable setup: no media channel (the phone plays on its own jack), the
     * Android Auto source is AUX (bb) and choosing AUX opens Android Auto, as before. */
    if (access("media-jack", F_OK) != 0) {
        const int f6 = audio_source_f6();   /* Compatibility > Audio source (see audio_source_f6) */
        setenv("NBT_SDR_DROP", "2,4", 1); /* services not offered to the phone (see NBT-AAD sdr_builder) */
        setenv("NBT_AA_MEDIA_OUT", f6 ? "input_stereo_1" : "input_multich_0", 0);
        /* keep channel 8 a GUIDANCE sink (car 2026-11-18: the NBT-AAD SDR builder retypes it to SYSTEM_AUDIO in its
         * Bluetooth audio mode, "nav prompts over Bluetooth"; without Bluetooth audio the phone then spoke the
         * navigation prompts on its own speaker) */
        setenv("NBT_GUIDANCE_BT", "0", 1);
        /* prompts while another source plays: input_stereo_3 over connection b8 (nbt_knob builds it); file prompts-off
         * = only on Android Auto's own source */
        if (access("prompts-off", F_OK) != 0) setenv("NBT_AA_PROMPT_OUT", "input_stereo_3", 0);
        else { unsetenv("NBT_AA_PROMPT_OUT"); setenv("NBT_PROMPT_CONN", "0", 1); }
        setenv("NBT_AUX_SOURCE", f6 ? "f6" : "f3", 0);
        /* With F6 (OE_2), the Multimedia row, MEDIA, and PDC return all go through the plugin / CHmiBestStateService
         * directly; iDrive never picks F6 on its own, so keep NBT_AUX_OPENS_AA=0 on F6 to avoid false front-switches
         * if a MOST C03 confirmation arrives >3 s after our own source request. */
        setenv("NBT_AUX_OPENS_AA", f6 ? "0" : "1", 0);
        printf("[native] audio source %s: %s (package file audio-source%s)\n", f6 ? "F6" : "F3",
               getenv("NBT_AA_MEDIA_OUT"), f6 ? " f6" : ": none, the default");
    } else {
        setenv("NBT_SDR_DROP", "2,4,9", 1);
        unsetenv("NBT_AA_MEDIA_OUT");
        unsetenv("NBT_AA_PROMPT_OUT");
    }
    /* 15 s of silence before the session counts as dead (was 5; car 2026-11-17 and 2026-11-19: sessions ended after 5 s
     * without anything from the phone, while it had not crashed and its USB link stayed up). The phone pings once a
     * second, so silence is never normal; a short stall now freezes the picture instead of ending the session. A real
     * unplug still ends it at once (the USB transfer fails). */
    setenv("NBT_RX_TIMEOUT_S", "15", 1);

    /* ---- mode switches (files in the runtime directory) ---- */
    /* Old experimental mode: if shadow.path names a file under /fs/usb0/, nbt_live_file shadows that file with the live
     * H.264 stream so the STOCK USB video player plays it (experiments/usb-file-overlay). In that mode fifo_http,
     * native_frames and decode_runner are not started. Without shadow.path nothing changes. */
    shadow[0] = 0;
    {
        FILE* f = fopen("shadow.path", "r");
        if (f) {
            if (fgets(shadow, sizeof(shadow), f)) {
                size_t n = strlen(shadow);
                while (n && (shadow[n - 1] == '\n' || shadow[n - 1] == '\r' || shadow[n - 1] == ' '))
                    shadow[--n] = 0;
                if ((strncmp(shadow, "/fs/usb0/", 9) && strncmp(shadow, "/fs/pfs0/", 9)) || n <= 9)
                    shadow[0] = 0;
            }
            fclose(f);
        }
    }
    live = shadow[0] != 0;
    /* Old experimental mode: if wal.args exists, nbt_wal_present (decoded picture as a WAL sprite in front of the HMI,
     * arguments from that file, may be empty) replaces native_frames (experiments/wal-overlay; crashed the car). */
    walargs[0] = 0;
    {
        FILE* f = fopen("wal.args", "r");
        if (f) {
            wal = 1;
            if (fgets(walargs, sizeof(walargs), f)) {
                size_t n = strlen(walargs);
                while (n && (walargs[n - 1] == '\n' || walargs[n - 1] == '\r'))
                    walargs[--n] = 0;
            }
            fclose(f);
        }
    }
    if (wal) {
        wargv[0] = "./nbt_wal_present";
        split(walargs, wargv + 1, 15);
    }
    gate = access("gate.mode", F_OK) == 0;
    /* Hardware video mode (hw.mode, car-proven path 2026-11-07): the decoder renders into the stock video window
     * (decode_runner "screen"), nbt_hwvideo asks VideoApp for the video connection and shows it in front of iDrive.
     * No YUV FIFO, no RGBA conversion, no WAL sprites. Takes precedence over wal.args. */
    hw = access("hw.mode", F_OK) == 0 && access("nbt_hwvideo", X_OK) == 0;
    /* res720 (hardware mode only): the phone sends 1280x720 and draws into rows 0..479 (1280x480, the display shape);
     * the decoder crops these rows. Sharper vertically than 800x300; the capture stays 800x480. */
    res720 = hw && access("res720", F_OK) == 0;
    if (res720) {
        setenv("NBT_VID_RES", "2", 1);
        setenv("NBT_VID_INSETS", "0,240,0,0", 1);
    }
    /* center800 (hardware mode only, wins over res720; user request 2026-11-08): the phone draws the whole 800x480 canvas,
     * shown 1:1 in the middle of the 1280x480 display (black bars of 240 px left and right). No scaling at all: as sharp as
     * the video path allows (the capture is 800x480 anyway), instead of 800x300 stretched 1.6x both ways. */
    center = hw && access("center800", F_OK) == 0;
    /* split800 (user idea 2026-11-08): same 1:1 picture at the LEFT edge (0..799); iDrive stays visible on the right
     * 480 px, exactly where its own split screen (480x480 windows) sits. This is the "16:9" mode of the HMI page. */
    right = hw && !center && access("split800", F_OK) == 0;
    if (right)
        center = 1;
    if (center) {
        res720 = 0;
        setenv("NBT_VID_RES", "1", 1);
        setenv("NBT_VID_INSETS", "0,0,0,0", 1);
    }
    /* anamorph (hardware mode only, user idea 2026-11-08): the phone is told that the pixels are 1.6x wider than tall
     * (VideoConfig pixel_aspect_ratio_e4 = 16000) and draws its whole 800x480 canvas squeezed horizontally; the GPU
     * stretches 800 -> 1280 only horizontally, so the picture fills the display with 480 instead of 300 rows.
     * This is the "wide" mode of the HMI page. */
    ana = hw && !center && access("anamorph", F_OK) == 0;
    if (ana) {
        res720 = 0;
        setenv("NBT_VID_RES", "1", 1);
        setenv("NBT_VID_INSETS", "0,0,0,0", 1);
        setenv("NBT_VID_PAR", "16000", 0);
    }
    /* decoder mode (optional, 2026-11-18): the picture is decoded and shown by nbt_decoder (src/android_auto/decoder:
     * FFmpeg H.264 on the CPU, shown through the car's INvVideo in iDrive's EARLYVIDEO window). Replaces fifo_http +
     * Cinemo (decode_runner) + nbt_hwvideo for each session; the window hides itself while /fs/ram3/nbt-aa-hidden
     * exists. Whole 800x480 canvas: full width (anamorph, stretched to 1280x480) or, with split800, 1:1 in an 800x480
     * window (--size 800x480) so iDrive's split screen stays visible on the right. center800 is not offered here.
     * decoder.60fps: ask the phone for 60 fps (NBT_VID_FPS); the car's stream is set for 60 with and without it. decoder.args: extra
     * arguments for nbt_decoder (one line, after ours). */
    dmode = hw && access("decoder.mode", F_OK) == 0 && access("nbt_decoder", X_OK) == 0;
    /* NBT_AA_BG_FOCUS=1 (decoder mode, user 2026-11-25): while the page is not on screen no video is decoded. Android
     * Auto: the phone gets video focus NATIVE and pauses its video (aa_video_capture.cpp); CarPlay: nbt_carplay drops
     * the frames (cp_screen.c). Back on screen both send a fresh key frame. decoder.bgvideo = keep decoding, as before. */
    if (dmode && access("decoder.bgvideo", F_OK) != 0)
        setenv("NBT_AA_BG_FOCUS", "1", 1);
    else
        unsetenv("NBT_AA_BG_FOCUS");
    /* aa_video_capture.cpp: its keep-alive for a still screen (CP_ALIVE) is for nbt_decoder only */
    if (dmode)
        setenv("NBT_AA_DECODER", "1", 1);
    else
        unsetenv("NBT_AA_DECODER");
    if (dmode) {
        int n = 0;
        const int gsplit = right;
        const int want60 = access("decoder.60fps", F_OK) == 0;
        /* decoder.720 (full screen, default since 2026-11-23: nbt-aa-boot.sh writes it unless $P/decoder.800): the phone draws a 1280x720 canvas with its interface in the top
         * 480 rows (inset 0,240,0,0, as NBT-AAD's own default for this panel) and nbt_decoder shows those rows 1:1:
         * sharp, instead of 800x480 stretched 1.6x horizontally. 2.4x the pixels to decode on the CPU. */
        const int sharp = !gsplit && access("decoder.720", F_OK) == 0;
        g_dmode_sharp = sharp;
        dmode_want60 = want60;
        g_dmode = 1;
        display_trial_check();
        display_size_read();
        /* the layout follows each session only with the car's hardware decoder (layout_session) */
        g_layout_hw = access("decoder.hw", F_OK) == 0 && access("decoder.hwfail", F_OK) != 0;
        center = right = res720 = 0;
        ana = !gsplit && !sharp;
        setenv("NBT_VID_RES", sharp ? "2" : "1", 1);
        if (sharp)
            display_set_aa_insets(0);
        else
            setenv("NBT_VID_INSETS", "0,0,0,0", 1);
        if (gsplit || sharp)
            unsetenv("NBT_VID_PAR");
        else
            setenv("NBT_VID_PAR", "16000", 0);
        if (want60)
            setenv("NBT_VID_FPS", "60", 1);
        ndargv[n++] = "./nbt_decoder";
        ndargv[n++] = "--input";
        ndargv[n++] = "annexb.fifo";
        ndargv[n++] = "--ready";
        ndargv[n++] = "http.ready";
        if (gsplit) {
            ndargv[n++] = "--size";
            ndargv[n++] = "800x480";
        } else if (g_disp_w != 1280 || g_disp_h != 480) {
            ndargv[n++] = "--size";
            ndargv[n++] = g_disp_size_arg;
        }
        if (sharp) {
            ndargv[n++] = "--rows";
            ndargv[n++] = g_disp_rows_arg;
        }
        /* decoder.hw (test 2026-11-22): the car's own hardware H.264 decoder; decoder.hwfail (written by nbt_decoder
         * when it gave up on it) turns it off until the next boot */
        if (access("decoder.hw", F_OK) == 0) {
            if (access("decoder.hwfail", F_OK) == 0)
                printf("[native] decoder.hw: off until the next boot (decoder.hwfail)\n");
            else
                ndargv[n++] = "--hw";
        }
        ndargv[n] = 0;
        {
            FILE* f = fopen("decoder.args", "r");
            if (f) {
                if (fgets(ndecargs, sizeof(ndecargs), f)) {
                    size_t k = strlen(ndecargs);
                    while (k && (ndecargs[k - 1] == '\n' || ndecargs[k - 1] == '\r'))
                        ndecargs[--k] = 0;
                    split(ndecargs, ndargv + n, 24 - n);
                }
                fclose(f);
            }
        }
    }

    keep_decoder(&ndec, ndargv, dmode);
    g_reboot = access("reboot.required", F_OK) == 0;   /* RAM: until the next boot */

    g_carplay = dmode && access("nbt_carplay", X_OK) == 0 && access("carplay.off", F_OK) != 0;
    if (g_carplay)
        printf("[native] CarPlay mode: an iPhone starts nbt_carplay\n");
    g_local_wifi = g_carplay && access("nbt_wifi", X_OK) == 0 && access("nbt_iapgate", X_OK) == 0 &&
                   access("nbt_btlink", X_OK) == 0;
    if (g_local_wifi)
        printf("[native] local wireless mode: while a phone is ticked for wireless, a USB Wi-Fi stick %04x:%04x, %04x, %04x "
               "%04x or %04x, else the head unit's own Wi-Fi module, starts nbt_wifi (when no phone of ours and no board are "
               "plugged in)\n", USB_VENDOR_TPLINK, WIFI_STICK_PRODUCT, WIFI_STICK_T2U_V3, WIFI_STICK_T2U_PLUS,
               WIFI_STICK_PRODUCT2, WIFI_STICK_T3U_NANO);
    unlink(WIFI_SOCKET);
    unlink(NBT_AA_PHONE);

    /* ---- processes that run for the whole service life ---- */
    if (live) {
        char* args[] = {"./nbt_live_file", "--path", shadow, "--fifo", "annexb.fifo", "--ready", "http.ready",
                        "--seconds", "0", 0};
        unlink("http.ready");
        http = spawn(args, 0, "live_file.log");
        {
            long long limit = ms() + 5000;
            while (!stopping && access("http.ready", F_OK) && alive(&http) && ms() < limit)
                usleep(100000);
        }
        if (access("http.ready", F_OK) || !alive(&http))
            goto done;
    }
    {
        char* args[] = {"./accessory_window", "--owned-window", 0};
        lease = spawn(args, 0, "window.log");
    }
    usleep(500000);
    if (!alive(&lease))
        goto done;
    /* Optional iDrive controller (nbt_knob present): observe-only MOST client, writes key lines into input.fifo, which the
     * live AA session (oneplus_native --capture-video) reads. Runs for the whole service life, independent of sessions.
     * nbt_knob needs /opt/sys/lib (libsys_dsi_colibry.so.3 and its dependencies; car 2026-11-07: "Library cannot be found"
     * with the Cinemo library path), so it gets its own library path for the fork. */
    unlink("/fs/ram3/nbt-aa-bt-off");   /* no CarPlay session yet (see nbt_knob's Bluetooth audio) */
    unlink("/fs/ram3/nbt-cp-bt-wait");   /* nbt_carplay waits for no iPhone yet (nbt_knob connects it) */
    unlink(NBT_CP_SESSION);
    unlink("/fs/ram3/nbt-aa-phonecall");   /* no call on the iPhone yet (cp_iap2.c, nbt_knob) */
    if (!access("nbt_knob", X_OK) && (!mkfifo("input.fifo", 0600) || errno == EEXIST)) {
        char* args[] = {"./nbt_knob", 0};
        /* steering-wheel voice button: a long press starts the Google Assistant while Android Auto is on screen (the
         * car's microphone goes to the phone, aa_mic); a short press stays with BMW's voice control.
         * NBT_PTT_ASSISTANT=0 leaves the long press to iDrive too. */
        setenv("NBT_PTT_ASSISTANT", "1", 0);
        setenv("LD_LIBRARY_PATH", SYSTEM_LIBRARY_PATH, 1);
        knob = spawn(args, 0, "knob.log");
        setenv("LD_LIBRARY_PATH", CINEMO_LIBRARY_PATH, 1);
    }
    /* Start nbt_btlink early in passive mode so AAW UUID is registered in WICOME SDP as soon as BT boots
     * (even before HMIReady, or while on USB), preventing Samsung/One UI SDP cache misses. */
    unlink(NBT_BTLINK_ACTIVE);
    btlink_up();

    /* decoder mode at boot (car 2026-11-18): with the phone already plugged in, nbt_decoder started ~19 s after boot
     * (our plugin starts the service as soon as iDrive loads it) showed its first pictures from 23 s on, and from
     * ~26 s every upload waited 3 s (VideoFrame 0x800f0053) for good. At 26 s iDrive logs "MARKER HMIReady" and its
     * navigation guidance viewer attaches its views; started after that (phone plugged in later) it works. So right
     * after boot the phone is not touched until "MARKER HMIReady" is in the system log, plus decoder.delay seconds
     * (default 2). Later starts (mode change, service restart) do not wait: after 90 s of uptime the check is
     * skipped, and the wait ends at 60 s of uptime at the latest. An iPhone is the exception (2026-12-14): the
     * USB part of its start, which shows no picture, runs during this wait (nbt_carplay --hold). So does the Wi-Fi
     * stick's (2026-12-22): it takes 8 s to its access point, and gives a phone that joins its address by itself. */
    if (dmode && ms() < 90000) {
        long grace = 2;
        unsigned polls = 0;
        FILE* f = fopen("decoder.delay", "r");
        if (f) {
            long v;
            if (fscanf(f, "%ld", &v) == 1 && v >= 0 && v <= 60)
                grace = v;
            fclose(f);
        }
        while (!stopping && ms() < 60000 && system("sloginfo 2>/dev/null | grep -q 'MARKER HMIReady'") != 0) {
            report("waiting_for_hmi", session);
            /* an iPhone plugged in (most boots): its USB part now (mode switch, the car's iPod handlers, NCM), the
             * rest held until nbt_decoder runs below; looked for every 2 s, once per service start (find_phone: only
             * one ticked for USB) */
            if (g_carplay && !session && !gate && polls++ % 4 == 0) {
                type = find_phone(&bus, &device);
                if (type == PHONE_CARPLAY) {
                    unlink(CARPLAY_HOLD);
                    carplay = carplay_spawn(0, g_dmode_sharp, dmode_want60, ++session, CARPLAY_HOLD);
                } else if (g_local_wifi && g_stick_present && local_source(type))
                    nbt_wifi_up(&wifi);
            }
            usleep(500000);
        }
        {
            const int seen = ms() < 60000;   /* the wait above ended by HMIReady, not by its cap */
            long long until = ms() + grace * 1000;
            while (!stopping && ms() < until)
                usleep(100000);
            logt("iDrive ready (%s + %ld s): phones from now on\n", seen ? "HMIReady" : "no HMIReady by 60 s", grace);
        }
    }
    /* iDrive is ready (user 2026-12-11, the stability notice): from now on nbt_decoder may set up its car stream
     * without a phone (hmi.ready, in this RAM folder for the rest of the boot). While a new version is being checked
     * (/fs/ram3/nbt-aa-notice, written by the plugin for its first 2 minutes) nbt_decoder starts now instead of with
     * the first phone: its boot picture sets up the stream, so the notice shows over iDrive too (nbt_decoder.c, "the
     * stability notice"). Otherwise (a proven version) nothing here: it starts with the first session, as before. */
    if (dmode && !stopping && access("/fs/ram3/nbt-aa-notice", F_OK) == 0) {
        const int fd = open("hmi.ready", O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd >= 0)
            close(fd);
        printf("[native] a new version is being checked: nbt_decoder now, for the notice over iDrive\n");
        if (!decoder_ready(&ndec, ndargv, 0))
            printf("[native] nbt_decoder not ready after its start: again with the first session\n");
    }

    /* ---- one Android Auto session per loop pass ---- */
    int mirror_relay = 0, mirror_top_was = 0;
    long long mirror_grace_until = 0;
    while (!stopping && alive(&lease)) {
        const int held = alive(&carplay) && !mirror_relay;   /* started while iDrive booted, waiting for CARPLAY_HOLD: that iPhone */
        if (display_trial_check()) {
            unlink(DISPLAY_RELOAD);
            display_size_read();
        }
        if (mirror_active()) {
            if (held)
                end(&carplay);
            if (car_off()) {
                if (mirror_relay) {
                    end(&carplay);
                    mirror_relay = 0;
                }
                mirror_top_was = 0;
                unlink(NBT_MIRROR_ACTIVE);
                unlink(NBT_MIRROR_READY);
                local_wifi_down(&wifi, &iapgate, "the car was switched off");
                usleep(250000);
                continue;
            }
            btlink_up();
            unlink(NBT_AA_PHONE);
            if (alive(&wifi) || (g_local_wifi && local_source(find_phone(&bus, &device)))) {
                nbt_wifi_up(&wifi);
                if (g_local_wifi && !alive(&carplay)) {
                    char* rargs[] = {"./nbt_carplay", "--wireless-local", "--fifo", "none", "--no-audio", 0};
                    setenv("LD_LIBRARY_PATH", SYSTEM_LIBRARY_PATH, 1);
                    carplay = spawn(rargs, 0, "carplay-mirror.log");
                    setenv("LD_LIBRARY_PATH", CINEMO_LIBRARY_PATH, 1);
                    mirror_relay = 1;
                    printf("[native] screen mirror: started nbt_carplay --fifo none as 192.168.105.1 Wi-Fi relay\n");
                }
            }
            if (dmode && decoder_ready(&ndec, ndargv, session)) {
                const int rfd = open(NBT_MIRROR_READY, O_WRONLY | O_CREAT | O_TRUNC, 0644);
                if (rfd >= 0)
                    close(rfd);
            }
            g_phone_present = 1;
            g_phone_kind = 1;
            if (!mirror_top_was) {
                mirror_top_was = 1;
                report("running", session);
                step("ready");
            } else {
                keep_reported(session);
            }
            usleep(250000);
            continue;
        }
        mirror_top_was = 0;
        if (mirror_relay) {
            end(&carplay);
            mirror_relay = 0;
        }
        unlink(NBT_MIRROR_READY);
        if (ms() >= mirror_grace_until) {
            mirror_grace_until = 0;
        } else {
            unlink(NBT_AA_PHONE);
        }
        btlink_up();
        /* Optional HMI gate (file gate.mode in the runtime directory): the phone is only touched after the Android Auto
         * page in the HMI was opened, which creates /fs/ram3/nbt-aa-request (see src/idrive/aa_entry_plugin.cpp). */
        if (gate && access(HMI_REQUEST_FILE, F_OK)) {
            find_phone(&bus, &device);
            report("waiting_for_hmi", session);
            sleep(1);
            continue;
        }
        type = held ? PHONE_CARPLAY : find_phone(&bus, &device);
        /* Local wireless mode: the stick or the own module, and no phone or board (which come first) */
        if (g_local_wifi && local_source(type)) {
            const int onboard = g_onboard;
            const int wifi_aa = ms() >= mirror_grace_until && access(NBT_AA_PHONE, F_OK) == 0;   /* else nbt_carplay, which waits */
            int aa_came = 0, waited = 0;   /* waited: nbt_carplay has said that it waits */
            sess_bt[0] = '\0';
            if (wifi_aa) {   /* whose phone (nbt_btlink): before oneplus_native removes the file */
                FILE* pf = fopen(NBT_AA_PHONE, "r");
                char first[8];
                if (pf) {
                    if (!fgets(first, sizeof(first), pf) || !fgets(sess_bt, sizeof(sess_bt), pf))
                        sess_bt[0] = '\0';
                    fclose(pf);
                    sess_bt[strcspn(sess_bt, "\r\n")] = '\0';
                    if (strlen(sess_bt) != 12)
                        sess_bt[0] = '\0';
                }
            }
            char* args[14];
            int na = 0;
            char logname[40];
            long long next_poll;
            absent_since = 0;
            attempts = 0;
            g_phone_present = 1;   /* the page shows the session as for the board */
            g_phone_kind = wifi_aa ? 1 : 0;   /* no phone yet: the loop below says when it is an iPhone */
            local_wifi_up(&wifi, &iapgate);
            ++session;
            report("starting_decoder", session);
            step("Wireless: starting the picture decoder");
            if (!decoder_ready(&ndec, ndargv, session)) {
                display_revert_safe();
                report("connecting", session);
                sleep(2);
                continue;
            }
            unlink("/fs/ram3/nbt-aa-media");
            unlink("/fs/ram3/nbt-aa-nowplaying");
            drive_side();
            display_size_read();
            if (wifi_aa) {
                interface_dpi();
                pad_cursor();
                if (dmode && g_dmode_sharp)
                    display_set_aa_insets(access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/mini-screen", F_OK) == 0);
                snprintf(logname, sizeof(logname), "capture-%u.log", session % LOG_SESSIONS);
                args[na++] = "./oneplus_native";
                args[na++] = "--wireless-local";
                args[na] = 0;
                step("Wireless: Android phone found, starting Android Auto");
                phone_key(sess_bt);
                capture = spawn(args, 0, logname);
                report("running", session);
                next_poll = ms() + 2000;
                int mirror_yield = 0;
                while (!stopping && alive(&capture) && alive(&ndec)) {
                    usleep(200000);
                    if (display_trial_check()) {
                        printf("[native] display: resolution changed, restarting local wireless AA session %u\n", session);
                        break;
                    }
                    if (mirror_active()) {
                        printf("[native] screen mirror started: yielding local wireless AA session %u\n", session);
                        mirror_yield = 1;
                        mirror_grace_until = ms() + 8000;
                        unlink(NBT_AA_PHONE);
                        break;
                    }
                    if (sess_bt[0] && !nbt_bt_on(NBT_BT_DIR, sess_bt)) {
                        printf("[native] the phone was unticked for wireless: session %u ended\n", session);
                        break;
                    }
                    if (aa_phone_age() > AA_PHONE_S) {   /* gone once it came */
                        printf("[native] local wireless AA: the phone did not come within %d s: session %u ended\n",
                               AA_PHONE_S, session);
                        break;
                    }
                    if (ms() >= next_poll) {
                        int b2 = -1, d2 = -1;
                        const int t2 = find_phone(&b2, &d2);
                        next_poll = ms() + 2000;
                        if (!local_source(t2) || g_onboard != onboard) {
                            printf("[native] local wireless AA: session %u ended\n", session);
                            break;
                        }
                        g_phone_present = 1;
                        g_phone_kind = 1;
                        local_wifi_up(&wifi, &iapgate);
                    }
                    keep_reported(session);
                }
                report("draining", session);
                end(&capture);
                unlink(NBT_AA_PHONE);
                if (!stopping && !mirror_yield && !mirror_active())
                    sleep(2);
                continue;
            }
            snprintf(logname, sizeof(logname), "carplay-%u.log", session % LOG_SESSIONS);
            args[na++] = "./nbt_carplay";
            args[na++] = "--wireless-local";   /* waits for nbt_wifi's access point and the iPhone, one session per run */
            if (!g_dmode_sharp) {
                args[na++] = "--size";
                args[na++] = "800x480";
            } else if (g_disp_custom) {
                args[na++] = "--size";
                args[na++] = g_disp_size_arg;
                args[na++] = "--phys";
                args[na++] = g_disp_phys_arg;
            }
            if (!dmode_want60) {
                args[na++] = "--fps";
                args[na++] = "30";
            }
            args[na] = 0;
            setenv("LD_LIBRARY_PATH", SYSTEM_LIBRARY_PATH, 1);
            step("Wireless: starting CarPlay");
            carplay = spawn(args, 0, logname);
            setenv("LD_LIBRARY_PATH", CINEMO_LIBRARY_PATH, 1);
            next_poll = ms() + 2000;
            int mirror_was = 0;
            while (!stopping && alive(&carplay) && alive(&ndec)) {
                usleep(200000);
                if (!mirror_active() && display_trial_check()) {
                    printf("[native] display: resolution changed, restarting local wireless CarPlay session %u\n", session);
                    break;
                }
                if (mirror_active()) {
                    if (access(NBT_CP_SESSION, F_OK) == 0) {
                        printf("[native] screen mirror started: yielding local wireless CarPlay session %u\n", session);
                        break;
                    }
                    if (car_off()) {
                        unlink(NBT_MIRROR_ACTIVE);
                        unlink(NBT_MIRROR_READY);
                        break;
                    }
                    btlink_up();
                    unlink(NBT_AA_PHONE);
                    if (dmode && decoder_ready(&ndec, ndargv, session)) {
                        const int rfd = open(NBT_MIRROR_READY, O_WRONLY | O_CREAT | O_TRUNC, 0644);
                        if (rfd >= 0)
                            close(rfd);
                    }
                    g_phone_present = 1;
                    g_phone_kind = 1;
                    if (!mirror_was) {
                        printf("[native] screen mirror active: keeping nbt_carplay alive as 192.168.105.1 Wi-Fi relay (session %u)\n", session);
                        mirror_was = 1;
                        mirror_grace_until = 0;
                        report("running", session);
                        step("ready");
                    } else {
                        keep_reported(session);
                    }
                    continue;
                }
                if (mirror_was) {
                    mirror_was = 0;
                    unlink(NBT_MIRROR_READY);
                    btlink_up();
                    printf("[native] screen mirror ended: resuming wireless wait (session %u)\n", session);
                }
                if (mirror_grace_until && ms() >= mirror_grace_until) {
                    mirror_grace_until = 0;
                    btlink_up();
                }
                if (ms() >= mirror_grace_until && access(NBT_AA_PHONE, F_OK) == 0) {   /* nbt_btlink makes it only while nbt_carplay waits */
                    printf("[native] local wireless: a phone asked for Android Auto: it instead of CarPlay\n");
                    aa_came = 1;
                    break;
                }
                if (ms() >= next_poll) {   /* the stick still there, nothing that comes first plugged in */
                    int b2 = -1, d2 = -1;
                    const int t2 = find_phone(&b2, &d2);
                    next_poll = ms() + 2000;
                    if (!local_source(t2) || g_onboard != onboard) {
                        printf("[native] local wireless: %s: session %u ended\n",
                               wireless_off()         ? "no phone is ticked for wireless any more"
                               : t2 || g_phone_present ? "a phone or the bridge board was plugged in"
                               : g_onboard != onboard ? "a Wi-Fi stick was plugged in"
                               : car_off()            ? "the car was switched off"
                               : onboard              ? "the own Wi-Fi module was switched off"
                                                      : "the Wi-Fi stick was unplugged",
                               session);
                        break;
                    }
                    g_phone_present = 1;
                    local_wifi_up(&wifi, &iapgate);   /* one that ended: again */
                }
                {   /* nbt_carplay waits for whichever phone comes: "CarPlay / Android Auto" until an iPhone is there. One
                     * whose Bluetooth is up already ends the wait in 10 ms, unseen here: its session says it (480) */
                    const int waits = access(NBT_CP_BT_WAIT, F_OK) == 0;
                    const int kind = (!waits && waited) || access(NBT_CP_SESSION, F_OK) == 0 ? 2 : 0;
                    waited |= waits;
                    if (kind != g_phone_kind) {
                        g_phone_kind = kind;
                        report(g_last_state, session);
                    }
                }
                keep_wireless(session);
            }
            report("draining", session);
            end(&carplay);
            unlink("/fs/ram3/nbt-aa-bt-off");
            unlink("/fs/ram3/nbt-cp-bt-wait");
            unlink("/fs/ram3/nbt-aa-phonecall");
            /* aa_came: the phone is already on its way to our Wi-Fi; an iPhone's session is over: it may come back at once */
            if (unlink(NBT_CP_SESSION) && !stopping && !aa_came && !mirror_active())
                sleep(2);
            continue;
        }
        /* any other mode (or none): the local wireless programs go (the stick unplugged, or something that comes
         * first is there) */
        if (g_local_wifi && g_stick_present && type == PHONE_CARPLAY && !wireless_off()) {
            local_wifi_wired(&wifi, &iapgate);
            if (alive(&wifi)) {   /* its access point up before nbt_carplay reads it (it takes about 3 s) */
                long long until = ms() + 6000;
                while (!stopping && access("/fs/ram3/nbt-wifi-ap", F_OK) && ms() < until)
                    usleep(200000);
            }
        } else
            local_wifi_down(&wifi, &iapgate, wireless_off()            ? "no phone is ticked for wireless"
                                                 : type || g_phone_present ? "a phone or the bridge board comes first"
                                                 : car_off()               ? "the car was switched off"
                                                                           : "no Wi-Fi stick");
        if (!type) {
            attempts = 0;
            busy_tries = 0;
            busy_bus = busy_dev = -1;
            /* gone for more than 10 s: really unplugged (a USB reset of ours only makes it vanish for a moment) */
            if (!absent_since)
                absent_since = ms();
            if (ms() - absent_since > 10000) {
                resets = 0;
                carplay_failures = 0;   /* unplugged: the next iPhone starts with all its tries */
                /* gate.mode: the press on "Use ..." was for that phone; the next one waits for another */
                if (gate && unlink(HMI_REQUEST_FILE) == 0)
                    printf("[native] phone gone: the HMI request is used up\n");
            }
            report(g_phone_present ? "several_devices"
                   : g_unticked_usb ? "usb_not_enabled"
                   : (g_local_wifi && g_stick_present && wireless_off()) ? "wifi_not_enabled"
                   : "waiting_for_phone", session);
            sleep(1);
            continue;
        }
        absent_since = 0;
        /* An iPhone (CarPlay mode): nbt_carplay does everything itself (USB configuration, pairing, iAP2, AirPlay)
         * and writes the picture into annexb.fifo for nbt_decoder, as oneplus_native does; it ends when the iPhone is
         * unplugged or the session fails. A short run: USB reset and again, later each time (see CARPLAY_TRIES). */
        if (type == PHONE_CARPLAY || type == PHONE_BRIDGE) {
            long long began;
            if (!held)
                ++session;
            report("starting_decoder", session);
            step(type == PHONE_BRIDGE ? "Wireless: starting the picture decoder"
                                      : "iPhone found: starting the picture decoder");
            if (!decoder_ready(&ndec, ndargv, session)) {
                display_revert_safe();
                end(&carplay);
                report("connecting", session);
                sleep(2);
                continue;
            }
            if (held) {
                const int fd = open(CARPLAY_HOLD, O_WRONLY | O_CREAT | O_TRUNC, 0644);
                if (fd >= 0)
                    close(fd);
                logt("the held CarPlay start goes on\n");
            } else
                carplay = carplay_spawn(type == PHONE_BRIDGE, g_dmode_sharp, dmode_want60, session, 0);
            if (type == PHONE_CARPLAY)
                report("running", session);
            began = ms();
            snprintf(sess_usb, sizeof(sess_usb), "%s", type == PHONE_CARPLAY ? found_id : "");
            unticked = 0;
            int disp_reload = 0;
            while (!stopping && alive(&carplay) && alive(&ndec)) {
                usleep(200000);
                if (display_trial_check()) {
                    printf("[native] display: resolution changed, restarting CarPlay session %u\n", session);
                    disp_reload = 1;
                    break;
                }
                if (mirror_active()) {
                    printf("[native] screen mirror started: yielding CarPlay session %u\n", session);
                    break;
                }
                btlink_up();
                car_off();   /* the key on and off again within this session: known once the cable is out */
                if (type == PHONE_BRIDGE)
                    keep_wireless(session);
                else
                    keep_reported(session);
                if (sess_usb[0] && !nbt_usb_on(NBT_USB_DIR, sess_usb)) {
                    unticked = 1;
                    break;
                }
            }
            report("draining", session);
            end(&carplay);
            unlink("/fs/ram3/nbt-aa-bt-off");   /* nbt_knob: the NBT's Bluetooth audio for this iPhone back on */
            unlink("/fs/ram3/nbt-cp-bt-wait");
            unlink(NBT_CP_SESSION);
            unlink("/fs/ram3/nbt-aa-phonecall");
            if (type == PHONE_BRIDGE) {
                if (!stopping)
                    sleep(2);
                continue;
            }
            /* unticked in Settings > Connections > USB during its session: the session is over and the iPhone gets
             * the USB reset, so it comes back as the car's (its CarPlay configuration was ours) */
            if (unticked) {
                int b2 = -1, d2 = -1;
                find_phone(&b2, &d2);
                printf("[native] the iPhone was unticked for USB: session %u ended%s\n", session,
                       scan_find(sess_usb, &b2, &d2) ? ", USB reset: the car has it now" : "");
                if (scan_find(sess_usb, &b2, &d2))
                    reset_phone(b2, d2, PHONE_CARPLAY, -1);
                carplay_failures = 0;
                if (!stopping)
                    sleep(2);
                continue;
            }
            if (disp_reload) {
                carplay_failures = 0;
                if (!stopping)
                    sleep(1);
                continue;
            }
            if (ms() - began >= 60000)
                carplay_failures = 0;
            else if (++carplay_failures >= CARPLAY_TRIES) {
                printf("[native] nbt_carplay ended early %d times: the iPhone is left alone until it is unplugged\n",
                       carplay_failures);
                if (find_phone(&bus, &device) == PHONE_CARPLAY)   /* its address after the CarPlay re-connect */
                    ignore_dev(bus, device, found_v, found_p);
                carplay_failures = 0;
            } else if (!stopping) {
                const int wait_s = carplay_retry_s(carplay_failures);
                int t;
                if (find_phone(&bus, &device) == PHONE_CARPLAY) {
                    printf("[native] nbt_carplay ended early (%d of %d): USB reset of the iPhone (bus %d device %d), "
                           "again in %d s\n", carplay_failures, CARPLAY_TRIES, bus, device, wait_s);
                    reset_phone(bus, device, PHONE_CARPLAY, -1);
                } else
                    printf("[native] nbt_carplay ended early (%d of %d): again in %d s\n", carplay_failures,
                           CARPLAY_TRIES, wait_s);
                for (t = 0; t < wait_s && !stopping; ++t)
                    sleep(1);
                continue;
            }
            if (!stopping)
                sleep(2);
            continue;
        }
        /* The last attempt failed (user 2026-11-12: after "Restart Android Auto" the phone often did not come back until
         * it was replugged): reset its USB port, the software version of pulling the cable, and try again. "Reconnect the
         * phone" only after 3 resets in a row; a real unplug (> 10 s) or a good session starts the count again. */
        if (attempts > 0) {
            if (resets >= 3) {
                report("replug_required", session);
                sleep(2);
                continue;
            }
            ++resets;
            report("connecting", session);
            reset_phone(bus, device, type, resets);
            attempts = 0;
            sleep(3);
            continue;
        }

        /* step 2: switch a normal-mode phone to accessory mode; it then reappears as 18d1:2d00/2d01 */
        if (type == PHONE_NORMAL) {
            Child sw;
            char* args[] = {"./oneplus_native", "--switch-aa", bus_text, device_text, 0};
            char id[16];
            report("connecting", session);
            step("Android phone found: switching to Android Auto");
            snprintf(id, sizeof(id), "%04x:%04x", found_v, found_p);
            setenv("NBT_PHONE_ID", id, 1);
            snprintf(bus_text, sizeof(bus_text), "%d", bus);
            snprintf(device_text, sizeof(device_text), "%d", device);
            sw = spawn(args, 0, "switch.log");
            while (!stopping && alive(&sw))
                usleep(100000);
            end(&sw);
            if (stopping)
                break;
            /* no AOA answer: distinguish EBUSY (pre-boot OEM handler holding the port) from non-Android devices */
            if (!log_has("switch.log", "AOA_PROTOCOL_OK")) {
                char busy_tok[40];
                snprintf(busy_tok, sizeof(busy_tok), "AOA_ATTACH_FAILED code=%d", EBUSY);
                if (log_has("switch.log", busy_tok)) {
                    if (bus != busy_bus || device != busy_dev) {
                        busy_bus = bus;
                        busy_dev = device;
                        busy_tries = 0;
                    }
                    if (++busy_tries <= 3) {
                        int released = end_android_usb_handlers(bus, device);
                        logt("AOA switch busy (%d of 3, bus %d device %d, released %d handler(s)): retrying\n",
                             busy_tries, bus, device, released);
                        usleep(300000);
                        continue;
                    }
                    logt("AOA switch still busy after 3 tries (bus %d device %d): replug required\n", bus, device);
                    ignore_dev(bus, device, found_v, found_p);
                    report("replug_required", session);
                    busy_tries = 0;
                    busy_bus = busy_dev = -1;
                    sleep(1);
                    continue;
                }
                ignore_dev(bus, device, found_v, found_p);
                report("unsupported_device", session);
                busy_tries = 0;
                busy_bus = busy_dev = -1;
                sleep(1);
                continue;
            }
            busy_tries = 0;
            busy_bus = busy_dev = -1;
            sleep(1);
            if (find_phone(&bus, &device) != PHONE_ACCESSORY) {
                ++attempts;
                continue;
            }
        }

        /* step 3: the video chain for this session */
        report("connecting", session);
        ++attempts;
        ++session;
        sess_bus = bus;
        sess_device = device;
        snprintf(sess_usb, sizeof(sess_usb), "%s", found_id);
        unticked = 0;
        report("starting_decoder", session);
        step("Android Auto: starting the picture decoder");
        drain(guard);
        /* no leftover client of the shared io-nme from an earlier, abruptly ended session (only our own NmeCmdLine copy
         * exists: the stock player works through mme/io-media-cinemo, never NmeCmdLine). Not in decoder mode: nothing
         * starts NmeCmdLine there (decode_runner, below, is not run) and nbt_decoder does not use io-nme (0.5 s) */
        if (hw && !dmode) {
            int r = system("slay -f -Q -s TERM NmeCmdLine >/dev/null 2>&1");
            (void)r;
            usleep(500000);
            r = system("slay -f -Q -s KILL NmeCmdLine >/dev/null 2>&1");
            (void)r;
        }
        if (found_aoa == AOA_PRODUCT_ACCESSORY_ADB)
            setenv("NBT_AOA_PRODUCT", "2d01", 1);
        else
            unsetenv("NBT_AOA_PRODUCT");
        if (dmode) {
            /* nbt_decoder reads the FIFO itself and creates http.ready when it waits for a writer. It is started once
             * and kept for the following sessions (a closed FIFO only ends that session's stream): car
             * 2026-11-18/19, starting and killing it for every session froze the whole iDrive display when the phone
             * was plugged in again (once "NO SIGNAL" and an iDrive restart). Started again only if it ended. */
            if (!decoder_ready(&ndec, ndargv, session))
                display_revert_safe();
        } else if (!live) {
            unlink("http.ready");
            {
                char* args[] = {"./fifo_http", "annexb.fifo", "http.ready", 0};
                http = spawn(args, 0, 0);
            }
            if (hw) {
                /* hardware mode: nothing between decoder and screen */
            } else if (wal)
                frames = spawn(wargv, "raw.fifo", "present.log");
            else {
                char* args[] = {"./native_frames", "--seconds", "0", "--fps", "3", 0};
                frames = spawn(args, "raw.fifo", "frames.log");
            }
            {
                char* args[] = {"./decode_runner", "0", RUNTIME_DIR "/NmeCmdLine", "http://127.0.0.1:18765/live.h264",
                                hw ? ((center || ana) ? "screencenter" : res720 ? "screen720" : "screen")
                                   : RUNTIME_DIR "/raw.fifo",
                                0};
                char decname[40];
                snprintf(decname, sizeof(decname), "decoder-%u.log", session % LOG_SESSIONS);
                decoder = spawn(args, 0, decname);
            }
            /* wait up to 10 s until the player is connected to fifo_http */
            {
                long long limit = ms() + 10000;
                while (!stopping && access("http.ready", F_OK) && alive(&http) && alive(&decoder) && ms() < limit)
                    usleep(100000);
            }
            /* the decoder already crops to the content rows (-vr), so the window is the plain 800x480 output;
             * viewport x,y,w,h on the 1280x480 display: centred (240,0) or left edge (0,0, iDrive stays visible) */
            if (hw && !stopping) {
                char* args[] = {"./nbt_hwvideo", "--rows", "480", center ? "--viewport" : 0,
                                right ? "0,0,800,480" : "240,0,800,480", right ? "--keep-hmi" : 0, 0};
                char hwname[40];
                snprintf(hwname, sizeof(hwname), "hwvideo-%u.log", session % LOG_SESSIONS);
                setenv("LD_LIBRARY_PATH", SYSTEM_LIBRARY_PATH, 1);
                hwv = spawn(args, 0, hwname);
                setenv("LD_LIBRARY_PATH", CINEMO_LIBRARY_PATH, 1);
            }
        }

        /* step 4: the Android Auto session itself (old live mode: nbt_live_file, kept in 'http', runs all the time) */
        if (!stopping && (dmode ? (!access("http.ready", F_OK) && alive(&ndec))
                              : live ? alive(&http) : (!access("http.ready", F_OK) && alive(&decoder) && alive(&http)))) {
            char* args[] = {"./oneplus_native", "--capture-video", bus_text, device_text, 0};
            snprintf(bus_text, sizeof(bus_text), "%d", bus);
            snprintf(device_text, sizeof(device_text), "%d", device);
            {
                char capname[40];
                snprintf(capname, sizeof(capname), "capture-%u.log", session % LOG_SESSIONS);
                unlink("/fs/ram3/nbt-aa-media"); /* the phone's media state, written anew by this session */
                unlink("/fs/ram3/nbt-aa-nowplaying"); /* its title, likewise (patches/nbt-aad-aa_session-media-title) */
                unlink(RECONNECT_FILE);   /* first: a change after this goes with a new request */
                interface_dpi();
                pad_cursor();
                drive_side();
                display_size_read();
                if (dmode && g_dmode_sharp)   /* "Enable MINI screen": 40 px side insets (1200x480), per session */
                    display_set_aa_insets(access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/mini-screen", F_OK) == 0);
                step("Android Auto: connecting");   /* oneplus_native goes on (aa_video_capture.cpp, the core) */
                phone_key(sess_usb);
                capture = spawn(args, 0, capname);
            }
            report("running", session);
            {
                long long began = ms();
                reconnect = 0;
                while (!stopping && alive(&capture) && (dmode ? alive(&ndec) : alive(&http)) &&
                       (live || dmode || (alive(&decoder) && (hw || alive(&frames))))) {
                    usleep(200000);
                    if (display_trial_check()) {
                        reconnect = 1;
                        printf("[native] display: resolution changed, reconnecting wired AA session %u\n", session);
                        break;
                    }
                    if (mirror_active()) {
                        printf("[native] screen mirror started: yielding wired AA session %u\n", session);
                        break;
                    }
                    btlink_up();
                    car_off();   /* as above */
                    keep_reported(session);
                    if (sess_usb[0] && !nbt_usb_on(NBT_USB_DIR, sess_usb)) {
                        unticked = 1;
                        break;
                    }
                    if (access(RECONNECT_FILE, F_OK) == 0) {
                        unlink(RECONNECT_FILE);
                        reconnect = 1;
                        printf("[native] a new DPI for session %u: it ends, the phone connects again\n", session);
                        break;
                    }
                }
                /* a session that ran for a minute was a good one: its end is not a failed attempt (review 2026-11-09:
                 * the counter was only reset by unplugging, so the third normal session end of a drive showed
                 * "replug the phone") */
                if (ms() - began >= 60000)
                    attempts = resets = 0;
            }
        }

        /* step 5: tear the chain down (video window first, so iDrive is visible again) */
        report("draining", session);
        end(&hwv);
        if (center)
            hmi_visible();
        end(&capture);
        if (!live)
            end(&http);
        {
            long long limit = ms() + 3000;
            while (alive(&decoder) && ms() < limit)
                usleep(20000);
        }
        end(&decoder);
        {
            long long limit = ms() + 2000;
            while (alive(&frames) && ms() < limit)
                usleep(20000);
        }
        end(&frames);
        drain(guard);
        if (!live && !dmode)
            unlink("http.ready");
        /* Clear only the FIFO bytes left by this completed session (live mode: nbt_live_file owns the FIFO reader;
         * decoder mode: nbt_decoder keeps reading it). */
        if (!live && !dmode) {
            int fd = open("annexb.fifo", O_RDONLY | O_NONBLOCK);
            if (fd >= 0) {
                drain(fd);
                close(fd);
            }
        }
        /* unticked in Settings > Connections > USB during its session: over, and the phone (still in accessory mode)
         * gets the USB reset: it comes back in its normal mode, which nothing of ours touches any more */
        if (unticked) {
            int b2 = -1, d2 = -1;
            unticked = 0;
            reconnect = 0;
            attempts = resets = 0;
            find_phone(&b2, &d2);
            printf("[native] the phone was unticked for USB: session %u ended%s\n", session,
                   scan_find(sess_usb, &b2, &d2) ? ", USB reset: back to its normal mode" : "");
            if (scan_find(sess_usb, &b2, &d2))
                reset_phone(b2, d2, PHONE_ACCESSORY, 0);
        }
        /* A new DPI (reconnect): not a failed attempt. The phone, still in accessory mode at the same address, gets the
         * USB reset (the software version of pulling the cable): it comes back in normal mode, step 2 switches it and the
         * next session gives it the new DPI. A device that left by itself (a wireless adapter) comes back alone. */
        if (reconnect) {
            int b2 = -1, d2 = -1;
            reconnect = 0;
            attempts = resets = 0;
            if (find_phone(&b2, &d2) == PHONE_ACCESSORY && b2 == sess_bus && d2 == sess_device)
                reset_phone(sess_bus, sess_device, PHONE_ACCESSORY, 0);
            else
                printf("[native] reconnect: the device left the bus by itself, no USB reset\n");
        }
        /* The device left the bus by itself (gone, back in normal mode or at another address): not a stuck phone, so
         * no USB reset and no "Reconnect the phone" (car 2026-11-24: a wireless Android Auto adapter drops off and
         * comes back on its own while it connects the phone; our resets on top of that only delayed it). The reset
         * stays for a phone that still sits there in accessory mode after a failed session. */
        if (attempts > 0) {
            int b2 = -1, d2 = -1;
            if (find_phone(&b2, &d2) != PHONE_ACCESSORY || b2 != sess_bus || d2 != sess_device) {
                printf("[native] the device reconnected by itself after session %u: no USB reset\n", session);
                attempts = 0;
            }
        }
        if (!stopping)
            sleep(2);
    }

done:
    end(&carplay);
    local_wifi_down(&wifi, &iapgate, "the service stops");
    end(&g_btlink);
    /* nbt_decoder stays for the next service run (keep_decoder) */
    if (dmode && alive(&ndec))
        kept = 1;
    else
        end(&ndec);
    end(&hwv);
    if (center)
        hmi_visible();
    end(&capture);
    end(&http);
    end(&decoder);
    end(&frames);
    end(&knob);
    end(&lease);
    unlink("input.fifo");
    if (guard >= 0) {
        drain(guard);
        close(guard);
    }
    if (!kept && access("decoder.pid", F_OK) != 0) {   /* decoder.pid: not taken over yet (an early end) */
        unlink("annexb.fifo");
        unlink("http.ready");
    }
    unlink("raw.fifo");
    unlink("service.lock");
    report("stopped", session);
    unlink(HMI_STATE_FILE);
    return 0;
}
