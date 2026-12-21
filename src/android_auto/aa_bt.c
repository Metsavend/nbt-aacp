/* Automatic Wireless Android Auto trigger over NBT's stock WICOME Bluetooth stack.
 *
 * Protocol verified live on HU_NBT (QNX 6.5, librmssservice.so / libbssservice.so):
 *   1. open("/dev/scp_pss", O_RDWR) opens a dedicated GCFRouter sub-channel (no dup() support).
 *   2. CTRL REGS -> CTRL REGA (required for RESP/EVNT routing) -> CTRL REGF.
 *   3. BSS_GAP_RegisterEvents event_list={'BSS_GAP_SERVICE_REQUEST'} ;
 *   4. BSS_GAP_SppUuidRegister name='AAW' uuidReg='4de17a00-52cb-11e6-bdf4-0800200c9a66'
 *      uuidCon='' type=DevB ;  (publishes 128-bit SDP record + opens RFCOMM server channel)
 *   5. On EVNT BSS_GAP_SERVICE_REQUEST for service='AAW', immediately reply with
 *      BSS_USPP_Connect instance='AA1' address='<phone>' uuid='4de17a00-...' ;
 *      which accepts the RFCOMM channel and creates /dev/AA1.
 *   6. Over /dev/AA1 (framing: uint16 BE length, uint16 BE msg_id, protobuf payload):
 *        HU -> Phone: WifiStartRequest (msg_id=1: ip_address, port)
 *        Phone -> HU: WifiInfoRequest  (msg_id=2)
 *        HU -> Phone: WifiInfoResponse (msg_id=3: ssid, key, bssid, WPA2_PERSONAL=8, STATIC=0)
 *        Phone -> HU: WifiStartResponse (msg_id=7) / WifiConnectStatus (msg_id=6)
 *   7. On stop: BSS_USPP_Disconnect + BSS_GAP_SppUuidDeregister + close(/dev/scp_pss).
 *
 * Privacy: phone Bluetooth names, MAC addresses, and Wi-Fi passphrases are never logged.
 *
 * SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
 */
#include "aa_bt.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../wifi/wifi_link.h"
#include "aa_video_capture.h"

#define AA_BT_SCP_PATH "/dev/scp_pss"
#define AA_BT_CLIENT   "AAWifi"
#define AA_BT_SERVICE  "AAW"
#define AA_BT_INSTANCE "AA1"
#define AA_BT_DEV_PATH "/dev/" AA_BT_INSTANCE
#define AA_BT_UUID     "4de17a00-52cb-11e6-bdf4-0800200c9a66"

#define AA_BT_MSG_WIFI_START_REQUEST  1
#define AA_BT_MSG_WIFI_INFO_REQUEST   2
#define AA_BT_MSG_WIFI_INFO_RESPONSE  3
#define AA_BT_MSG_WIFI_CONNECT_STATUS 6
#define AA_BT_MSG_WIFI_START_RESPONSE 7

#define AA_BT_SECURITY_WPA2_PERSONAL 8
#define AA_BT_AP_TYPE_STATIC         0

static pthread_mutex_t g_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_tx_m = PTHREAD_MUTEX_INITIALIZER;
static struct wl_up g_up;
static unsigned short g_port = 5277;
static int g_busy;
static volatile int g_stop;
static int g_started;
static pthread_t g_bt_thread;

static int g_scp_fd = -1;
static int g_uspp_handle = -1;
static volatile int g_worker_running;
static volatile int g_need_disconnect;

static void gcf_wake(void);

/* ---- Minimal protobuf encoder for Wireless AA RFCOMM (the reader is aa_video_capture.cpp's pb_field) ---- */

static size_t pb_varint(unsigned char* out, size_t cap, uint64_t v)
{
    size_t n = 0;
    while (v >= 0x80u) {
        if (n >= cap)
            return 0;
        out[n++] = (unsigned char)((v & 0x7Fu) | 0x80u);
        v >>= 7;
    }
    if (n >= cap)
        return 0;
    out[n++] = (unsigned char)v;
    return n;
}

