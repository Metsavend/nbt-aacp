/* libnbt_bt_shim.so: zero-reset LD_PRELOAD shim for BMW NBT /opt/conn/bin/scp
 * (automatic zero-config Wireless Android Auto Bluetooth RFCOMM).
 *
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Design (isolating BMW Connectivity completely):
 *   1. Loads /fs/ram3/nbt-threads2aps-real.so with RTLD_NOW | RTLD_GLOBAL and
 *      forwards pthread_setname_np so all 4 processes (scp, Connectivity, natp,
 *      vdev-medialaunch) keep 100% original APS + slog behavior.
 *   2. Only activates GCF hooks inside `/opt/conn/bin/scp`.
 *   3. Intercepts `CDChannel_SendMsg2Router(ch, msg)`:
 *      - When `BSS_GAP` emits `EVNT SGBluetoothGap_BSS_GAP NAME=BSS_GAP_SERVICE_REQUEST`
 *        for `service='AAWirelessSrv'`:
 *          * Suppresses the event so BMW `Connectivity` NEVER sees `AAWirelessSrv`
 *            (preventing Connectivity's 2ms `ServiceReject` and any watchdog/state mismatch).
 *          * Immediately sends `CALL BtCtrl:<90000+n> BSS_USPP_Connect instance='AAW0'
 *            address='<MAC>' uuid='4DE17A00-52CB-11E6-BDF4-0800200C9A66';` directly to
 *            `BSSService` on the same GCF channel, creating `/dev/AAW0` in < 1 ms!
 *      - Suppresses `BSS_GAP_SERVICE_REQUEST_COMPLETE`, `BSS_GAP_SERVICE_REQUEST_ERROR`,
 *        and `BSS_GAP_SERVICE_DISCONNECTED` for `AAWirelessSrv` so `Connectivity` never
 *        receives unmatched events.
 *      - Suppresses `RESP BtCtrl:90... BSS_USPP_Connect` replies for our synthetic call IDs
 *        so `BtCtrl` never sees an unexpected response.
 *      - Failsafe: if a `BSS_GAP_ServiceReject` for `AAWirelessSrv` ever slips through,
 *        neutralizes it cleanly in `GCFParse_Parse` using a static ring buffer.
 */
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef REAL_PRELOAD_COPY
#define REAL_PRELOAD_COPY "/fs/ram3/nbt-threads2aps-real.so"
#endif

#define LOG_FILE "/fs/ram3/nbt-bt-shim.log"
#define LOGONLY_FLAG "/fs/ram3/nbt-bt-shim.logonly"
#define LOG_MAX_BYTES (256 * 1024)

#define AA_SVC_NAME "AAWirelessSrv"
#define AA_INST_NAME "AAW0"
#define AA_UUID_UPPER "4DE17A00-52CB-11E6-BDF4-0800200C9A66"

typedef int (*FnSendMsg2Router)(void* ch, const char* msg);
typedef int (*FnGCFParse)(void* parser, const char* msg, void** out_struct);
typedef int (*FnSetName)(pthread_t tid, const char* name);

extern char* _cmdname(char* buf);

static pthread_once_t g_init_once = PTHREAD_ONCE_INIT;
static int g_is_scp = 0;
static void* g_real_aps = NULL;
static FnSetName g_real_setname = NULL;
static FnSendMsg2Router g_real_send = NULL;
static FnGCFParse g_real_parse = NULL;
static unsigned g_call_seq = 90001u;
static unsigned long g_logged_msgs = 0;

static long long now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL;
}

static void log_line(const char* fmt, ...)
{
    struct stat st;
    if (stat(LOG_FILE, &st) == 0 && st.st_size > LOG_MAX_BYTES)
        return;

    char buf[768];
    int n = snprintf(buf, sizeof(buf), "%lld [%d] ", now_ms(), (int)getpid());
    va_list ap;
    va_start(ap, fmt);
    n += vsnprintf(buf + n, sizeof(buf) - (size_t)n - 2, fmt, ap);
    va_end(ap);
    if (n < 0)
        return;
    if (n > (int)sizeof(buf) - 2)
        n = (int)sizeof(buf) - 2;
    buf[n++] = '\n';

    int fd = open(LOG_FILE, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) {
        (void)write(fd, buf, (size_t)n);
        close(fd);
    }
}

static void shim_init_internal(void)
{
    extern char* __progname;
    char cmdbuf[256];
    const char* cname = NULL;
    struct stat st;

    if (stat(REAL_PRELOAD_COPY, &st) == 0 && st.st_size > 0) {
        /* RTLD_GLOBAL so all symbols of libthreads2aps.so (including slog*) stay visible */
        g_real_aps = dlopen(REAL_PRELOAD_COPY, RTLD_NOW | RTLD_GLOBAL);
        if (g_real_aps) {
            g_real_setname = (FnSetName)dlsym(g_real_aps, "pthread_setname_np");
        }
    }
    if (!g_real_setname) {
        g_real_setname = (FnSetName)dlsym(RTLD_NEXT, "pthread_setname_np");
    }

    cmdbuf[0] = '\0';
    cname = _cmdname(cmdbuf);
    if ((cname && strstr(cname, "scp") != NULL)
        || (__progname && strstr(__progname, "scp") != NULL)) {
        g_is_scp = 1;
        log_line("nbt_bt_shim v2 init: scp active (pid=%d, real_aps=%p)",
                 (int)getpid(), g_real_aps);
    }
}

