/* nbt_bt_aa: persistent zero-config Wireless Android Auto Bluetooth RFCOMM daemon
 * for BMW NBT ID4 (QNX 6.5.0 x86).
 *
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Works together with libnbt_bt_shim.so inside /opt/conn/bin/scp:
 *   0. `--prep-aps <src> <dst>`: copies the head unit's own libthreads2aps.so to
 *      /fs/ram3/nbt-threads2aps-real.so and renames its 17-byte SONAME to
 *      libthreads2nbt.so so libnbt_bt_shim.so can dlopen() it without recursion.
 *   1. Attaches to SGBluetoothGap (BSS_GAP, 23, 1) via DSI and registers
 *      SDP UUID 4de17a00-52cb-11e6-bdf4-0800200c9a66 as DevB server "AAWirelessSrv"
 *      (retrying every 2 s if BT is not yet open at boot).
 *   2. libnbt_bt_shim.so intercepts BSS_GAP_SERVICE_REQUEST for "AAWirelessSrv"
 *      inside scp (completely hiding it from BMW Connectivity) and sends
 *      BSS_USPP_Connect to create /dev/AAW0.
 *   3. This daemon monitors /dev/AAW0, reads live AP credentials from
 *      /var/opt/hmi/data/rw/NbtAndroidAutoRT/wifi.ap, performs the Android Auto
 *      Bluetooth handshake (WifiStartRequest -> WifiInfoRequest -> WifiInfoResponse),
 *      and self-heals if oneplus_native falls back to "waiting for Android Auto".
 */
#include "dsi_client.hpp"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <string>
#include <vector>

static const char* kUuid = "4de17a00-52cb-11e6-bdf4-0800200c9a66";
static const char* kSvcName = "AAWirelessSrv";
static const char* kDevPath = "/dev/AAW0";
static const char* kWifiApFile = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/wifi.ap";
static const char* kAaStepFile = "/fs/ram3/nbt-aa-step";
static const char* kLogFile = "/fs/ram3/nbt-bt-aa.log";
static const char* kAaIp = "192.168.105.1";
static const uint32_t kAaPort = 5277u;
static const off_t kLogMaxBytes = 256 * 1024;

static volatile sig_atomic_t g_stop = 0;
static volatile sig_atomic_t g_attached = 0;
static volatile sig_atomic_t g_registered = 0;
static volatile sig_atomic_t g_reg_pending = 0;
static int g_foreground = 0;

static void onSig(int) {
    g_stop = 1;
}

static long long nowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL;
}

static void logLine(const char* fmt, ...) {
    char buf[768];
    int n = snprintf(buf, sizeof(buf), "%lld [bt-aa:%d] ", nowMs(), (int)getpid());
    va_list ap;
    va_start(ap, fmt);
    n += vsnprintf(buf + n, sizeof(buf) - (size_t)n - 2, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > (int)sizeof(buf) - 2) n = (int)sizeof(buf) - 2;
    buf[n++] = '\n';
    buf[n] = '\0';

    if (g_foreground) {
        fputs(buf, stdout);
        fflush(stdout);
    }

    struct stat st;
    if (stat(kLogFile, &st) == 0 && st.st_size > kLogMaxBytes)
        return;

    int fd = open(kLogFile, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) {
        (void)write(fd, buf, (size_t)n);
        close(fd);
    }
}

/* Copy <src> (original /opt/car/lib/libthreads2aps.so) to <dst> and patch its
 * 17-byte SONAME "libthreads2aps.so" -> "libthreads2nbt.so" so dlopen() loads
 * the real library without colliding with libnbt_bt_shim.so. */
static int prepRealAps(const char* src, const char* dst) {
    static const char kOld[] = "libthreads2aps.so";
    static const char kNew[] = "libthreads2nbt.so";
    const size_t kLen = sizeof(kOld) - 1; /* 17 bytes */

    FILE* in = fopen(src, "rb");
    if (!in) return 1;
    std::vector<uint8_t> data;
    uint8_t chunk[4096];
    size_t n;
    while ((n = fread(chunk, 1, sizeof(chunk), in)) > 0) {
        data.insert(data.end(), chunk, chunk + n);
        if (data.size() > 2 * 1024 * 1024) {
            fclose(in);
            return 2;
        }
    }
    fclose(in);
    if (data.size() < kLen) return 3;

    int patched = 0;
    for (size_t i = 0; i + kLen <= data.size(); ++i) {
        if (memcmp(&data[i], kOld, kLen) == 0) {
            memcpy(&data[i], kNew, kLen);
            ++patched;
        }
    }
    if (patched == 0) return 4;

    unlink(dst);
    int fd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0755);
    if (fd < 0) return 5;
    size_t off = 0;
    while (off < data.size()) {
        ssize_t wr = write(fd, &data[off], data.size() - off);
        if (wr <= 0) {
            close(fd);
            unlink(dst);
            return 6;
        }
        off += (size_t)wr;
    }
    close(fd);
    chmod(dst, 0755);
    return 0;
}