static size_t pb_field_varint(unsigned char* out, size_t cap, unsigned field, uint64_t v)
{
    const size_t n1 = pb_varint(out, cap, ((uint64_t)field << 3) | 0u);
    size_t n2;
    if (!n1)
        return 0;
    n2 = pb_varint(out + n1, cap - n1, v);
    return n2 ? n1 + n2 : 0;
}

static size_t pb_field_string(unsigned char* out, size_t cap, unsigned field, const char* s)
{
    const size_t slen = strlen(s);
    const size_t n1 = pb_varint(out, cap, ((uint64_t)field << 3) | 2u);
    size_t n2;
    if (!n1)
        return 0;
    n2 = pb_varint(out + n1, cap - n1, (uint64_t)slen);
    if (!n2 || n1 + n2 + slen > cap)
        return 0;
    memcpy(out + n1 + n2, s, slen);
    return n1 + n2 + slen;
}

static size_t wrap_frame(unsigned char* out, size_t cap, unsigned short msg_id, const unsigned char* pb, size_t plen)
{
    if (plen > 0xFFFFu || plen + 4 > cap)
        return 0;
    out[0] = (unsigned char)(plen >> 8);
    out[1] = (unsigned char)(plen & 0xFFu);
    out[2] = (unsigned char)(msg_id >> 8);
    out[3] = (unsigned char)(msg_id & 0xFFu);
    if (plen > 0)
        memcpy(out + 4, pb, plen);
    return plen + 4;
}

static size_t encode_start_request(unsigned char* out, size_t cap, const unsigned char ip[4], unsigned short port)
{
    unsigned char pb[64];
    char ip_str[20];
    size_t n = 0, k;

    snprintf(ip_str, sizeof(ip_str), "%u.%u.%u.%u", (unsigned)ip[0], (unsigned)ip[1], (unsigned)ip[2], (unsigned)ip[3]);
    if (!(k = pb_field_string(pb + n, sizeof(pb) - n, 1, ip_str)))
        return 0;
    n += k;
    if (!(k = pb_field_varint(pb + n, sizeof(pb) - n, 2, (uint64_t)port)))
        return 0;
    n += k;
    return wrap_frame(out, cap, AA_BT_MSG_WIFI_START_REQUEST, pb, n);
}

static size_t encode_info_response(unsigned char* out, size_t cap, const struct wl_up* up)
{
    unsigned char pb[256];
    char bssid_str[20];
    size_t n = 0, k;

    if (!up->ssid[0] || !up->passphrase[0])
        return 0;
    snprintf(bssid_str, sizeof(bssid_str), "%02X:%02X:%02X:%02X:%02X:%02X", (unsigned)up->bssid[0],
             (unsigned)up->bssid[1], (unsigned)up->bssid[2], (unsigned)up->bssid[3], (unsigned)up->bssid[4],
             (unsigned)up->bssid[5]);

    if (!(k = pb_field_string(pb + n, sizeof(pb) - n, 1, up->ssid)))
        return 0;
    n += k;
    if (!(k = pb_field_string(pb + n, sizeof(pb) - n, 2, up->passphrase)))
        return 0;
    n += k;
    if (!(k = pb_field_string(pb + n, sizeof(pb) - n, 3, bssid_str)))
        return 0;
    n += k;
    if (!(k = pb_field_varint(pb + n, sizeof(pb) - n, 4, AA_BT_SECURITY_WPA2_PERSONAL)))
        return 0;
    n += k;
    if (!(k = pb_field_varint(pb + n, sizeof(pb) - n, 5, AA_BT_AP_TYPE_STATIC)))
        return 0;
    n += k;
    return wrap_frame(out, cap, AA_BT_MSG_WIFI_INFO_RESPONSE, pb, n);
}

/* ---- Plain-text GCF helpers ---- */

static const char* gcf_find_key(const char* msg, const char* pat)
{
    const char* p = msg;
    const size_t plen = strlen(pat);
    while ((p = strstr(p, pat)) != NULL) {
        if (p == msg || p[-1] == ' ' || p[-1] == '\t' || p[-1] == ';')
            return p + plen;
        ++p;
    }
    return NULL;
}

