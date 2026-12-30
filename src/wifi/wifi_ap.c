/* nbt_wifi: the access point (wifi_ap.h).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 * (license and the section 7 permission for the head unit's libraries: NOTICE.md, "GPLv3 parts")
 *
 * Written from IEEE Std 802.11-2016 (frame formats 9.3 / 9.4, RSNA 12.6 / 12.7, CCMP 12.5.3, power save 11.2.3) and
 * WMM (Wi-Fi Alliance). Management frames, EAPOL-Key frames and the beacon go at OFDM 6 Mbit/s (2.4 GHz: CCK
 * 1 Mbit/s for the beacon, set by the chip's descriptor), data at HT MCS 7 to an HT station (short GI when it offers
 * it), else OFDM 54; the chip falls back by itself after failed tries.
 */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wifi_ap.h"
#include "wifi_crypto.h"

#define FC_ASSOC_REQ 0x00
#define FC_ASSOC_RESP 0x10
#define FC_REASSOC_REQ 0x20
#define FC_REASSOC_RESP 0x30
#define FC_PROBE_REQ 0x40
#define FC_PROBE_RESP 0x50
#define FC_BEACON 0x80
#define FC_DISASSOC 0xa0
#define FC_AUTH 0xb0
#define FC_DEAUTH 0xc0
#define FC_ACTION 0xd0
#define FC_BAR 0x84
#define FC_PSPOLL 0xa4
#define FC1_TODS 0x01
#define FC1_FROMDS 0x02
#define FC1_RETRY 0x08
#define FC1_PM 0x10
#define FC1_MOREDATA 0x20
#define FC1_PROTECTED 0x40

/* EAPOL-Key key information */
#define KI_VER2 0x0002
#define KI_PAIRWISE 0x0008
#define KI_INSTALL 0x0040
#define KI_ACK 0x0080
#define KI_MIC 0x0100
#define KI_SECURE 0x0200
#define KI_ENC 0x1000
#define EK_HDR 99   /* EAPOL header (4) + key descriptor up to the key data length (95) */