static void sendSppRegister(nbt::DsiClient* c) {
    g_reg_pending = 1;
    logLine("Registering DevB SDP '%s' (%s)", kSvcName, kUuid);
    std::vector<uint8_t> p;
    nbt::DsiClient::putString(p, kSvcName);
    nbt::DsiClient::putString(p, kUuid);
    nbt::DsiClient::putString(p, "");
    nbt::DsiClient::putU32(p, 1u); /* DevB (RFCOMM server) */
    c->sendRequest(0x2cu, p);
}

static void onGapAttached(nbt::DsiClient* c, void*) {
    g_attached = 1;
    logLine("SGBluetoothGap attached");
    sendSppRegister(c);
}

static void onGapData(nbt::DsiClient*, uint32_t type, uint32_t id, uint32_t seq,
                      const uint8_t* payload, uint32_t len, void*) {
    uint32_t rc = 0xffffffffu;
    if (payload && len >= 4) {
        rc = (uint32_t)payload[len - 4]
           | ((uint32_t)payload[len - 3] << 8)
           | ((uint32_t)payload[len - 2] << 16)
           | ((uint32_t)payload[len - 1] << 24);
    }
    logLine("DSI RX type=0x%x id=0x%x seq=%u len=%u rc=0x%x", type, id, seq, len, rc);
    g_reg_pending = 0;
    if (rc == 0u) {
        g_registered = 1;
        logLine("SDP UUID registration active (rc=0x0)");
    } else {
        logLine("SDP UUID registration not ready (rc=0x%x); will retry in 2s", rc);
    }
}

static void appendPbString(std::vector<uint8_t>& out, uint8_t fieldNum, const std::string& s) {
    out.push_back((uint8_t)((fieldNum << 3) | 2));
    size_t n = s.size();
    size_t v = n;
    do {
        uint8_t b = (uint8_t)(v & 0x7f);
        v >>= 7;
        if (v) b |= 0x80;
        out.push_back(b);
    } while (v);
    if (n > 0) {
        out.insert(out.end(),
                   reinterpret_cast<const uint8_t*>(s.data()),
                   reinterpret_cast<const uint8_t*>(s.data()) + n);
    }
}

static void appendPbVarint(std::vector<uint8_t>& out, uint8_t fieldNum, uint32_t v) {
    out.push_back((uint8_t)((fieldNum << 3) | 0));
    do {
        uint8_t b = (uint8_t)(v & 0x7f);
        v >>= 7;
        if (v) b |= 0x80;
        out.push_back(b);
    } while (v);
}

static bool sendAaBtMsg(int fd, uint16_t msgType, const std::vector<uint8_t>& pb, const char* label) {
    std::vector<uint8_t> frame;
    frame.reserve(4 + pb.size());
    frame.push_back((uint8_t)((pb.size() >> 8) & 0xff));
    frame.push_back((uint8_t)(pb.size() & 0xff));
    frame.push_back((uint8_t)((msgType >> 8) & 0xff));
    frame.push_back((uint8_t)(msgType & 0xff));
    frame.insert(frame.end(), pb.begin(), pb.end());

    size_t sent = 0;
    while (sent < frame.size() && !g_stop) {
        ssize_t wr = write(fd, &frame[sent], frame.size() - sent);
        if (wr > 0) {
            sent += (size_t)wr;
        } else if (wr < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
            usleep(10000);
        } else {
            logLine("TX %s (0x%04x) failed: errno=%d (%s)", label, msgType, errno, strerror(errno));
            return false;
        }
    }
    logLine("TX %s (0x%04x, %u bytes) OK", label, msgType, (unsigned)frame.size());
    return true;
}

struct ApInfo {
    std::string ssid;
    std::string psk;
    std::string bssid;
    bool valid() const { return !ssid.empty() && !psk.empty() && !bssid.empty(); }
};