static int gcf_quoted(const char* msg, const char* key, char* out, size_t cap)
{
    char pat[64];
    const char *p, *e;
    size_t n;
    snprintf(pat, sizeof(pat), "%s='", key);
    p = gcf_find_key(msg, pat);
    if (!p || !(e = strchr(p, '\'')))
        return -1;
    n = (size_t)(e - p);
    if (n >= cap)
        n = cap - 1;
    memcpy(out, p, n);
    out[n] = '\0';
    return 0;
}

static int gcf_int(const char* msg, const char* key, int* out)
{
    char pat[64];
    const char* p;
    char* end = NULL;
    long v;
    snprintf(pat, sizeof(pat), "%s=", key);
    p = gcf_find_key(msg, pat);
    if (!p)
        return -1;
    v = strtol(p, &end, 10);
    if (end == p)
        return -1;
    *out = (int)v;
    return 0;
}

/* ---- /dev/AA1 RFCOMM worker ---- */

static int write_all(int fd, const unsigned char* buf, size_t len)
{
    while (len > 0) {
        const ssize_t w = write(fd, buf, len);
        if (w < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (w == 0)
            return -1;
        buf += w;
        len -= (size_t)w;
    }
    return 0;
}

static void* rfcomm_worker(void* arg)
{
    int fd = -1, tries;
    unsigned char tx[300], rx[1024];
    size_t have = 0, n;
    struct wl_up up;
    unsigned short port;
    (void)arg;

    for (tries = 0; tries < 20 && !g_stop; ++tries) {
        fd = open(AA_BT_DEV_PATH, O_RDWR);
        if (fd >= 0)
            break;
        usleep(100000);
    }
    if (fd < 0) {
        printf("AA_BT_DEV_OPEN_FAILED path=%s errno=%d\n", AA_BT_DEV_PATH, errno);
        goto done;
    }

    pthread_mutex_lock(&g_m);
    up = g_up;
    port = g_port;
    pthread_mutex_unlock(&g_m);

    n = encode_start_request(tx, sizeof(tx), up.ip, port);
    if (!n || write_all(fd, tx, n) < 0) {
        printf("AA_BT_TX_FAILED msg=1 errno=%d\n", errno);
        goto out;
    }
    printf("AA_BT_START_REQUEST_SENT ip=%u.%u.%u.%u port=%u\n", (unsigned)up.ip[0], (unsigned)up.ip[1],
           (unsigned)up.ip[2], (unsigned)up.ip[3], (unsigned)port);

    while (!g_stop) {
        const ssize_t r = read(fd, rx + have, sizeof(rx) - have);
        if (r < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        if (r == 0)
            break;
        have += (size_t)r;
        while (have >= 4) {
            const unsigned plen = ((unsigned)rx[0] << 8) | rx[1];
            const unsigned mid = ((unsigned)rx[2] << 8) | rx[3];
            const size_t total = (size_t)plen + 4;
            if (total > sizeof(rx)) {
                have = 0;
                break;
            }
            if (have < total)
                break;

            if (mid == AA_BT_MSG_WIFI_INFO_REQUEST) {
                pthread_mutex_lock(&g_m);
                up = g_up;
                pthread_mutex_unlock(&g_m);
                n = encode_info_response(tx, sizeof(tx), &up);
                if (!n || write_all(fd, tx, n) < 0) {
                    printf("AA_BT_TX_FAILED msg=3 errno=%d\n", errno);
                    goto out;
                }
                printf("AA_BT_WIFI_INFO_SENT len=%u\n", (unsigned)n);
            } else if (mid == AA_BT_MSG_WIFI_START_RESPONSE) {
                unsigned long long st;
                if (pb_field(rx + 4, plen, 3, &st, NULL, NULL) == 0)
                    printf("AA_BT_START_RESPONSE status=%d\n", (int)st);
            } else if (mid == AA_BT_MSG_WIFI_CONNECT_STATUS) {
                unsigned long long st;
                if (pb_field(rx + 4, plen, 1, &st, NULL, NULL) == 0)
                    printf("AA_BT_CONNECT_STATUS status=%d\n", (int)st);
                /* Handshake finished (either phone joined Wi-Fi or failed and will retry):
                 * close /dev/AA1 from this same thread and wake bt_thread to disconnect the handle. */
                g_need_disconnect = 1;
                goto out;
            }

            if (have > total)
                memmove(rx, rx + total, have - total);
            have -= total;
        }
    }

out:
    close(fd);
done:
    g_worker_running = 0;
    if (g_need_disconnect)
        gcf_wake();
    return NULL;
}

/* ---- /dev/scp_pss GCF loop ----
 *
 * RmssService (/dev/scp_pss) does not implement _IO_NOTIFY (select() returns immediately)
 * and ignores O_NONBLOCK (StarRec_RmssSub_RmRead always blocks with _RESMGR_NOREPLY when
 * the queue is empty). Its RmWrite handler is independent, so sending a harmless
 * BSS_GAP_SupportedServicesGet wakes a blocked read() in ~1 ms. */

static int gcf_send(const char* msg)
{
    const size_t len = strlen(msg);
    ssize_t w = -1;
    pthread_mutex_lock(&g_tx_m);
    if (g_scp_fd >= 0)
        w = write(g_scp_fd, msg, len);
    pthread_mutex_unlock(&g_tx_m);
    return (w == (ssize_t)len) ? 0 : -1;
}

static void gcf_wake(void)
{
    gcf_send("CALL " AA_BT_CLIENT ":0 BSS_GAP_SupportedServicesGet ;");
}

static int gcf_read(int scp_fd, char* buf, size_t cap)
{
    ssize_t r;
    do {
        r = read(scp_fd, buf, cap - 1);
    } while (r < 0 && errno == EINTR && !g_stop);
    if (r <= 0)
        return -1;
    buf[r] = '\0';
    return (int)r;
}

/* Read up to `max_msgs` GCF messages until one contains `match`. Returns 1 if matched, 0 if not, -1 on read error.
 * Once g_stop is set nothing more is waited for: a read then returns only with aa_bt_stop()'s gcf_wake() answer. */
static int gcf_wait_reply(int scp_fd, const char* match, char* out, size_t cap, int max_msgs)
{
    int i;
    for (i = 0; i < max_msgs && !g_stop; ++i) {
        const int n = gcf_read(scp_fd, out, cap);
        if (n < 0)
            return -1;
        if (strstr(out, match))
            return 1;
    }
    return 0;
}

static void* bt_thread(void* arg)
{
    int scp_fd = -1, call_id = 1, registered = 0, reg_attempted = 0, attempt;
    char buf[4096], cmd[384];
    (void)arg;

    scp_fd = open(AA_BT_SCP_PATH, O_RDWR);
    if (scp_fd < 0) {
        printf("AA_BT_UNAVAILABLE path=%s errno=%d (%s)\n", AA_BT_SCP_PATH, errno, strerror(errno));
        return NULL;
    }
    pthread_mutex_lock(&g_tx_m);
    g_scp_fd = scp_fd;
    pthread_mutex_unlock(&g_tx_m);

    if (gcf_send("CTRL REGS " AA_BT_CLIENT " GCF_Version='1.0' INFO='" AA_BT_CLIENT
                 "' VERSION='1.0' CONFIG={};") < 0 ||
        gcf_wait_reply(scp_fd, "CTRL CNFG", buf, sizeof(buf), 4) <= 0) {
        puts("AA_BT_GCF_INIT_FAILED step=REGS");
        goto cleanup;
    }

    if (gcf_send("CTRL REGA " AA_BT_CLIENT " ADDR=" AA_BT_CLIENT ";") < 0) {
        puts("AA_BT_GCF_INIT_FAILED step=REGA");
        goto cleanup;
    }
    usleep(50000);

    if (gcf_send("CTRL REGF " AA_BT_CLIENT ";") < 0) {
        puts("AA_BT_GCF_INIT_FAILED step=REGF");
        goto cleanup;
    }
    usleep(50000);

    snprintf(cmd, sizeof(cmd),
             "CALL " AA_BT_CLIENT ":%d BSS_GAP_RegisterEvents event_list={'BSS_GAP_SERVICE_REQUEST'} ;", call_id++);
    if (gcf_send(cmd) < 0 || gcf_wait_reply(scp_fd, "BSS_GAP_RegisterEvents", buf, sizeof(buf), 8) <= 0 ||
        !strstr(buf, "BSS_GAP_ERROR_NONE")) {
        puts("AA_BT_REGISTER_EVENTS_FAILED");
        goto cleanup;
    }

    /* Register the 128-bit Wireless AA UUID in the single DevB slot; if a crashed run left it
     * registered, deregister and retry once. */
    for (attempt = 0; attempt < 2 && !registered && !g_stop; ++attempt) {
        const char* err;
        int rrc;
        buf[0] = '\0';
        snprintf(cmd, sizeof(cmd),
                 "CALL " AA_BT_CLIENT ":%d BSS_GAP_SppUuidRegister name='" AA_BT_SERVICE "' uuidReg='" AA_BT_UUID
                 "' uuidCon='' type=DevB ;",
                 call_id++);
        if (gcf_send(cmd) < 0)
            break;
        reg_attempted = 1;
        rrc = gcf_wait_reply(scp_fd, "BSS_GAP_SppUuidRegister", buf, sizeof(buf), 8);
        if (rrc > 0 && strstr(buf, "BSS_GAP_ERROR_NONE")) {
            registered = 1;
            break;
        }
        /* WICOME's error name only: with rc 0 or -1 buf is another message, maybe a BSS_GAP_SERVICE_REQUEST with the
         * phone's address (read below) */
        err = rrc > 0 ? strstr(buf, "BSS_GAP_ERROR_") : NULL;
        printf("AA_BT_UUID_REGISTER_ATTEMPT n=%d rc=%d err=%.*s\n", attempt + 1, rrc,
               err ? (int)strcspn(err, " ;'") : 0, err ? err : "");
        if (attempt == 0) {
            snprintf(cmd, sizeof(cmd), "CALL " AA_BT_CLIENT ":%d BSS_GAP_SppUuidDeregister name='" AA_BT_SERVICE "' ;",
                     call_id++);
            if (gcf_send(cmd) == 0)
                gcf_wait_reply(scp_fd, "BSS_GAP_SppUuidDeregister", buf, sizeof(buf), 8);
        }
    }
    if (!registered) {
        puts("AA_BT_UUID_REGISTER_FAILED");
        goto cleanup;
    }
    printf("AA_BT_REGISTERED service=%s uuid=%s\n", AA_BT_SERVICE, AA_BT_UUID);

    while (!g_stop) {
        const int n = gcf_read(scp_fd, buf, sizeof(buf));
        if (g_need_disconnect && !g_worker_running) {
            int h;
            g_need_disconnect = 0;
            pthread_mutex_lock(&g_m);
            h = g_uspp_handle;
            g_uspp_handle = -1;
            pthread_mutex_unlock(&g_m);
            if (h >= 0) {
                snprintf(cmd, sizeof(cmd), "CALL " AA_BT_CLIENT ":%d BSS_USPP_Disconnect handle=%d ;", call_id++, h);
                gcf_send(cmd);
            }
        }
        if (g_stop)
            break;
        if (n < 0) {
            puts("AA_BT_SCP_READ_FAILED");
            break;
        }

        if (strstr(buf, "BSS_GAP_SERVICE_REQUEST")) {
            char svc[64] = "", addr[64] = "";
            int busy;
            gcf_quoted(buf, "service", svc, sizeof(svc));
            gcf_quoted(buf, "address", addr, sizeof(addr));
            if (strcmp(svc, AA_BT_SERVICE) != 0 || !addr[0])
                continue;
            pthread_mutex_lock(&g_m);
            busy = g_busy;
            pthread_mutex_unlock(&g_m);
            if (busy) {
                puts("AA_BT_SERVICE_REQUEST_IGNORED reason=session-active");
                continue;
            }
            puts("AA_BT_SERVICE_REQUEST service=" AA_BT_SERVICE);
            snprintf(cmd, sizeof(cmd),
                     "CALL " AA_BT_CLIENT ":%d BSS_USPP_Connect instance='" AA_BT_INSTANCE
                     "' address='%s' uuid='" AA_BT_UUID "' ;",
                     call_id++, addr);
            gcf_send(cmd);
        } else if (strstr(buf, "BSS_USPP_Connect")) {
            if (strstr(buf, "BSS_USPP_OK")) {
                int h = -1;
                pthread_t tid;
                gcf_int(buf, "handle", &h);
                pthread_mutex_lock(&g_m);
                g_uspp_handle = h;
                pthread_mutex_unlock(&g_m);
                if (!g_worker_running) {
                    g_worker_running = 1;
                    if (pthread_create(&tid, NULL, rfcomm_worker, NULL) == 0)
                        pthread_detach(tid);
                    else
                        g_worker_running = 0;
                }
                printf("AA_BT_CONNECTED handle=%d dev=%s\n", h, AA_BT_DEV_PATH);
            } else {
                puts("AA_BT_CONNECT_FAILED");
            }
        }
    }

cleanup:
    /* Disconnect any open RFCOMM handle and deregister the SDP UUID cleanly. */
    {
        int h;
        pthread_mutex_lock(&g_m);
        h = g_uspp_handle;
        g_uspp_handle = -1;
        pthread_mutex_unlock(&g_m);
        if (h >= 0) {
            snprintf(cmd, sizeof(cmd), "CALL " AA_BT_CLIENT ":%d BSS_USPP_Disconnect handle=%d ;", call_id++, h);
            if (gcf_send(cmd) == 0)
                gcf_wait_reply(scp_fd, "BSS_USPP_Disconnect", buf, sizeof(buf), 8);
        }
    }
    if (registered || reg_attempted) {
        snprintf(cmd, sizeof(cmd), "CALL " AA_BT_CLIENT ":%d BSS_GAP_SppUuidDeregister name='" AA_BT_SERVICE "' ;",
                 call_id++);
        if (gcf_send(cmd) == 0)
            gcf_wait_reply(scp_fd, "BSS_GAP_SppUuidDeregister", buf, sizeof(buf), 8);
    }
    pthread_mutex_lock(&g_tx_m);
    g_scp_fd = -1;
    pthread_mutex_unlock(&g_tx_m);
    close(scp_fd);
    puts("AA_BT_STOPPED");
    return NULL;
}

int aa_bt_start(const struct wl_up* up, unsigned short port)
{
    pthread_mutex_lock(&g_m);
    if (g_started) {
        pthread_mutex_unlock(&g_m);
        return 0;
    }
    if (up)
        g_up = *up;
    g_port = port ? port : 5277;
    g_busy = 0;
    g_stop = 0;
    g_uspp_handle = -1;
    g_worker_running = 0;
    g_need_disconnect = 0;
    if (pthread_create(&g_bt_thread, NULL, bt_thread, NULL) != 0) {
        pthread_mutex_unlock(&g_m);
        return -1;
    }
    g_started = 1;
    pthread_mutex_unlock(&g_m);
    return 0;
}

void aa_bt_update(const struct wl_up* up)
{
    if (!up)
        return;
    pthread_mutex_lock(&g_m);
    g_up = *up;
    pthread_mutex_unlock(&g_m);
}

void aa_bt_set_busy(int busy)
{
    pthread_mutex_lock(&g_m);
    g_busy = busy ? 1 : 0;
    pthread_mutex_unlock(&g_m);
}

void aa_bt_stop(void)
{
    pthread_t t;
    int started;
    pthread_mutex_lock(&g_m);
    started = g_started;
    g_started = 0;
    g_stop = 1;
    t = g_bt_thread;
    pthread_mutex_unlock(&g_m);
    if (started) {
        gcf_wake();
        pthread_join(t, NULL);
    }
}