__attribute__((constructor))
static void nbt_bt_shim_ctor(void)
{
    pthread_once(&g_init_once, shim_init_internal);
}

int pthread_setname_np(pthread_t tid, const char* name)
{
    pthread_once(&g_init_once, shim_init_internal);
    if (g_real_setname)
        return g_real_setname(tid, name);
    return 0;
}

static int extract_quoted(const char* msg, const char* key, char* out, size_t out_sz)
{
    const char* p = strstr(msg, key);
    const char* q;
    size_t n;
    if (!p)
        return 0;
    p += strlen(key);
    q = strchr(p, '\'');
    if (!q)
        return 0;
    n = (size_t)(q - p);
    if (n == 0 || n >= out_sz)
        return 0;
    memcpy(out, p, n);
    out[n] = '\0';
    return 1;
}

int CDChannel_SendMsg2Router(void* ch, const char* msg)
{
    pthread_once(&g_init_once, shim_init_internal);
    if (!g_real_send) {
        g_real_send = (FnSendMsg2Router)dlsym(RTLD_NEXT, "CDChannel_SendMsg2Router");
    }
    if (!g_real_send)
        return -1;

    if (g_is_scp && msg && access(LOGONLY_FLAG, F_OK) != 0) {
        /* 1. Suppress our own synthetic BSS_USPP_Connect responses (BtCtrl:90xxx) */
        if (strncmp(msg, "RESP BtCtrl:90", 14) == 0 && strstr(msg, "BSS_USPP_Connect") != NULL) {
            log_line("SYNTH_RESP: %.240s", msg);
            return 0;
        }

        /* 2. Handle AAWirelessSrv events internally so Connectivity never sees them! */
        if (strstr(msg, "service='" AA_SVC_NAME "'") != NULL
            && strstr(msg, "EVNT SGBluetoothGap_BSS_GAP") != NULL) {

            if (strstr(msg, "NAME=BSS_GAP_SERVICE_REQUEST ") != NULL) {
                char addr[32];
                if (extract_quoted(msg, "address='", addr, sizeof(addr))) {
                    char call_msg[256];
                    unsigned seq = g_call_seq++;
                    if (g_call_seq > 99990u)
                        g_call_seq = 90001u;
                    snprintf(call_msg, sizeof(call_msg),
                             "CALL BtCtrl:%u BSS_USPP_Connect instance='" AA_INST_NAME
                             "' address='%s' uuid='" AA_UUID_UPPER "';",
                             seq, addr);
                    log_line("INTERCEPT_REQ addr=%s -> %s", addr, call_msg);
                    (void)g_real_send(ch, call_msg);
                    return 0; /* hidden from Connectivity */
                }
            }

            if (strstr(msg, "NAME=BSS_GAP_SERVICE_REQUEST_COMPLETE ") != NULL
                || strstr(msg, "NAME=BSS_GAP_SERVICE_REQUEST_ERROR ") != NULL
                || strstr(msg, "NAME=BSS_GAP_SERVICE_DISCONNECTED ") != NULL) {
                log_line("HIDE_EVNT: %.240s", msg);
                return 0; /* hidden from Connectivity */
            }
        }
    }

    if (g_is_scp && msg
        && (strstr(msg, "AAWireless") != NULL
            || strstr(msg, "BSS_USPP_") != NULL
            || strstr(msg, "AAW0") != NULL)) {
        ++g_logged_msgs;
        if (g_logged_msgs <= 400) {
            log_line("TX[%lu] %.320s", g_logged_msgs, msg);
        }
    }

    return g_real_send(ch, msg);
}

int GCFParse_Parse(void* parser, const char* msg, void** out_struct)
{
    pthread_once(&g_init_once, shim_init_internal);
    if (!g_real_parse) {
        g_real_parse = (FnGCFParse)dlsym(RTLD_NEXT, "GCFParse_Parse");
    }
    if (!g_real_parse)
        return -1;

    /* Failsafe: if a ServiceReject for AAWirelessSrv ever arrives, neutralize it
     * in a static ring buffer (never stack!) so CallServiceRejectCB ignores it. */
    if (g_is_scp && msg && access(LOGONLY_FLAG, F_OK) != 0
        && strstr(msg, "ServiceReject") != NULL
        && strstr(msg, "AAWireless") != NULL) {
        static char s_copies[4][1024];
        static unsigned s_copy_idx = 0;
        size_t len = strlen(msg);
        if (len < 1024) {
            char* copy = s_copies[(s_copy_idx++) & 3u];
            char* hit;
            memcpy(copy, msg, len + 1);
            while ((hit = strstr(copy, "AAWireless")) != NULL) {
                memcpy(hit, "XXIgnored_", 10);
            }
            log_line("FAILSAFE_REJECT_RX %.320s", msg);
            return g_real_parse(parser, copy, out_struct);
        }
    }

    return g_real_parse(parser, msg, out_struct);
}