static bool readWifiAp(ApInfo& out) {
    FILE* f = fopen(kWifiApFile, "r");
    if (!f) return false;
    out.ssid.clear();
    out.psk.clear();
    out.bssid.clear();
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        size_t n = strlen(line);
        while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = '\0';
        if (strncmp(line, "ssid ", 5) == 0) out.ssid = line + 5;
        else if (strncmp(line, "passphrase ", 11) == 0) out.psk = line + 11;
        else if (strncmp(line, "bssid ", 6) == 0) out.bssid = line + 6;
    }
    fclose(f);
    return out.valid();
}

static bool isAaWaitingForPhone() {
    FILE* f = fopen(kAaStepFile, "r");
    if (!f) return false;
    char buf[128];
    buf[0] = '\0';
    if (fgets(buf, sizeof(buf), f) == NULL) buf[0] = '\0';
    fclose(f);
    return strstr(buf, "waiting for Android Auto") != NULL;
}

static void handleRfcommSession() {
    usleep(100000); /* let device node settle */
    int fd = open(kDevPath, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) {
        logLine("open(%s) failed: errno=%d (%s)", kDevPath, errno, strerror(errno));
        usleep(500000);
        return;
    }
    logLine("Opened %s (fd=%d)", kDevPath, fd);

    struct termios tio;
    if (tcgetattr(fd, &tio) == 0) {
        cfmakeraw(&tio);
        tcsetattr(fd, TCSANOW, &tio);
    }

    /* Wait briefly for wifi.ap if nbt_wifi is still bringing up the AP */
    ApInfo ap;
    for (int i = 0; i < 20 && !g_stop; ++i) {
        if (readWifiAp(ap)) break;
        usleep(500000);
    }
    if (!ap.valid()) {
        logLine("wifi.ap not ready (%s); aborting handshake", kWifiApFile);
        close(fd);
        usleep(1000000);
        return;
    }
    logLine("AP ready: ssid='%s' bssid='%s' psk_len=%u",
            ap.ssid.c_str(), ap.bssid.c_str(), (unsigned)ap.psk.size());

    /* 1. Send WifiStartRequest (0x0001) */
    std::vector<uint8_t> startPb;
    appendPbString(startPb, 1, kAaIp);
    appendPbVarint(startPb, 2, kAaPort);
    if (!sendAaBtMsg(fd, 0x0001, startPb, "WifiStartRequest")) {
        close(fd);
        return;
    }

    /* Pre-build WifiInfoResponse (0x0003) */
    std::vector<uint8_t> infoPb;
    appendPbString(infoPb, 1, ap.ssid);
    appendPbString(infoPb, 2, ap.psk);
    appendPbString(infoPb, 3, ap.bssid);
    appendPbVarint(infoPb, 4, 8u); /* WPA2_PERSONAL */
    appendPbVarint(infoPb, 5, 0u); /* STATIC */

    std::vector<uint8_t> rxbuf;
    long long tStart = nowMs();
    long long tWaitingSince = 0;
    long long tLastNudge = tStart;
    long long tNextStepCheck = tStart + 2000LL;
    bool gotInfoReq = false;
    bool gotConnectStatus = false;

    while (!g_stop) {
        struct pollfd pfd;
        pfd.fd = fd;
        pfd.events = POLLIN;
        pfd.revents = 0;
        int pr = poll(&pfd, 1, 250);
        long long now = nowMs();

        if (pr < 0) {
            if (errno == EINTR) continue;
            logLine("poll(%s) err=%d (%s)", kDevPath, errno, strerror(errno));
            break;
        }

        if (pr > 0) {
            if (pfd.revents & (POLLHUP | POLLERR | POLLNVAL)) {
                logLine("RFCOMM closed by peer (revents=0x%x)", pfd.revents);
                break;
            }
            if (pfd.revents & POLLIN) {
                uint8_t rx[256];
                ssize_t n = read(fd, rx, sizeof(rx));
                if (n == 0) {
                    logLine("RFCOMM EOF (phone disconnected cleanly)");
                    break;
                }
                if (n < 0) {
                    if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
                        logLine("RFCOMM read err=%d (%s)", errno, strerror(errno));
                        break;
                    }
                } else {
                    rxbuf.insert(rxbuf.end(), rx, rx + n);
                    while (rxbuf.size() >= 4) {
                        uint16_t plen = (uint16_t)((rxbuf[0] << 8) | rxbuf[1]);
                        uint16_t mtype = (uint16_t)((rxbuf[2] << 8) | rxbuf[3]);
                        if (plen > 2048) {
                            logLine("RFCOMM invalid frame len=%u; clearing buffer", plen);
                            rxbuf.clear();
                            break;
                        }
                        if (rxbuf.size() < (size_t)(4 + plen)) break;

                        logLine("RX AA BT msg type=0x%04x len=%u", mtype, plen);
                        if (mtype == 0x0002) {
                            gotInfoReq = true;
                            ApInfo fresh;
                            if (readWifiAp(fresh)) {
                                infoPb.clear();
                                appendPbString(infoPb, 1, fresh.ssid);
                                appendPbString(infoPb, 2, fresh.psk);
                                appendPbString(infoPb, 3, fresh.bssid);
                                appendPbVarint(infoPb, 4, 8u);
                                appendPbVarint(infoPb, 5, 0u);
                            }
                            sendAaBtMsg(fd, 0x0003, infoPb, "WifiInfoResponse");
                        } else if (mtype == 0x0007) {
                            logLine("Phone replied WifiStartResponse (len=%u)", plen);
                        } else if (mtype == 0x0006) {
                            gotConnectStatus = true;
                            logLine("Phone replied WifiConnectStatus (len=%u) -> Wi-Fi handoff complete!", plen);
                        }
                        rxbuf.erase(rxbuf.begin(), rxbuf.begin() + 4 + plen);
                    }
                }
            }
        }

        /* Exit cleanly if /dev/AAW0 vanished */
        if (access(kDevPath, F_OK) != 0) {
            logLine("%s removed by BSS; ending session", kDevPath);
            break;
        }
        /* Handshake timeout if phone never replies at all */
        if (!gotInfoReq && (now - tStart) > 30000LL) {
            logLine("Handshake timeout (30s without WifiInfoRequest); closing");
            break;
        }
        /* Self-healing: if Wi-Fi handoff finished but oneplus_native fell back to
         * "waiting for Android Auto" for >= 3s (e.g. phone closed TCP socket),
         * nudge the phone with WifiStartRequest (at most once every 15s).
         * Never fires while AA is active (step == "ready"). */
        if (gotConnectStatus && now >= tNextStepCheck) {
            tNextStepCheck = now + 1000LL;
            if (isAaWaitingForPhone()) {
                if (tWaitingSince == 0) tWaitingSince = now;
                if ((now - tWaitingSince) >= 3000LL && (now - tLastNudge) >= 15000LL) {
                    logLine("AA is waiting for phone >= 3s -> nudging with WifiStartRequest");
                    tLastNudge = now;
                    tWaitingSince = 0;
                    if (!sendAaBtMsg(fd, 0x0001, startPb, "WifiStartRequest(nudge)")) {
                        break;
                    }
                }
            } else {
                tWaitingSince = 0;
            }
        }
    }

    close(fd);
    logLine("Closed %s", kDevPath);

    /* Wait until /dev/AAW0 disappears before accepting next session */
    for (int i = 0; i < 40 && !g_stop; ++i) {
        if (access(kDevPath, F_OK) != 0) break;
        usleep(250000);
    }
    usleep(500000);
}