static const unsigned char BCAST[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
static const unsigned char SNAP[6] = {0xaa, 0xaa, 0x03, 0x00, 0x00, 0x00};

static void say(struct ap* ap, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
#include <stdarg.h>
static void say(struct ap* ap, const char* fmt, ...)
{
    char b[300];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof(b), fmt, a);
    va_end(a);
    if (ap->io.log)
        ap->io.log(ap->io.ctx, b);
}

static const char* mac_text(const unsigned char* m, char* b)
{
    sprintf(b, "%02x:%02x:%02x:%02x:%02x:%02x", m[0], m[1], m[2], m[3], m[4], m[5]);
    return b;
}

static long long now(struct ap* ap)
{
    return ap->io.now_ms(ap->io.ctx);
}

static void put16le(unsigned char* p, unsigned v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
}

static unsigned get16le(const unsigned char* p)
{
    return (unsigned)p[0] | (unsigned)p[1] << 8;
}

static void put16be(unsigned char* p, unsigned v)
{
    p[0] = (unsigned char)(v >> 8);
    p[1] = (unsigned char)v;
}

static unsigned get16be(const unsigned char* p)
{
    return (unsigned)p[0] << 8 | p[1];
}

/* ---- information elements ---- */

static unsigned ie(unsigned char* p, unsigned at, unsigned id, const void* v, unsigned n)
{
    p[at] = (unsigned char)id;
    p[at + 1] = (unsigned char)n;
    if (n)
        memcpy(p + at + 2, v, n);
    return at + 2 + n;
}

static unsigned rates_ies(struct ap* ap, unsigned char* p, unsigned at)
{
    static const unsigned char a[] = {0x8c, 0x12, 0x98, 0x24, 0xb0, 0x48, 0x60, 0x6c};    /* 6* 9 12* 18 24* 36 48 54 */
    static const unsigned char g[] = {0x82, 0x84, 0x8b, 0x96, 0x0c, 0x12, 0x18, 0x24};    /* 1* 2* 5.5* 11* 6 9 12 18 */
    return ap->five_ghz ? ie(p, at, 1, a, sizeof(a)) : ie(p, at, 1, g, sizeof(g));
}

static unsigned ext_rates_ie(struct ap* ap, unsigned char* p, unsigned at)
{
    static const unsigned char gx[] = {0x30, 0x48, 0x60, 0x6c};
    return ap->five_ghz ? at : ie(p, at, 50, gx, sizeof(gx));
}

static unsigned ht_ies(struct ap* ap, unsigned char* p, unsigned at)
{
    unsigned char cap[26], op[22];
    const int use40 = ap->cfg.ht_40 && ap->five_ghz && ap->cfg.channel == 36;
    unsigned cap_info = 0x000c | 0x0020;   /* SM power save disabled, short GI at 20 MHz */
    if (use40)
        cap_info |= 0x0002 | 0x0040;       /* 20/40 MHz + short GI at 40 MHz */
    memset(cap, 0, sizeof(cap));
    put16le(cap, cap_info);
    /* A-MPDU: 64 KiB max length (0x03); with RX A-MPDU enabled, advertise 2 us min MPDU start spacing (4 << 2 = 0x10,
     * matching RTL8822B's IEEE80211_HT_MPDU_DENSITY_2 so hardware CCMP keeps pace across back-to-back subframes). */
    cap[2] = ap->cfg.ampdu_rx ? 0x13 : 0x03;
    cap[3] = 0xff;                         /* MCS 0..7 received */
    if (ap->cfg.ht_2ss)
        cap[4] = 0xff;                     /* MCS 8..15 received (2x2 MIMO) */
    cap[15] = 0x01;                        /* the Tx MCS set is defined (= the Rx set) */
    at = ie(p, at, 45, cap, sizeof(cap));
    memset(op, 0, sizeof(op));
    op[0] = (unsigned char)ap->cfg.channel;   /* primary channel */
    if (use40)
        op[1] = 0x01 | 0x04;                  /* secondary channel above (ch 40), any channel width (20/40) */
    return ie(p, at, 61, op, sizeof(op));
}

/* the WMM parameter element (the usual EDCA values: BE, BK, VI, VO) */
static unsigned wmm_ie(unsigned char* p, unsigned at)
{
    static const unsigned char w[] = {0x00, 0x50, 0xf2, 0x02, 0x01, 0x01, 0x00, 0x00,
                                      0x03, 0xa4, 0x00, 0x00, 0x27, 0xa4, 0x00, 0x00,
                                      0x42, 0x43, 0x5e, 0x00, 0x62, 0x32, 0x2f, 0x00};
    return ie(p, at, 221, w, sizeof(w));
}

static unsigned country_ie(struct ap* ap, unsigned char* p, unsigned at)
{
    unsigned char c[6];
    c[0] = (unsigned char)ap->cfg.country[0];
    c[1] = (unsigned char)ap->cfg.country[1];
    c[2] = ' ';
    if (ap->five_ghz) {
        c[3] = 36;
        c[4] = 4;
        c[5] = 23;
    } else {
        c[3] = 1;
        c[4] = (!strcmp(ap->cfg.country, "US") || !strcmp(ap->cfg.country, "CA")) ? 11 : 13;
        c[5] = 20;
    }
    return ie(p, at, 7, c, sizeof(c));
}

static unsigned capability(struct ap* ap)
{
    return 0x0001 | 0x0010 | (ap->five_ghz ? 0 : 0x0400 | 0x0020);   /* ESS, privacy; 2.4 GHz: short slot, preamble */
}

/* timestamp, interval, capability and the elements of a beacon (tim: with the TIM) or probe response */
static unsigned bss_body(struct ap* ap, unsigned char* p, int tim)
{
    unsigned at = 12;
    unsigned char ch = (unsigned char)ap->cfg.channel;
    memset(p, 0, 8);   /* the chip puts the TSF into a beacon's timestamp */
    put16le(p + 8, ap->cfg.beacon_tu);
    put16le(p + 10, capability(ap));
    at = ie(p, at, 0, ap->cfg.ssid, (unsigned)strlen(ap->cfg.ssid));
    at = rates_ies(ap, p, at);
    at = ie(p, at, 3, &ch, 1);
    if (tim) {
        unsigned char t[4] = {0, 1, 0, 0};   /* DTIM count 0, period 1, bitmap control, the bits of AIDs 0..7 */
        if (ap->tim_bit)
            t[3] = (unsigned char)(1u << ap->sta.aid);
        at = ie(p, at, 5, t, 4);
    }
    at = country_ie(ap, p, at);
    if (!ap->five_ghz) {
        unsigned char erp = 0;
        at = ie(p, at, 42, &erp, 1);
    }
    at = ie(p, at, 48, ap->rsn_ie + 2, sizeof(ap->rsn_ie) - 2);
    at = ext_rates_ie(ap, p, at);
    at = ht_ies(ap, p, at);
    return wmm_ie(p, at);
}

static unsigned mgmt_header(struct ap* ap, unsigned char* f, unsigned fc0, const unsigned char* da)
{
    f[0] = (unsigned char)fc0;
    f[1] = 0;
    f[2] = f[3] = 0;
    memcpy(f + 4, da, 6);
    memcpy(f + 10, ap->cfg.bssid, 6);
    memcpy(f + 16, ap->cfg.bssid, 6);
    f[22] = f[23] = 0;   /* the chip numbers it */
    return 24;
}

static int send_mgmt(struct ap* ap, const unsigned char* f, unsigned n)
{
    const int mcast = f[4] & 1;
    return ap->io.send(ap->io.ctx, f, n, 1, mcast, AP_RATE_OFDM6, 0);
}

int ap_init(struct ap* ap, const struct ap_cfg* cfg, const struct ap_io* io)
{
    static const unsigned char rsn[22] = {48,   20,   0x01, 0x00, 0x00, 0x0f, 0xac, 0x04, 0x01, 0x00, 0x00,
                                          0x0f, 0xac, 0x04, 0x01, 0x00, 0x00, 0x0f, 0xac, 0x02, 0x00, 0x00};
    memset(ap, 0, sizeof(*ap));
    ap->cfg = *cfg;
    ap->io = *io;
    if (!ap->cfg.beacon_tu)
        ap->cfg.beacon_tu = 100;
    ap->five_ghz = cfg->channel > 14;
    memcpy(ap->rsn_ie, rsn, sizeof(rsn));
    if (wpa_pmk(cfg->passphrase, (const unsigned char*)cfg->ssid, (unsigned)strlen(cfg->ssid), ap->pmk))
        return -1;
    io->random(io->ctx, ap->gtk, 16);
    return 0;
}

unsigned ap_beacon(struct ap* ap, unsigned char* out, unsigned size)
{
    unsigned char b[512];
    unsigned n = mgmt_header(ap, b, FC_BEACON, BCAST);
    n += bss_body(ap, b + n, 1);
    if (n > size)
        return 0;
    memcpy(out, b, n);
    return n;
}

/* ---- the station & RX Block-Ack reorder state ---- */

static void sta_ba_free_all(struct ap_sta* s)
{
    unsigned tid;
    for (tid = 0; tid < AP_BA_TIDS; ++tid) {
        free(s->ba[tid].slots);
        memset(&s->ba[tid], 0, sizeof(s->ba[tid]));
    }
    s->ba_active_mask = 0;
}

void ap_free(struct ap* ap)
{
    if (ap)
        sta_ba_free_all(&ap->sta);
}

static void sta_reset(struct ap* ap)
{
    sta_ba_free_all(&ap->sta);
    memset(&ap->sta, 0, sizeof(ap->sta));
    if (ap->tim_bit) {
        ap->tim_bit = 0;
        if (ap->io.event)
            ap->io.event(ap->io.ctx, AP_BEACON_CHANGED, ap->cfg.bssid, 0);
    }
}

static void sta_left(struct ap* ap, unsigned reason, const char* why)
{
    char m[18];
    struct ap_sta* s = &ap->sta;
    unsigned char mac[6];
    if (!s->state)
        return;
    memcpy(mac, s->mac, 6);
    say(ap, "%s %s (reason %u): %llu frames in (%llu hw-ccmp, %llu ba-reordered, %llu ba-flushed, %llu ba-dups), "
            "%llu out (%llu hw-ccmp), %llu bad MIC, %llu replays, %llu dropped while dozing",
        mac_text(mac, m), why, reason, s->rx_frames, s->hw_rx_frames, s->ba_reordered, s->ba_flushed, s->ba_dups,
        s->tx_frames, s->hw_tx_frames, s->rx_bad_mic, s->rx_replays, s->ps_dropped);
    sta_reset(ap);
    if (ap->io.event)
        ap->io.event(ap->io.ctx, AP_LEFT, mac, reason);
}

static void send_deauth(struct ap* ap, const unsigned char* da, unsigned reason)
{
    unsigned char f[26];
    mgmt_header(ap, f, FC_DEAUTH, da);
    put16le(f + 24, reason);
    send_mgmt(ap, f, 26);
}

void ap_deauth(struct ap* ap, unsigned reason)
{
    if (!ap->sta.state)
        return;
    send_deauth(ap, ap->sta.mac, reason);
    sta_left(ap, reason, "deauthenticated by us");
}

void ap_keep(struct ap* ap, long long ms)
{
    ap->keep_until = ms < 0 ? LLONG_MAX : now(ap) + ms;
}

/* ---- data frames out ---- */

/* an 802.11 data frame from the DS to da (header, then SNAP + type + payload), encrypted when the keys are there;
 * queued while the station dozes */
static void send_data(struct ap* ap, const unsigned char* da, const unsigned char* sa, unsigned type,
                      const unsigned char* payload, unsigned n, int eapol)
{
    struct ap_sta* s = &ap->sta;
    /* multicast to unicast (car 2026-12-14: no mDNS answer from the iPhone): a dozing station only listens for
     * multicast right after a DTIM beacon, and ours went out whenever lwIP sent it, so it mostly missed our mDNS
     * questions. With one station, each group frame goes to it as a unicast frame under its pairwise key, through the
     * power-save queue (as hostapd's multicast_to_unicast); the IP packet inside keeps its multicast address. */
    const int to_station = (da[0] & 1) && s->state == 3;
    const int mcast = (da[0] & 1) && !to_station;
    const unsigned char* a1 = to_station ? s->mac : da;
    unsigned char f[1600], enc[1600];
    unsigned hl = 24, len;
    const unsigned char* out = f;
    unsigned out_n;
    unsigned rate;
    int hw = 0;
    if (24 + 2 + 8 + n + 16 > sizeof(f))
        return;
    f[0] = (unsigned char)(s->qos && !mcast ? 0x88 : 0x08);
    f[1] = FC1_FROMDS;
    f[2] = f[3] = 0;
    memcpy(f + 4, a1, 6);
    memcpy(f + 10, ap->cfg.bssid, 6);
    memcpy(f + 16, sa, 6);
    /* rtw88 sends this number (rtwn's chip counts by itself): the same in every frame, a phone takes one sent again for a
     * duplicate and drops it */
    put16le(f + 22, (s->seq++ & 0xfffu) << 4);
    if (f[0] == 0x88) {
        f[24] = 0;   /* TID 0, normal ack */
        f[25] = 0;
        hl = 26;
    }
    memcpy(f + hl, SNAP, 6);
    put16be(f + hl + 6, type);
    memcpy(f + hl + 8, payload, n);
    len = hl + 8 + n;
    out_n = len;
    if (mcast) {
        int r;
        if (s->state < 3)
            return;   /* no station with the group key */
        if (s->hw_ccmp && !ap->cfg.hw_pair) {
            r = ccmp_header(f, hl, len, ++ap->gtk_pn, 1, enc);
            if (r >= 0)
                ++s->hw_tx_frames;
        } else
            r = ccmp_encrypt(ap->gtk, f, hl, len, ++ap->gtk_pn, 1, enc);
        if (r < 0)
            return;
        ap->io.send(ap->io.ctx, enc, (unsigned)r, 0, 1, AP_RATE_OFDM6, 0);
        return;
    }
    if (s->state == 3 && !eapol) {
        int r;
        hw = s->hw_ccmp && (!ap->cfg.hw_pair || (s->hw_ok && !s->dozing));
        if (hw) {
            r = ccmp_header(f, hl, len, ++s->tx_pn, 0, enc);
            if (r >= 0)
                ++s->hw_tx_frames;
        } else {
            r = ccmp_encrypt(s->ptk + PTK_TK, f, hl, len, ++s->tx_pn, 0, enc);
            if (r >= 0)
                ++s->sw_tx_frames;
        }
        if (r < 0)
            return;
        out = enc;
        out_n = (unsigned)r;
    } else if (!eapol)
        return;   /* nothing but EAPOL before the keys */
    rate = eapol ? AP_RATE_OFDM6 : s->ht ? AP_RATE_MCS(7) : AP_RATE_OFDM54;
    if (s->dozing) {   /* kept until a PS-Poll or the station wakes; the TIM tells it */
        unsigned slot;
        if (s->ps_count == AP_PSQ) {
            s->ps_head = (s->ps_head + 1) % AP_PSQ;
            --s->ps_count;
            ++s->ps_dropped;
        }
        slot = (s->ps_head + s->ps_count) % AP_PSQ;
        memcpy(s->psq[slot].f, out, out_n);
        s->psq[slot].n = out_n;
        ++s->ps_count;
        if (!ap->tim_bit) {
            ap->tim_bit = 1;
            ap->io.event(ap->io.ctx, AP_BEACON_CHANGED, ap->cfg.bssid, 0);
        }
        return;
    }
    ++s->tx_frames;
    ap->tx_hw = hw && ap->cfg.hw_pair;
    ap->io.send(ap->io.ctx, out, out_n, 0, 0, rate, s->ht && s->sgi20 && !eapol);
    ap->tx_hw = 0;
}

/* the frames kept for the dozing station: one (PS-Poll, with More Data when more wait) or all (it woke up) */
static void ps_release(struct ap* ap, int all)
{
    struct ap_sta* s = &ap->sta;
    while (s->ps_count) {
        unsigned char* f = s->psq[s->ps_head].f;
        const unsigned n = s->psq[s->ps_head].n;
        s->ps_head = (s->ps_head + 1) % AP_PSQ;
        --s->ps_count;
        if (s->ps_count && !all)
            f[1] |= FC1_MOREDATA;   /* not in the CCMP AAD: no new MIC */
        ++s->tx_frames;
        ap->io.send(ap->io.ctx, f, n, 0, 0, s->ht ? AP_RATE_MCS(7) : AP_RATE_OFDM54, s->ht && s->sgi20);
        if (!all)
            break;
    }
    if (!s->ps_count && ap->tim_bit) {
        ap->tim_bit = 0;
        ap->io.event(ap->io.ctx, AP_BEACON_CHANGED, ap->cfg.bssid, 0);
    }
}

void ap_from_stack(struct ap* ap, const unsigned char* eth, unsigned n)
{
    struct ap_sta* s = &ap->sta;
    if (n < 14)
        return;
    if (!(eth[0] & 1) && (s->state < 3 || memcmp(eth, s->mac, 6)))
        return;   /* unicast to someone not connected */
    send_data(ap, eth, eth + 6, get16be(eth + 12), eth + 14, n - 14, 0);
}

/* ---- the 4-way handshake ---- */

/* an EAPOL-Key frame of ours: key info, the key data (already wrapped), the MIC with the KCK when asked for */
static void send_eapol_key(struct ap* ap, unsigned info, const unsigned char* data, unsigned data_n, int mic)
{
    struct ap_sta* s = &ap->sta;
    unsigned char e[EK_HDR + 128];
    const unsigned body = EK_HDR - 4 + data_n;
    unsigned i;
    if (EK_HDR + data_n > sizeof(e))
        return;
    memset(e, 0, EK_HDR);
    e[0] = 2;   /* 802.1X-2004 */
    e[1] = 3;   /* EAPOL-Key */
    put16be(e + 2, body);
    e[4] = 2;   /* RSN key descriptor */
    put16be(e + 5, info);
    put16be(e + 7, 16);
    for (i = 0; i < 8; ++i)
        e[9 + i] = (unsigned char)(s->replay >> (8 * (7 - i)));
    memcpy(e + 17, s->anonce, 32);
    put16be(e + 97, data_n);
    if (data_n)   /* message 1 has none: no memcpy from a null pointer */
        memcpy(e + EK_HDR, data, data_n);
    if (mic)
        wpa_mic(s->ptk + PTK_KCK, e, EK_HDR + data_n, e + 81);
    send_data(ap, s->mac, ap->cfg.bssid, 0x888e, e, EK_HDR + data_n, 1);
    s->sent_ms = now(ap);
}

static void send_m1(struct ap* ap)
{
    struct ap_sta* s = &ap->sta;
    ++s->replay;
    s->msg = 1;
    send_eapol_key(ap, KI_VER2 | KI_PAIRWISE | KI_ACK, 0, 0, 0);
}

static void send_m3(struct ap* ap)
{
    struct ap_sta* s = &ap->sta;
    unsigned char kd[64], wrapped[72];
    unsigned n = 0;
    memcpy(kd, ap->rsn_ie, sizeof(ap->rsn_ie));
    n = sizeof(ap->rsn_ie);
    kd[n++] = 0xdd;   /* GTK KDE: key id 1, not for Tx by the station */
    kd[n++] = 22;
    kd[n++] = 0x00;
    kd[n++] = 0x0f;
    kd[n++] = 0xac;
    kd[n++] = 0x01;
    kd[n++] = 0x01;
    kd[n++] = 0x00;
    memcpy(kd + n, ap->gtk, 16);
    n += 16;
    if (n % 8 || n < 16) {   /* padding: 0xdd, then zeros */
        kd[n++] = 0xdd;
        while (n % 8 || n < 16)
            kd[n++] = 0;
    }
    if (wpa_wrap(s->ptk + PTK_KEK, kd, n, wrapped))
        return;
    ++s->replay;
    s->msg = 3;
    send_eapol_key(ap, KI_VER2 | KI_PAIRWISE | KI_INSTALL | KI_ACK | KI_MIC | KI_SECURE | KI_ENC, wrapped, n + 8, 1);
}

static void eapol_in(struct ap* ap, const unsigned char* e, unsigned n)
{
    struct ap_sta* s = &ap->sta;
    unsigned char mic[16], copy[EK_HDR + 256];
    unsigned info, data_n, i;
    unsigned long long replay = 0;
    char m[18];
    if (n < EK_HDR || e[1] != 3 || e[4] != 2 || n > sizeof(copy))
        return;
    info = get16be(e + 5);
    data_n = get16be(e + 97);
    if (EK_HDR + data_n > n || !(info & KI_MIC) || (info & KI_ACK) || !(info & KI_PAIRWISE))
        return;
    for (i = 0; i < 8; ++i)
        replay = replay << 8 | e[9 + i];
    if (replay != s->replay) {
        say(ap, "%s EAPOL-Key with replay counter %llu, %llu expected: ignored", mac_text(s->mac, m), replay,
            s->replay);
        return;
    }
    if (s->msg == 1 && !(info & KI_SECURE)) {   /* message 2 */
        memcpy(s->snonce, e + 17, 32);
        wpa_ptk(ap->pmk, ap->cfg.bssid, s->mac, s->anonce, s->snonce, s->ptk);
        memcpy(copy, e, EK_HDR + data_n);
        memset(copy + 81, 0, 16);
        wpa_mic(s->ptk + PTK_KCK, copy, EK_HDR + data_n, mic);
        if (memcmp(mic, e + 81, 16)) {
            say(ap, "%s handshake message 2: wrong MIC (the iPhone has another passphrase?)", mac_text(s->mac, m));
            return;
        }
        if (s->rsn_ie_n && (data_n < s->rsn_ie_n || memcmp(e + EK_HDR, s->rsn_ie, s->rsn_ie_n)))
            say(ap, "%s handshake message 2: its RSN element differs from the association's (going on)",
                mac_text(s->mac, m));
        say(ap, "%s handshake message 2 ok, sending 3", mac_text(s->mac, m));
        s->tries = 0;
        send_m3(ap);
    } else if (s->msg == 3 && (info & KI_SECURE)) {   /* message 4 */
        memcpy(copy, e, EK_HDR + data_n);
        memset(copy + 81, 0, 16);
        wpa_mic(s->ptk + PTK_KCK, copy, EK_HDR + data_n, mic);
        if (memcmp(mic, e + 81, 16)) {
            say(ap, "%s handshake message 4: wrong MIC", mac_text(s->mac, m));
            return;
        }
        s->msg = 0;
        s->state = 3;
        s->tx_pn = 0;
        s->rx_pn_valid = 0;
        s->hw_ok = 0;
        s->hw_failed = 0;
        s->hw_rx_taken = 0;
        s->connected_ms = now(ap);
        if (ap->keep_until < now(ap) + AP_KEEP_MS)   /* not when it connects again within its session */
            ap_keep(ap, AP_KEEP_MS);
        say(ap, "%s connected (WPA2, AID %u)", mac_text(s->mac, m), s->aid);
        if (ap->io.event)
            ap->io.event(ap->io.ctx, AP_CONNECTED, s->mac, s->aid);
    }
}

/* ---- management frames in ---- */

/* the element id in the elements p[0..n): its body, *len; 0 */
static const unsigned char* find_ie(const unsigned char* p, unsigned n, unsigned id, unsigned* len)
{
    unsigned at = 0;
    while (at + 2 <= n && at + 2 + p[at + 1] <= n) {
        if (p[at] == id) {
            *len = p[at + 1];
            return p + at + 2;
        }
        at += 2 + p[at + 1];
    }
    return 0;
}

/* a vendor element with OUI + type (WMM: 00 50 f2 02) */
static int has_vendor_ie(const unsigned char* p, unsigned n, const unsigned char* oui_type)
{
    unsigned at = 0;
    while (at + 2 <= n && at + 2 + p[at + 1] <= n) {
        if (p[at] == 221 && p[at + 1] >= 4 && !memcmp(p + at + 2, oui_type, 4))
            return 1;
        at += 2 + p[at + 1];
    }
    return 0;
}

static void probe_req(struct ap* ap, const unsigned char* f, unsigned n)
{
    unsigned char r[512];
    unsigned len = 0, k;
    const unsigned char* ssid = find_ie(f + 24, n - 24, 0, &len);
    if (ssid && len && (len != strlen(ap->cfg.ssid) || memcmp(ssid, ap->cfg.ssid, len)))
        return;   /* another network */
    k = mgmt_header(ap, r, FC_PROBE_RESP, f + 10);
    k += bss_body(ap, r + k, 0);
    send_mgmt(ap, r, k);
}

static void auth_req(struct ap* ap, const unsigned char* f, unsigned n)
{
    struct ap_sta* s = &ap->sta;
    unsigned char r[30];
    unsigned alg, seq, status = 0;
    char m[18], m2[18];
    if (n < 30)
        return;
    alg = get16le(f + 24);
    seq = get16le(f + 26);
    if (seq != 1)
        return;
    if (alg != 0)
        status = 13;   /* algorithm not supported (SAE, shared key) */
    else if (s->state == 3 && now(ap) < ap->keep_until && memcmp(s->mac, f + 10, 6)) {
        /* Keep the WPA2 peer while its session runs (ap_keep), until it leaves or ap_tick expires it. */
        say(ap, "busy: keeping connected station, refusing another");
        status = 1;
    } else if (s->state && memcmp(s->mac, f + 10, 6)) {
        say(ap, "%s authenticates while %s is here: that one goes", mac_text(f + 10, m), mac_text(s->mac, m2));
        send_deauth(ap, s->mac, 3);
        sta_left(ap, 3, "replaced by another station");
    }
    if (!status) {
        if (s->state && !memcmp(s->mac, f + 10, 6) && s->state >= 2)
            sta_left(ap, 1, "authenticated again");
        sta_reset(ap);
        s->state = 1;
        memcpy(s->mac, f + 10, 6);
        s->last_rx_ms = now(ap);
        say(ap, "%s authenticated (open system)", mac_text(s->mac, m));
    }
    mgmt_header(ap, r, FC_AUTH, f + 10);
    put16le(r + 24, 0);
    put16le(r + 26, 2);
    put16le(r + 28, status);
    send_mgmt(ap, r, 30);
}

static void assoc_req(struct ap* ap, const unsigned char* f, unsigned n, int re)
{
    static const unsigned char WMM_OUI[4] = {0x00, 0x50, 0xf2, 0x02};
    struct ap_sta* s = &ap->sta;
    const unsigned ies = re ? 34 : 28;   /* capability, listen interval (+ current AP) */
    unsigned char r[512];
    unsigned k, len = 0, status = 0;
    const unsigned char *rsn, *ssid, *ht;
    char m[18];
    if (n < ies)
        return;
    if (!s->state || memcmp(s->mac, f + 10, 6)) {
        send_deauth(ap, f + 10, 6);   /* class 2 frame from a station not authenticated */
        return;
    }
    ssid = find_ie(f + ies, n - ies, 0, &len);
    if (!ssid || len != strlen(ap->cfg.ssid) || memcmp(ssid, ap->cfg.ssid, len))
        status = 1;
    rsn = find_ie(f + ies, n - ies, 48, &len);
    /* WPA2-PSK with CCMP: the version, the group CCMP, a pairwise CCMP, the PSK AKM somewhere in it */
    if (!status && (!rsn || len < 20 || rsn[0] != 1 || rsn[1] != 0 || memcmp(rsn + 2, "\x00\x0f\xac\x04", 4) ||
                    memcmp(rsn + 8, "\x00\x0f\xac\x04", 4) || memcmp(rsn + 14, "\x00\x0f\xac\x02", 4))) {
        status = 40;   /* invalid element */
        say(ap, "%s association without WPA2-PSK/CCMP: refused", mac_text(f + 10, m));
    }
    if (!status) {
        s->rsn_ie_n = len + 2 <= sizeof(s->rsn_ie) ? len + 2 : 0;
        if (s->rsn_ie_n)
            memcpy(s->rsn_ie, rsn - 2, s->rsn_ie_n);
        ht = find_ie(f + ies, n - ies, 45, &len);
        s->ht = ht && len >= 26;
        s->sgi20 = s->ht && (get16le(ht) & 0x0020);
        s->ht40 = s->ht && ap->cfg.ht_40 && ap->five_ghz && ap->cfg.channel == 36 && (get16le(ht) & 0x0002);
        s->sgi40 = s->ht40 && (get16le(ht) & 0x0040);
        s->ht2ss = s->ht && ap->cfg.ht_2ss && ht[4] != 0;
        s->qos = has_vendor_ie(f + ies, n - ies, WMM_OUI);
        if (s->ht && !s->qos)
            s->ht = s->ht40 = s->sgi40 = s->ht2ss = 0;   /* HT rates only with QoS */
        s->aid = 1;
        s->state = 2;
        if (ap->cfg.hw_pair)   /* a new handshake: the old key goes out of the chip (AP_JOINED) */
            s->hw_ccmp = s->hw_ok = 0;
        s->assoc_ms = s->last_rx_ms = now(ap);
        ap->io.random(ap->io.ctx, s->anonce, 32);
        s->replay = 0;
    }
    k = mgmt_header(ap, r, re ? FC_REASSOC_RESP : FC_ASSOC_RESP, f + 10);
    put16le(r + k, capability(ap));
    put16le(r + k + 2, status);
    put16le(r + k + 4, status ? 0 : 0xc000 | s->aid);
    k += 6;
    k = rates_ies(ap, r, k);
    k = ext_rates_ie(ap, r, k);
    if (!status) {
        k = ht_ies(ap, r, k);
        if (s->qos)
            k = wmm_ie(r, k);
    }
    send_mgmt(ap, r, k);
    if (status)
        return;
    say(ap, "%s associated (AID %u%s%s%s), starting the WPA2 handshake", mac_text(s->mac, m), s->aid,
        s->ht40 ? ", HT40" : s->ht ? ", HT" : "", s->ht2ss ? ", 2x2" : "", s->qos ? ", WMM" : "");
    if (ap->io.event)
        ap->io.event(ap->io.ctx, AP_JOINED, s->mac, s->aid);
    s->tries = 0;
    send_m1(ap);
}

static void msdu_in(struct ap* ap, const unsigned char* da, const unsigned char* sa, const unsigned char* p,
                    unsigned n, int protected_);

/* ---- IEEE 802.11-2016 10.24.7 RX Block-Ack sliding reorder buffer ---- */

static unsigned seq_inc(unsigned s)
{
    return (s + 1u) & 0xfffu;
}

static unsigned seq_sub(unsigned a, unsigned b)
{
    return (a - b) & 0xfffu;
}

static int seq_less(unsigned a, unsigned b)
{
    return ((a - b) & 0xfffu) > 2048u;
}

/* delivers one decrypted MPDU (single MSDU or A-MSDU) in sequence order and updates per-TID CCMP replay state */
static void deliver_mpdu_body(struct ap* ap, unsigned tid, const unsigned char* da, const unsigned char* sa,
                              const unsigned char* body, unsigned body_n, int prot, int amsdu, unsigned long long pn)
{
    struct ap_sta* s = &ap->sta;
    if (prot) {
        if ((s->rx_pn_valid >> tid & 1u) && pn <= s->rx_pn[tid]) {
            ++s->rx_replays;
            return;
        }
        s->rx_pn[tid] = pn;
        s->rx_pn_valid |= 1u << tid;
        if (pn > s->rx_pn_max) {
            s->rx_missed += s->rx_pn_max ? pn - s->rx_pn_max - 1 : 0;
            s->rx_pn_max = pn;
        } else if (pn < s->rx_pn_max && s->rx_missed)
            --s->rx_missed;
    }
    ++s->rx_frames;
    if (!amsdu) {
        msdu_in(ap, da, sa, body, body_n, prot);
        return;
    }
    {   /* A-MSDU: subframes of DA, SA, length, MSDU, padded to 4 bytes */
        unsigned at = 0;
        while (at + 14 <= body_n) {
            const unsigned len = get16be(body + at + 12);
            if (at + 14 + len > body_n)
                break;
            msdu_in(ap, body + at, body + at + 6, body + at + 14, len, prot);
            at += (14 + len + 3) & ~3u;
        }
    }
}

static void ba_release_slot(struct ap* ap, unsigned tid, struct ap_ba* ba, unsigned idx)
{
    struct ap_ba_slot* sl = &ba->slots[idx];
    if (!sl->present)
        return;
    sl->present = 0;
    if (ba->stored)
        --ba->stored;
    deliver_mpdu_body(ap, tid, sl->da, sl->sa, sl->body, sl->body_n, sl->prot, sl->amsdu, sl->pn);
}

static void ba_release_in_order(struct ap* ap, unsigned tid)
{
    struct ap_ba* ba = &ap->sta.ba[tid];
    while (ba->active && ba->stored && ba->slots[ba->head_ssn % AP_BA_SIZE].present) {
        ba_release_slot(ap, tid, ba, ba->head_ssn % AP_BA_SIZE);
        ba->head_ssn = (unsigned short)seq_inc(ba->head_ssn);
    }
}

/* advances head_ssn forward to target_ssn, releasing any buffered MPDUs below target_ssn in sequence order */
static void ba_advance_to(struct ap* ap, unsigned tid, unsigned target_ssn, int count_flush)
{
    struct ap_sta* s = &ap->sta;
    struct ap_ba* ba = &s->ba[tid];
    unsigned steps = 0;
    target_ssn &= 0xfffu;
    while (ba->active && ba->head_ssn != target_ssn && steps < 4096u) {
        const unsigned idx = ba->head_ssn % AP_BA_SIZE;
        if (ba->slots && ba->slots[idx].present) {
            if (count_flush)
                ++s->ba_flushed;
            ba_release_slot(ap, tid, ba, idx);
        }
        ba->head_ssn = (unsigned short)seq_inc(ba->head_ssn);
        ++steps;
        if (!ba->stored) {
            ba->head_ssn = (unsigned short)target_ssn;
            break;
        }
    }
}

static void ba_flush_all(struct ap* ap, unsigned tid)
{
    struct ap_ba* ba = &ap->sta.ba[tid];
    if (ba->active && ba->stored)
        ba_advance_to(ap, tid, (ba->head_ssn + ba->buf_size) & 0xfffu, 1);
}

static void ba_stop(struct ap* ap, unsigned tid)
{
    struct ap_sta* s = &ap->sta;
    struct ap_ba* ba = &s->ba[tid];
    if (!ba->active)
        return;
    ba_flush_all(ap, tid);
    free(ba->slots);
    memset(ba, 0, sizeof(*ba));
    s->ba_active_mask &= ~(1u << tid);
}

static void ba_flush_expired(struct ap* ap, unsigned tid, long long t)
{
    struct ap_ba* ba = &ap->sta.ba[tid];
    unsigned k;
    if (!ba->active || !ba->stored || !ba->slots)
        return;
    /* scan across the active window: as soon as an occupied slot after a gap has waited >= AP_BA_TIMEOUT_MS,
     * advance head_ssn to that slot and release all contiguous frames starting there */
    for (k = 1; k < ba->buf_size && ba->stored; ++k) {
        const unsigned seq = (ba->head_ssn + k) & 0xfffu;
        const struct ap_ba_slot* sl = &ba->slots[seq % AP_BA_SIZE];
        if (sl->present) {
            if (t - sl->rx_ms >= AP_BA_TIMEOUT_MS) {
                ++ap->sta.ba_flushed;
                ba_advance_to(ap, tid, seq, 0);
                ba_release_in_order(ap, tid);
            }
            break;   /* the earliest buffered frame after head_ssn sets the gap age */
        }
    }
}

static void ba_input(struct ap* ap, unsigned tid, unsigned seq, const unsigned char* da, const unsigned char* sa,
                     const unsigned char* body, unsigned body_n, int prot, int amsdu, unsigned long long pn,
                     long long t)
{
    struct ap_sta* s = &ap->sta;
    struct ap_ba* ba = &s->ba[tid];
    unsigned d, idx;
    struct ap_ba_slot* sl;
    ba->last_rx_ms = t;
    ba_flush_expired(ap, tid, t);
    /* 1. Older than current window head: duplicate retry of an already-delivered (or flushed) MPDU */
    if (seq_less(seq, ba->head_ssn)) {
        ++s->ba_dups;
        return;
    }
    /* 2. Past window end: shift window forward so seq becomes the last slot (head_ssn = seq - buf_size + 1) */
    d = seq_sub(seq, ba->head_ssn);
    if (d >= ba->buf_size) {
        const unsigned new_head = (seq + 4096u - ba->buf_size + 1u) & 0xfffu;
        ba_advance_to(ap, tid, new_head, 1);
        ba_release_in_order(ap, tid);
        if (seq_less(seq, ba->head_ssn)) {
            ++s->ba_dups;
            return;
        }
    }
    /* 3. Fast zero-copy path: in-order arrival with no buffered holes */
    if (seq == ba->head_ssn && !ba->stored) {
        ba->head_ssn = (unsigned short)seq_inc(ba->head_ssn);
        deliver_mpdu_body(ap, tid, da, sa, body, body_n, prot, amsdu, pn);
        return;
    }
    /* 4. Buffer inside window (or fill the gap at head_ssn while later frames wait) */
    idx = seq % AP_BA_SIZE;
    sl = &ba->slots[idx];
    if (sl->present) {
        ++s->ba_dups;
        return;
    }
    if (body_n > sizeof(sl->body))
        return;
    /* early replay sanity against already-released PN floor */
    if (prot && (s->rx_pn_valid >> tid & 1u) && pn <= s->rx_pn[tid]) {
        ++s->rx_replays;
        return;
    }
    if (seq != ba->head_ssn)
        ++s->ba_reordered;
    sl->present = 1;
    sl->amsdu = (unsigned char)!!amsdu;
    sl->prot = (unsigned char)!!prot;
    sl->seq = (unsigned short)seq;
    sl->body_n = body_n;
    sl->pn = pn;
    sl->rx_ms = t;
    memcpy(sl->da, da, 6);
    memcpy(sl->sa, sa, 6);
    if (body_n)
        memcpy(sl->body, body, body_n);
    ++ba->stored;
    ba_release_in_order(ap, tid);
}

void ap_ba_tick(struct ap* ap)
{
    struct ap_sta* s = &ap->sta;
    long long t;
    unsigned tid;
    if (!s->state || !s->ba_active_mask)
        return;
    t = now(ap);
    for (tid = 0; tid < AP_BA_TIDS; ++tid) {
        struct ap_ba* ba = &s->ba[tid];
        if (!ba->active)
            continue;
        if (ba->stored)
            ba_flush_expired(ap, tid, t);
        if (ba->timeout_tu && t - ba->last_rx_ms > ((long long)ba->timeout_tu * 1024LL) / 1000LL)
            ba_stop(ap, tid);
    }
}

/* Block Ack (category 3): ADDBA request (0) and DELBA (2) */
static void action(struct ap* ap, const unsigned char* f, unsigned n)
{
    struct ap_sta* s = &ap->sta;
    unsigned char r[40];
    char m[18];
    if (n < 24 + 2 || f[24] != 3 || s->state < 2 || memcmp(f + 10, s->mac, 6))
        return;
    if (f[25] == 2 && n >= 24 + 6) {   /* DELBA */
        const unsigned param = get16le(f + 26);
        const unsigned tid = (param >> 12) & 0x0fu;
        if ((param & 0x0800u) && tid < AP_BA_TIDS && s->ba[tid].active) {
            say(ap, "%s RX A-MPDU BA stopped on TID %u (DELBA)", mac_text(s->mac, m), tid);
            ba_stop(ap, tid);
        }
        return;
    }
    if (f[25] != 0 || n < 24 + 9)
        return;
    {   /* ADDBA request */
        const unsigned req_param = get16le(f + 27);
        const unsigned timeout_tu = get16le(f + 29);
        const unsigned ssn = (get16le(f + 31) >> 4) & 0xfffu;
        const unsigned tid = (req_param >> 2) & 0x0fu;
        const unsigned req_buf = (req_param >> 6) & 0x3ffu;
        unsigned status = 37;   /* declined unless RX A-MPDU is enabled and Immediate BA on TID 0..7 */
        unsigned resp_param = req_param;
        if (ap->cfg.ampdu_rx && s->ht && (req_param & 0x0002u) && tid < AP_BA_TIDS) {
            struct ap_ba* ba = &s->ba[tid];
            const unsigned win = (req_buf > 0 && req_buf < AP_BA_SIZE) ? req_buf : AP_BA_SIZE;
            if (ba->active)
                ba_flush_all(ap, tid);
            if (!ba->slots)
                ba->slots = (struct ap_ba_slot*)calloc(AP_BA_SIZE, sizeof(struct ap_ba_slot));
            else
                memset(ba->slots, 0, AP_BA_SIZE * sizeof(struct ap_ba_slot));
            if (ba->slots) {
                ba->active = 1;
                ba->head_ssn = (unsigned short)ssn;
                ba->buf_size = (unsigned short)win;
                ba->timeout_tu = (unsigned short)timeout_tu;
                ba->stored = 0;
                ba->last_rx_ms = now(ap);
                s->ba_active_mask |= 1u << tid;
                status = 0;
                /* Clear A-MSDU Supported (bit 0): data_in() drops frames > 2400 B, whereas two full-size
                 * MSDUs in an A-MSDU inside an A-MPDU reach ~3090 B and would be lost after HW ACK. */
                resp_param = 0x0002u | (tid << 2) | (win << 6);
                say(ap, "%s RX A-MPDU BA active on TID %u (SSN %u, win %u)", mac_text(s->mac, m), tid, ssn, win);
            }
        }
        mgmt_header(ap, r, FC_ACTION, f + 10);
        r[24] = 3;          /* Block Ack */
        r[25] = 1;          /* ADDBA response */
        r[26] = f[26];      /* dialog token */
        put16le(r + 27, status);
        put16le(r + 29, resp_param);
        put16le(r + 31, timeout_tu);
        send_mgmt(ap, r, 33);
    }
}

static void mgmt_in(struct ap* ap, const unsigned char* f, unsigned n)
{
    const unsigned sub = f[0] & 0xf0;
    ++ap->rx_mgmt;
    if (sub == FC_PROBE_REQ) {
        probe_req(ap, f, n);
        return;
    }
    if (memcmp(f + 4, ap->cfg.bssid, 6) || memcmp(f + 16, ap->cfg.bssid, 6))
        return;   /* not to us */
    if (ap->sta.state && !memcmp(f + 10, ap->sta.mac, 6))
        ap->sta.last_rx_ms = now(ap);
    switch (sub) {
    case FC_AUTH:
        auth_req(ap, f, n);
        break;
    case FC_ASSOC_REQ:
        assoc_req(ap, f, n, 0);
        break;
    case FC_REASSOC_REQ:
        assoc_req(ap, f, n, 1);
        break;
    case FC_DISASSOC:
    case FC_DEAUTH:
        if (ap->sta.state && !memcmp(f + 10, ap->sta.mac, 6))
            sta_left(ap, n >= 26 ? get16le(f + 24) : 0, sub == FC_DEAUTH ? "deauthenticated" : "disassociated");
        break;
    case FC_ACTION:
        action(ap, f, n);
        break;
    default:
        break;
    }
}

/* ---- data frames in ---- */

/* one MSDU (SNAP + type + payload) from sa to da */
static void msdu_in(struct ap* ap, const unsigned char* da, const unsigned char* sa, const unsigned char* p,
                    unsigned n, int protected_)
{
    unsigned char eth[1600];
    unsigned type;
    if (n < 8 || (memcmp(p, SNAP, 6) && memcmp(p, "\xaa\xaa\x03\x00\x00\xf8", 6)))
        return;
    type = get16be(p + 6);
    if (type == 0x888e) {
        eapol_in(ap, p + 8, n - 8);
        return;
    }
    if (!protected_ || ap->sta.state < 3)
        return;   /* only EAPOL in the clear */
    if (!(da[0] & 1) && memcmp(da, ap->cfg.bssid, 6))
        return;   /* for another station: there is none */
    if (14 + n - 8 > sizeof(eth))
        return;
    memcpy(eth, da, 6);
    memcpy(eth + 6, sa, 6);
    put16be(eth + 12, type);
    memcpy(eth + 14, p + 8, n - 8);
    ap->io.to_stack(ap->io.ctx, eth, 14 + n - 8);
}

/* cfg.hw_pair: the chip's CCMP is not used any more, for this connection and (nbt_wifi.c) those after it */
static void hw_give_up(struct ap* ap, unsigned why)
{
    struct ap_sta* s = &ap->sta;
    s->hw_ccmp = s->hw_ok = 0;
    if (ap->io.event)
        ap->io.event(ap->io.ctx, AP_HW_OFF, s->mac, why);
}

/* cfg.hw_pair: a protected frame of the station's that the chip did not decrypt */
static void hw_missed(struct ap* ap)
{
    struct ap_sta* s = &ap->sta;
    if (!ap->cfg.hw_pair || !s->hw_ccmp)
        return;
    s->hw_ok = 0;
    ++s->hw_rx_failed;
    if (++s->hw_failed > AP_HW_FAILS)
        hw_give_up(ap, AP_HW_FAILING);
}

/* cfg.hw_pair: a frame the chip calls decrypted has an LLC / SNAP header where the data begins (in an A-MSDU: where the
 * first MSDU does) */
static int hw_plain(const unsigned char* f, unsigned hl, unsigned n, int amsdu)
{
    const unsigned at = hl + 8 + (amsdu ? 14 : 0);
    return n >= at + 6 + 8 && !memcmp(f + at, SNAP, 5);
}

static void data_in(struct ap* ap, const unsigned char* f, unsigned n, int hw_decrypted)
{
    struct ap_sta* s = &ap->sta;
    unsigned char plain[2400];
    const unsigned hl = ieee80211_hdrlen(f, n);
    const unsigned sub = f[0] & 0xf0;
    const unsigned qos = (f[0] & 0x80) != 0;
    const unsigned qc_off = (f[1] & 3) == 3 ? 30u : 24u;
    const unsigned tid = qos ? (f[qc_off] & 0x0fu) : 16u;
    const unsigned char* body;
    unsigned body_n;
    unsigned long long pn = 0;
    int prot = 0, amsdu = 0;
    long long t;
    ++ap->rx_data;
    if (!hl || (f[1] & 3) != FC1_TODS || memcmp(f + 4, ap->cfg.bssid, 6))
        return;
    if (!s->state || memcmp(f + 10, s->mac, 6)) {
        send_deauth(ap, f + 10, 7);   /* class 3 frame from a station not associated */
        return;
    }
    t = now(ap);
    s->last_rx_ms = t;
    if (sub == 0x40 || sub == 0xc0)   /* null data, QoS null: only the power management bit */
        return;
    if (f[1] & FC1_PROTECTED) {
        if (s->state < 3 || n > sizeof(plain))
            return;
        if (ap->cfg.hw_pair && hw_decrypted &&
            (!s->hw_ccmp || !hw_plain(f, hl, n, qos && (f[qc_off] & 0x80)) || ccmp_unwrap_hw(f, hl, n, &pn) < 0))
            hw_decrypted = 0;   /* the chip has no key of ours, or what it says is not so: as any other */
        if (hw_decrypted) {
            if (ccmp_unwrap_hw(f, hl, n, &pn) < 0) {
                ++s->rx_bad_mic;
                return;
            }
            ++s->hw_rx_frames;
            if (ap->cfg.hw_pair && (!(s->rx_pn_valid >> tid & 1u) || pn > s->rx_pn[tid])) {   /* no replay */
                ++s->hw_rx_taken;
                s->hw_ok = 1;
                s->hw_failed = 0;
            }
            body = f + hl + 8;
            body_n = n - hl - 16;
        } else {
            const int r = ccmp_decrypt(s->ptk + PTK_TK, f, hl, n, plain, &pn);
            if (r >= 0)
                ++s->sw_rx_frames;
            hw_missed(ap);
            if (r < 0) {
                ++s->rx_bad_mic;
                return;
            }
            body = plain + hl;
            body_n = (unsigned)r - hl;
        }
        prot = 1;
    } else {
        body = f + hl;
        body_n = n - hl;
    }
    if (qos)
        amsdu = (f[qc_off] & 0x80) != 0;
    if (qos && prot && tid < AP_BA_TIDS && s->ba[tid].active && !(get16le(f + 22) & 0x0fu)) {
        ba_input(ap, tid, (get16le(f + 22) >> 4) & 0xfffu, f + 16, f + 10, body, body_n, prot, amsdu, pn, t);
        return;
    }
    deliver_mpdu_body(ap, tid, f + 16, f + 10, body, body_n, prot, amsdu, pn);
}

void ap_rx_ex(struct ap* ap, const unsigned char* f, unsigned n, int hw_decrypted)
{
    struct ap_sta* s = &ap->sta;
    unsigned type;
    if (n < 10)
        return;
    type = (f[0] >> 2) & 3;
    /* the station's power management bit (11.2.3): in its management and data frames to us, also in one that came at the
     * second try only. Until 2026-12-24 those were left out: the stick had acknowledged the frame, so the iPhone took it that
     * we know it dozes (or listens on another channel), and what we sent it then was lost; or that we know it is back, and we
     * kept its frames until its next one. Not in a probe request: it looks for networks then, and is gone from our channel
     * right after it. */
    if (s->state >= 2 && n >= 16 && type != 1 && f[0] != FC_PROBE_REQ && !memcmp(f + 4, ap->cfg.bssid, 6) &&
        !memcmp(f + 10, s->mac, 6)) {
        const int doze = (f[1] & FC1_PM) != 0;
        if (doze != s->dozing) {
            s->dozing = doze;
            if (!doze)
                ps_release(ap, 1);
        }
    }
    if (type == 0 && n >= 24)
        mgmt_in(ap, f, n);
    else if (type == 2)
        data_in(ap, f, n, hw_decrypted);
    else if (f[0] == FC_PSPOLL && n >= 16 && s->state >= 2 && !memcmp(f + 4, ap->cfg.bssid, 6) &&
             !memcmp(f + 10, s->mac, 6)) {
        s->last_rx_ms = now(ap);
        ps_release(ap, 0);
    } else if (f[0] == FC_BAR && n >= 20 && s->state >= 2 && !memcmp(f + 4, ap->cfg.bssid, 6) &&
               !memcmp(f + 10, s->mac, 6)) {
        const unsigned tid = (get16le(f + 16) >> 12) & 0x0fu;
        const unsigned ssn = (get16le(f + 18) >> 4) & 0xfffu;
        s->last_rx_ms = now(ap);
        if (tid < AP_BA_TIDS && s->ba[tid].active && !seq_less(ssn, s->ba[tid].head_ssn)) {
            ba_advance_to(ap, tid, ssn, 1);
            ba_release_in_order(ap, tid);
        }
    } else
        ++ap->rx_other;
}

void ap_rx(struct ap* ap, const unsigned char* f, unsigned n)
{
    ap_rx_ex(ap, f, n, 0);
}

void ap_tick(struct ap* ap)
{
    struct ap_sta* s = &ap->sta;
    const long long t = now(ap);
    char m[18];
    if (!s->state)
        return;
    if (s->ba_active_mask)
        ap_ba_tick(ap);
    if (s->state >= 1 && t - s->last_rx_ms > AP_SILENCE_MS) {
        say(ap, "%s silent for %d s", mac_text(s->mac, m), AP_SILENCE_MS / 1000);
        ap_deauth(ap, 4);   /* inactivity */
        return;
    }
    if (ap->cfg.hw_pair && s->state == 3 && s->hw_ccmp && !s->hw_rx_taken && t - s->connected_ms >= AP_HW_PROOF_MS)
        hw_give_up(ap, AP_HW_NO_PROOF);
    if (s->state == 2 && (s->msg == 1 || s->msg == 3) && t - s->sent_ms > 1000) {
        if (++s->tries > 3) {
            say(ap, "%s did not answer handshake message %d", mac_text(s->mac, m), s->msg);
            ap_deauth(ap, 15);   /* 4-way handshake timeout */
            return;
        }
        say(ap, "%s handshake message %d again (%d)", mac_text(s->mac, m), s->msg, s->tries);
        if (s->msg == 1)
            send_m1(ap);
        else
            send_m3(ap);
    }
}