int main(int argc, char** argv) {
    if (argc == 4 && strcmp(argv[1], "--prep-aps") == 0) {
        return prepRealAps(argv[2], argv[3]);
    }
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--foreground") == 0 || strcmp(argv[i], "-f") == 0) {
            g_foreground = 1;
        }
    }
    signal(SIGINT, onSig);
    signal(SIGTERM, onSig);
    signal(SIGPIPE, SIG_IGN);
    if (g_foreground) setvbuf(stdout, NULL, _IOLBF, 0);

    logLine("nbt_bt_aa daemon starting (pid=%d)", (int)getpid());

    nbt::DsiClient gap;
    gap.setCallbacks(onGapAttached, onGapData, NULL);

    /* Wait for SGBluetoothGap to become available at boot */
    while (!g_stop) {
        if (gap.open("SGBluetoothGap", "BSS_GAP", 23, 1)) {
            logLine("DSI client opened for SGBluetoothGap");
            break;
        }
        logLine("Waiting for SGBluetoothGap...");
        for (int i = 0; i < 20 && !g_stop; ++i) usleep(100000);
    }

    /* Main persistent loop: retry SDP register until rc=0x0, then watch /dev/AAW0 */
    long long nextRegTry = nowMs() + 2000LL;
    while (!g_stop) {
        if (g_attached && !g_registered && !g_reg_pending && nowMs() >= nextRegTry) {
            nextRegTry = nowMs() + 2000LL;
            sendSppRegister(&gap);
        }
        if (access(kDevPath, F_OK) == 0) {
            handleRfcommSession();
        } else {
            usleep(250000);
        }
    }

    logLine("nbt_bt_aa daemon stopping cleanly");
    return 0;
}
