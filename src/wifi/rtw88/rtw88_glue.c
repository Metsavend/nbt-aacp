/* nbt_wifi: Linux's rtw88 (downloaded unchanged) on nbt_wifi's stick and access point (rtw88_nbt.h): what rtw88's
 * files call outside themselves (kcompat.h: USB, mac80211, work, time), and mac80211's part, for one access point
 * and one station.
 * SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause (as rtw88)
 * Copyright (C) 2026 ghreyy59
 *
 * One lock around every entry into rtw88. Its works run in order when due, at the end of each entry (rtw88_nbt_rx()
 * comes at least every 500 ms). USB: a bulk-out urb completes before usb_submit_urb() returns; the bulk-in urbs wait
 * in order for rtw88_nbt_rx(). Received frames go to nbt_wifi once the lock is let go, so that its answers can come
 * straight back in through rtw88_nbt_tx().
 */
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include "main.h"
#include "reg.h"
#include "rtw8822b.h"
#include "usb.h"
#include "../wifi_ap.h"
#include "../wifi_usb.h"
#include "rtw88_nbt.h"

extern bool* rtw88_param_switch_usb_mode;   /* usb.c's module parameter switch_usb_mode */
struct workqueue_struct rtw88_wq;

static pthread_mutex_t g_m = PTHREAD_MUTEX_INITIALIZER;
static struct {
    struct wusb* u;
    const u8* fw;
    unsigned fw_size;
    int gone, ap;
    unsigned failed;             /* bulk-out transfers */
    enum nl80211_band band;
    struct usb_device udev;
    struct usb_host_endpoint ep[5];
    struct usb_host_interface alt;
    struct usb_interface intf;
    struct ieee80211_hw* hw;
    struct ieee80211_vif* vif;   /* added to rtw88 */
    struct ieee80211_sta* sta;   /* added to rtw88 */
    struct urb* in;              /* bulk-in urbs submitted, oldest first */
    struct work_struct* works;   /* queued, oldest first */
    struct sk_buff_head rx;      /* frames for nbt_wifi */
    u8 beacon[512];
    unsigned beacon_n;
    u8 peer[ETH_ALEN];           /* the last (re)association request's station, and its rates */
    u32 peer_rates;
    u8 gtk_mem[sizeof(struct ieee80211_key_conf) + 16] __aligned(8);
    u8 ptk_mem[sizeof(struct ieee80211_key_conf) + 16] __aligned(8);
    int gtk_set, ptk_set;
} g;

static struct ieee80211_key_conf* gtk_conf(void)
{
    return (struct ieee80211_key_conf*)g.gtk_mem;
}

static struct ieee80211_key_conf* ptk_conf(void)
{
    return (struct ieee80211_key_conf*)g.ptk_mem;
}

static void clear_ptk_locked(void)
{
    if (g.ptk_set && g.hw && g.vif) {
        rtw_ops.set_key(g.hw, DISABLE_KEY, g.vif, g.sta, ptk_conf());
        g.ptk_set = 0;
    }
}

static void clear_gtk_locked(void)
{
    if (g.gtk_set && g.hw && g.vif) {
        rtw_ops.set_key(g.hw, DISABLE_KEY, g.vif, 0, gtk_conf());
        g.gtk_set = 0;
    }
}

/* ---- time, bits, work ---- */

long long rtw88_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

void rtw88_udelay(unsigned us)
{
    if (us < 1000)
        wusb_spin_us(us);
    else
        usleep(us);
}

void rtw88_msleep(unsigned ms)
{
    usleep(ms * 1000);
}

unsigned long rtw88_find_bit(const unsigned long* a, unsigned long n, unsigned long from, int set)
{
    while (from < n && test_bit((int)from, a) != set)
        ++from;
    return from < n ? from : n;
}

void eth_random_addr(u8* a)   /* an efuse without a MAC address (rtw_chip_efuse_info_setup): a random local one */
{
    int i;
    srand((unsigned)rtw88_ms());
    for (i = 0; i < ETH_ALEN; ++i)
        a[i] = (u8)rand();
    a[0] = (u8)((a[0] & 0xfe) | 0x02);
}

void rtw88_queue_work(struct work_struct* w, unsigned long delay_ms)
{
    struct work_struct** p = &g.works;
    if (w->pending)   /* queue_work(), queue_delayed_work(): a queued work stays as it is */
        return;
    while (*p)
        p = &(*p)->next;
    w->pending = 1;
    w->due = rtw88_ms() + (long long)delay_ms;
    w->next = 0;
    *p = w;
}

bool rtw88_cancel_work(struct work_struct* w)
{
    struct work_struct** p;
    for (p = &g.works; *p; p = &(*p)->next)
        if (*p == w) {
            *p = w->next;
            w->pending = 0;
            return 1;
        }
    return 0;
}

static void run_works(void)
{
    int n;
    for (n = 0; n < 64; ++n) {   /* a work queuing itself again at once waits for the next entry */
        const long long t = rtw88_ms();
        struct work_struct** p = &g.works;
        struct work_struct* w;
        while (*p && (*p)->due > t)
            p = &(*p)->next;
        if (!(w = *p))
            return;
        *p = w->next;
        w->pending = 0;
        w->func(w);
    }
}

/* ---- firmware, regulatory ---- */

int request_firmware_nowait(struct module* m, bool uevent, const char* name, struct device* dev, gfp_t gfp, void* ctx,
                            void (*cont)(const struct firmware* fw, void* ctx))
{
    static struct firmware fw;   /* nbt_wifi read it and checked its size and SHA-256 */
    (void)m, (void)uevent, (void)name, (void)dev, (void)gfp;
    fw.data = g.fw;
    fw.size = g.fw_size;
    cont(&fw, ctx);
    return 0;
}

/* a request as cfg80211 hands it to the driver, the DFS region from the regulatory database as wiphy_update_regulatory()
 * sets it (net/wireless/reg.c): wireless-regdb's db.txt, fetched 2026-12-15 (SHA-256 9316bec2e12dba95...8eaf) */
static void regd(struct wiphy* w, const char* a, enum nl80211_reg_initiator by)
{
    static const char* const dfs[] = {"",   /* NL80211_DFS_FCC, ETSI, JP */
        "AEARASBBBFBMBNBRBSCACFCICNCOCRCUCXDMDOECFMGDGHGUHNHTJMKYLBMHMNMOMPMUMXMYNIPAPEPGPHPRPWPYRWSGSNSVTCTHTTTWUGUSUY"
        "VEVIVNVU",
        "ADAFAIALAMANATAUAWAZBABEBGBHBLBTBWBYCHCYCZDEDKEEEGESETFIFOFRGBGEGFGIGLGPGRHKHRHUIEILIMIQIRISITJOKEKHKNKWKZLCLI"
        "LKLSLTLULVMAMCMDMEMFMKMQMRMTMVMWNANGNLNONZOMPFPLPMPTQARERORSSASESISKSMSRSXSYTDTGTNTRTZUAUZVAVCWFWSYTZAZW",
        "BDBOBZCLDZJPKPKRNP"};
    struct regulatory_request r;
    const char* t;
    int i;
    memset(&r, 0, sizeof(r));
    r.initiator = by;
    r.alpha2[0] = a[0];
    r.alpha2[1] = a[1];
    for (i = 1; i < 4; ++i)
        for (t = dfs[i]; *t; t += 2)
            if (t[0] == a[0] && t[1] == a[1])
                r.dfs_region = (enum nl80211_dfs_regions)i;
    w->reg_notifier(w, &r);
}

int regulatory_hint(struct wiphy* w, const char* alpha2)   /* rtw_regd_hint(): the country in the efuse */
{
    regd(w, alpha2, NL80211_REGDOM_SET_BY_DRIVER);
    return 0;
}

/* ---- mac80211 ---- */

struct ieee80211_hw* ieee80211_alloc_hw(size_t priv_len, const struct ieee80211_ops* ops)
{
    struct both {
        struct ieee80211_hw hw;
        struct wiphy wiphy;
    }* b = (struct both*)calloc(1, ALIGN(sizeof(struct both), 16) + priv_len);
    (void)ops;   /* rtw_ops, called by name */
    if (!b)
        return 0;
    b->hw.wiphy = &b->wiphy;
    b->hw.priv = (char*)b + ALIGN(sizeof(struct both), 16);
    b->wiphy.hw = &b->hw;
    b->wiphy.rts_threshold = (u32)-1;   /* cfg80211's default (net/wireless/core.c): no RTS */
    return &b->hw;
}

void ieee80211_free_hw(struct ieee80211_hw* hw)
{
    free(hw);
}

static const u8* find_ie(const u8* p, unsigned n, unsigned id)
{
    unsigned at;
    for (at = 0; at + 2 <= n && at + 2 + p[at + 1] <= n; at += 2u + p[at + 1])
        if (p[at] == id)
            return p + at;
    return 0;
}

/* the (Extended) Supported Rates elements as mac80211's bitmap over the band's rates; basic: those marked basic */
static u32 rates(const u8* p, unsigned n, int basic)
{
    const struct ieee80211_supported_band* sb = g.hw->wiphy->bands[g.band];
    unsigned at, k;
    int i;
    u32 r = 0;
    for (at = 0; sb && at + 2 <= n && at + 2 + p[at + 1] <= n; at += 2u + p[at + 1])
        for (k = 0; (p[at] == 1 || p[at] == 50) && k < p[at + 1]; ++k)
            for (i = 0; i < sb->n_bitrates; ++i)
                if (sb->bitrates[i].bitrate == (p[at + 2 + k] & 0x7f) * 5 && (!basic || p[at + 2 + k] & 0x80))
                    r |= 1u << i;
    return r;
}

struct sk_buff* ieee80211_beacon_get_tim(struct ieee80211_hw* hw, struct ieee80211_vif* vif, u16* tim_offset,
                                         u16* tim_length, unsigned link_id)
{
    struct sk_buff* s = g.beacon_n ? dev_alloc_skb(g.beacon_n) : 0;
    const u8* tim = g.beacon_n ? find_ie(g.beacon + 36, g.beacon_n - 36, 5) : 0;
    (void)hw, (void)vif, (void)tim_length, (void)link_id;   /* rtw88 asks for no length */
    if (s)
        skb_put_data(s, g.beacon, g.beacon_n);
    if (tim_offset)   /* from the frame's start, as mac80211's */
        *tim_offset = tim ? (u16)(tim - g.beacon) : 0;
    return s;
}

struct ieee80211_sta* ieee80211_find_sta(struct ieee80211_vif* vif, const u8* addr)
{
    (void)vif;
    return g.sta && ether_addr_equal(g.sta->addr, addr) ? g.sta : 0;
}

void ieee80211_iterate_active_interfaces_atomic(struct ieee80211_hw* hw, u32 flags,
                                                void (*it)(void* data, u8* mac, struct ieee80211_vif* vif),
                                                void* data)
{
    (void)hw, (void)flags;
    if (g.vif)
        it(data, g.vif->addr, g.vif);
}

void ieee80211_iterate_stations_atomic(struct ieee80211_hw* hw, void (*it)(void* data, struct ieee80211_sta* sta),
                                       void* data)
{
    (void)hw;
    if (g.sta)
        it(data, g.sta);
}

int ieee80211_channel_to_frequency(int chan, enum nl80211_band band)
{
    return band == NL80211_BAND_5GHZ ? 5000 + 5 * chan : chan == 14 ? 2484 : 2407 + 5 * chan;
}

u32 cfg80211_calculate_bitrate(struct rate_info* r)   /* cfg80211's, for legacy and HT rates (no VHT here): 100 kbit/s */
{
    static const int m[8] = {1, 2, 3, 4, 6, 8, 9, 10};
    int b;
    if (!(r->flags & RATE_INFO_FLAGS_MCS))
        return r->legacy;
    b = (r->bw == RATE_INFO_BW_40 ? 13500000 : 6500000) * m[r->mcs & 7] * ((r->mcs >> 3) + 1);
    if (r->flags & RATE_INFO_FLAGS_SHORT_GI)
        b = b / 9 * 10;
    return (u32)(b + 50000) / 100000;
}

void ieee80211_rx_irqsafe(struct ieee80211_hw* hw, struct sk_buff* s)
{
    const struct ieee80211_rx_status* st = (const struct ieee80211_rx_status*)s->cb;
    const u8* f = s->data;
    (void)hw;
    if (s->len < 4 + 10 || st->flag & RX_FLAG_FAILED_FCS_CRC) {   /* mac80211 drops them too */
        kfree_skb(s);
        return;
    }
    s->len -= 4;   /* the FCS (rtw88: IEEE80211_HW_RX_INCLUDES_FCS) */
    if (s->len >= 28 && (f[0] == 0x00 || f[0] == 0x20)) {   /* (re)association request: rates for rtw88_nbt_sta() */
        const unsigned at = f[0] ? 34 : 28;
        memcpy(g.peer, f + 10, ETH_ALEN);
        g.peer_rates = s->len > at ? rates(f + at, s->len - at, 0) : 0;
    }
    skb_queue_tail(&g.rx, s);
}

/* ---- linux/usb.h over wifi_usb.h: rtw88's requests are all 0x05 with index 0 (usb.c) ---- */

int usb_control_msg(struct usb_device* d, unsigned pipe, u8 request, u8 type, u16 value, u16 index, void* data, u16 size,
                    int timeout_ms)
{
    const int rc = g.gone ? ENXIO : wusb_reg(g.u, type & USB_DIR_IN, value, data, size);
    (void)d, (void)pipe, (void)request, (void)index, (void)timeout_ms;
    if (rc == ENXIO)
        g.gone = 1;
    return rc == ENXIO ? -ENODEV : rc ? -EIO : size;
}

int usb_submit_urb(struct urb* u, gfp_t f)
{
    int rc;
    (void)f;
    if (g.gone)
        return -ENODEV;
    if (u->pipe & USB_DIR_IN) {
        struct urb** p = &g.in;
        while (*p)
            p = &(*p)->next;
        u->next = 0;
        *p = u;
        return 0;
    }
    rc = wusb_out(g.u, u->pipe - 1, u->transfer_buffer, u->transfer_buffer_length, 1000);   /* endpoint i + 1 */
    /* whole bulk packets (512 bytes at high speed, 1024 at SuperSpeed): a zero-length one ends the transfer, as a
     * host controller does for URB_ZERO_PACKET (rtw88 asks for it: the chip stalls without, Linux 07ce9fa6ab0e) */
    if (!rc && u->transfer_flags & URB_ZERO_PACKET &&
        !(u->transfer_buffer_length % (g.udev.speed == USB_SPEED_SUPER ? 1024u : 512u)))
        rc = wusb_out(g.u, u->pipe - 1, u->transfer_buffer, 0, 1000);
    if (rc == ENXIO) {
        g.gone = 1;
        return -ENODEV;
    }
    g.failed += rc != 0;
    u->status = rc ? -EIO : 0;
    u->actual_length = rc ? 0 : u->transfer_buffer_length;
    (u->complete)(u);
    return 0;
}

void usb_kill_urb(struct urb* u)
{
    struct urb** p;
    for (p = &g.in; *p; p = &(*p)->next)
        if (*p == u) {
            *p = u->next;
            u->status = -ENOENT;
            u->actual_length = 0;
            (u->complete)(u);
            return;
        }
}

/* ---- nbt_wifi's access point (rtw88_nbt.h), driven as mac80211 drives it for hostapd ---- */

int rtw88_nbt_start(struct wusb* u, const unsigned char* fw, unsigned fw_size, unsigned channel, const char* country,
                    unsigned char mac[6])
{
    static struct usb_device_id id;
    struct ieee80211_supported_band* sb = 0;
    struct rtw_dev* d = 0;
    unsigned i, nout = wusb_nout(u);
    u8 v = 0;
    int rc;
    pthread_mutex_lock(&g_m);
    memset(&g, 0, sizeof(g));
    skb_queue_head_init(&g.rx);
    g.u = u;
    g.fw = fw;
    g.fw_size = fw_size;
    g.band = channel > 14 ? NL80211_BAND_5GHZ : NL80211_BAND_2GHZ;
    wusb_reg(u, 1, REG_SYS_CFG2 + 3, &v, 1);   /* 0x20 in USB 3 mode, as rtw_usb_switch_mode_new() reads it */
    g.udev.speed = v == 0x20 ? USB_SPEED_SUPER : USB_SPEED_HIGH;
    g.ep[0].desc.bEndpointAddress = USB_DIR_IN | 1;
    g.ep[0].desc.bmAttributes = 2;
    for (i = 0; i < nout && i < 4; ++i) {
        g.ep[1 + i].desc.bEndpointAddress = (u8)(1 + i);
        g.ep[1 + i].desc.bmAttributes = 2;
    }
    g.alt.desc.bNumEndpoints = (u8)(1 + i);
    g.alt.endpoint = g.ep;
    g.intf.altsetting = &g.alt;
    g.intf.udev = &g.udev;
    id.driver_info = (unsigned long)&rtw8822b_hw_spec;
    *rtw88_param_switch_usb_mode = false;   /* no switch to USB 3 mode (the stick would plug in again): USB 2 port */
    rc = rtw_usb_probe(&g.intf, &id);
    if (!rc) {
        g.hw = (struct ieee80211_hw*)usb_get_intfdata(&g.intf);
        d = (struct rtw_dev*)g.hw->priv;
        rtw88_log("chip %08x (cut %u), %u RF paths, RFE %u, crystal %02x: starting it", d->hal.chip_version,
                  d->hal.cut_version, d->hal.rf_path_num, d->efuse.rfe_option, d->efuse.crystal_cap);
        rc = rtw_ops.start(g.hw);
        if (!rc) {
            /* rtw_core_start() resets REG_RCR from d->hal.rcr, clearing BIT_ACF (BIT(13)) and BIT_VHT_DACK (BIT(26))
             * that rtw8822b_mac_init() set in WLAN_RCR_CFG. Restore them and filter RXFLTMAP1 to BAR (0x84, bit 8)
             * and PS-Poll (0xA4, bit 10) so hardware BlockAck works and PS-Poll / BAR reach nbt_wifi without ACK spam. */
            d->hal.rcr |= BIT(13) | BIT_VHT_DACK;
            rtw_write16(d, REG_RXFLTMAP1, (u16)(BIT(8) | BIT(10)));
            rtw_write32(d, REG_RCR, d->hal.rcr);
        }
    }
    if (!rc) {   /* the firmware took the start's mailbox commands (car 2026-12-16: it took none, the chip had powered
                  * down, kcompat.h's __LITTLE_ENDIAN; the access point was reported up all the same): else the chip
                  * is started again */
        u8 box;
        if (read_poll_timeout(rtw_read8, box, !(box & 0xf), 1000, 100000, false, d, REG_HMETFR)) {
            rtw88_log("the firmware takes no commands (mailbox %02x, MCU %04x, functions %04x): not started", box,
                      rtw_read16(d, REG_MCUFW_CTRL), rtw_read16(d, REG_SYS_FUNC_EN));
            rc = -EIO;
        }
    }
    if (!rc) {   /* the country as "iw reg set" gives it; a country in the efuse comes first (rtw88's regd.c) */
        regd(g.hw->wiphy, country, NL80211_REGDOM_SET_BY_USER);
        rtw88_log("regulatory domain %.2s for %s, DFS region %d, USB %s", d->regd.regulatory->alpha2, country,
                  (int)d->regd.dfs_region, g.udev.speed == USB_SPEED_SUPER ? "3" : "2");
        g.vif = (struct ieee80211_vif*)calloc(1, sizeof(*g.vif) + (size_t)g.hw->vif_data_size);
        rc = g.vif ? 0 : -ENOMEM;
    }
    if (!rc) {
        g.vif->type = NL80211_IFTYPE_AP;
        memcpy(g.vif->addr, d->efuse.addr, ETH_ALEN);
        g.vif->bss_conf.bssid = g.vif->addr;
        if ((rc = rtw_ops.add_interface(g.hw, g.vif)) != 0) {
            free(g.vif);
            g.vif = 0;
        }
    }
    if (!rc) {
        sb = g.hw->wiphy->bands[g.band];
        for (i = 0; sb && i < (unsigned)sb->n_channels && sb->channels[i].hw_value != channel; ++i)
            ;
        rc = sb && i < (unsigned)sb->n_channels ? 0 : -EINVAL;
    }
    if (!rc) {   /* HT 40 MHz on ch 36 (36+40, 5190 MHz center) for 2x2 RTL8812BU, else HT 20 MHz */
        g.hw->conf.chandef.chan = &sb->channels[i];
        if (channel == 36) {
            g.hw->conf.chandef.width = NL80211_CHAN_WIDTH_40;
            g.hw->conf.chandef.center_freq1 = sb->channels[i].center_freq + 10;
        } else {
            g.hw->conf.chandef.width = NL80211_CHAN_WIDTH_20;
            g.hw->conf.chandef.center_freq1 = sb->channels[i].center_freq;
        }
        rc = rtw_ops.config(g.hw, -1, IEEE80211_CONF_CHANGE_CHANNEL);
        memcpy(mac, g.vif->addr, ETH_ALEN);
    }
    run_works();
    if (!rc && g.gone)
        rc = -ENODEV;
    pthread_mutex_unlock(&g_m);
    return rc;
}

int rtw88_nbt_beacon(const unsigned char* b, unsigned n)
{
    /* the access point's own EDCA as hostapd's tx_queue_data0..3 defaults (aifs, cw_min, cw_max, TXOP in 32 us), in
     * rtw88's queue order VO VI BE BK; the beacon's WMM element is the stations' */
    static const u16 edca[4][4] = {{1, 3, 7, 47}, {1, 7, 15, 94}, {3, 15, 63, 0}, {7, 15, 1023, 0}};
    struct ieee80211_bss_conf* bc;
    int rc = -1, i;
    pthread_mutex_lock(&g_m);
    if (g.vif && n >= 36 && n <= sizeof(g.beacon)) {
        memcpy(g.beacon, b, n);
        g.beacon_n = n;
        bc = &g.vif->bss_conf;
        if (!g.ap) {   /* as ieee80211_start_ap(), the rest from the beacon itself */
            const u8* tim = find_ie(b + 36, n - 36, 5);
            bc->beacon_int = get_unaligned_le16(b + 32);
            bc->dtim_period = tim && tim[1] >= 2 ? tim[3] : 1;
            bc->basic_rates = rates(b + 36, n - 36, 1);
            bc->use_short_slot = g.band == NL80211_BAND_5GHZ || (get_unaligned_le16(b + 34) & 0x0400);
            bc->enable_beacon = 1;
            rtw_ops.start_ap(g.hw, g.vif, bc);
            /* no BSS_CHANGED_BSSID: mac80211 sends none for an access point (the register stays 0, as in Linux) */
            rtw_ops.bss_info_changed(g.hw, g.vif, bc, BSS_CHANGED_BEACON_INT | BSS_CHANGED_BEACON |
                                                       BSS_CHANGED_BEACON_ENABLED);
            for (i = 0; i < 4; ++i) {
                struct ieee80211_tx_queue_params q;
                memset(&q, 0, sizeof(q));
                q.aifs = (u8)edca[i][0];
                q.cw_min = edca[i][1];
                q.cw_max = edca[i][2];
                q.txop = edca[i][3];
                rtw_ops.conf_tx(g.hw, g.vif, 0, (u16)i, &q);
            }
            g.ap = 1;
        } else
            rtw_ops.set_tim(g.hw, 0, 0);   /* the beacon into the chip again (rtw88's update_beacon_work) */
        run_works();
        rc = g.gone ? -1 : 0;
    }
    pthread_mutex_unlock(&g_m);
    return rc;
}

void rtw88_nbt_beacon_enable(int on)
{
    pthread_mutex_lock(&g_m);
    if (g.ap) {
        g.vif->bss_conf.enable_beacon = (bool)!!on;
        rtw_ops.bss_info_changed(g.hw, g.vif, &g.vif->bss_conf, BSS_CHANGED_BEACON_ENABLED);
        run_works();
    }
    pthread_mutex_unlock(&g_m);
}

int rtw88_nbt_tx(const unsigned char* f, unsigned n, int hw_encrypt)
{
    static const u8 ac[8] = {IEEE80211_AC_BE, IEEE80211_AC_BK, IEEE80211_AC_BK, IEEE80211_AC_BE,   /* ieee802_1d_to_ac */
                             IEEE80211_AC_VI, IEEE80211_AC_VI, IEEE80211_AC_VO, IEEE80211_AC_VO};
    struct ieee80211_tx_control c;
    struct sk_buff* s;
    int rc = -1;
    pthread_mutex_lock(&g_m);
    if (g.ap && !g.gone && n >= 24) {
        struct ieee80211_key_conf* hw_key = 0;
        if (hw_encrypt) {
            hw_key = (f[4] & 1) ? (g.gtk_set ? gtk_conf() : 0) : (g.ptk_set ? ptk_conf() : 0);
            if (!hw_key) {   /* never transmit an unencrypted frame when caller expected hardware CCMP */
                pthread_mutex_unlock(&g_m);
                return -1;
            }
        }
        if ((s = dev_alloc_skb((unsigned)g.hw->extra_tx_headroom + n)) != 0) {
            skb_reserve(s, (unsigned)g.hw->extra_tx_headroom);
            skb_put_data(s, f, n);
            IEEE80211_SKB_CB(s)->control.vif = g.vif;
            IEEE80211_SKB_CB(s)->control.hw_key = hw_key;
            s->priority = (f[0] & 0x8c) == 0x88 && n >= 26 ? f[24] & 7u : 0;   /* a QoS data frame's TID */
            s->queue_mapping = ac[s->priority];
            c.sta = ieee80211_find_sta(g.vif, f + 4);
            rtw_ops.tx(g.hw, &c, s);
            run_works();   /* rtw88's tx work: out on its bulk-out pipe now */
            rc = g.gone ? -1 : 0;
        }
    }
    pthread_mutex_unlock(&g_m);
    return rc;
}

void rtw88_nbt_sta(const struct ap_sta* s, int joined)
{
    struct ieee80211_sta* sta;
    pthread_mutex_lock(&g_m);
    clear_ptk_locked();
    if (g.sta) {
        rtw_ops.sta_remove(g.hw, g.vif, g.sta);
        free(g.sta);
        g.sta = 0;
    }
    if (joined && g.vif && !g.gone &&
        (sta = (struct ieee80211_sta*)calloc(1, sizeof(*sta) + (size_t)g.hw->sta_data_size)) != 0) {
        memcpy(sta->addr, s->mac, ETH_ALEN);
        sta->aid = (u16)s->aid;
        sta->wme = (bool)!!s->qos;
        sta->deflink.sta = sta;
        memcpy(sta->deflink.addr, s->mac, ETH_ALEN);
        sta->deflink.supp_rates[g.band] = ether_addr_equal(g.peer, s->mac) ? g.peer_rates : 0;
        sta->deflink.bandwidth = s->ht40 ? IEEE80211_STA_RX_BW_40 : IEEE80211_STA_RX_BW_20;
        if (s->ht) {   /* HT 20/40 MHz, 1x1 or 2x2 MIMO */
            sta->deflink.ht_cap.ht_supported = 1;
            sta->deflink.ht_cap.cap = (s->sgi20 ? IEEE80211_HT_CAP_SGI_20 : 0) |
                                      (s->ht40 ? IEEE80211_HT_CAP_SUP_WIDTH_20_40 : 0) |
                                      (s->sgi40 ? IEEE80211_HT_CAP_SGI_40 : 0);
            sta->deflink.ht_cap.ampdu_factor = IEEE80211_HT_MAX_AMPDU_64K;
            sta->deflink.ht_cap.ampdu_density = IEEE80211_HT_MPDU_DENSITY_2;
            sta->deflink.ht_cap.mcs.rx_mask[0] = 0xff;
            if (s->ht2ss)
                sta->deflink.ht_cap.mcs.rx_mask[1] = 0xff;
        }
        if (rtw_ops.sta_add(g.hw, g.vif, sta))
            free(sta);
        else
            g.sta = sta;
    }
    run_works();
    pthread_mutex_unlock(&g_m);
}

int rtw88_nbt_set_keys(const unsigned char ptk_tk[16], const unsigned char gtk[16])
{
    int rc = -1;
    pthread_mutex_lock(&g_m);
    if (g.ap && g.vif && g.sta && !g.gone) {
        struct ieee80211_key_conf* gk = gtk_conf();
        struct ieee80211_key_conf* pk = ptk_conf();
        clear_ptk_locked();
        if (!g.gtk_set && gtk) {
            memset(g.gtk_mem, 0, sizeof(g.gtk_mem));
            gk->cipher = WLAN_CIPHER_SUITE_CCMP;
            gk->iv_len = 8;
            gk->icv_len = 8;
            gk->keyidx = 1;
            gk->keylen = 16;
            memcpy(gk->key, gtk, 16);
            if (!rtw_ops.set_key(g.hw, SET_KEY, g.vif, 0, gk))
                g.gtk_set = 1;
        }
        memset(g.ptk_mem, 0, sizeof(g.ptk_mem));
        pk->cipher = WLAN_CIPHER_SUITE_CCMP;
        pk->iv_len = 8;
        pk->icv_len = 8;
        pk->keyidx = 0;
        pk->flags = IEEE80211_KEY_FLAG_PAIRWISE;
        pk->keylen = 16;
        memcpy(pk->key, ptk_tk, 16);
        rc = rtw_ops.set_key(g.hw, SET_KEY, g.vif, g.sta, pk);
        if (!rc) {
            g.ptk_set = 1;
            rtw88_log("hardware CCMP active (PTK CAM %u, GTK CAM %u)", (unsigned)pk->hw_key_idx,
                      g.gtk_set ? (unsigned)gk->hw_key_idx : 99u);
        }
        run_works();
        if (g.gone)
            rc = -ENODEV;
    }
    pthread_mutex_unlock(&g_m);
    return rc;
}

void rtw88_nbt_clear_ptk(void)
{
    pthread_mutex_lock(&g_m);
    clear_ptk_locked();
    run_works();
    pthread_mutex_unlock(&g_m);
}

void rtw88_nbt_stats(int* dbm, unsigned* rate, unsigned* failed)
{
    pthread_mutex_lock(&g_m);
    struct rtw_sta_info* si = g.sta ? (struct rtw_sta_info*)g.sta->drv_priv : 0;
    *dbm = si ? (int)ewma_rssi_read(&si->avg_rssi) - 100 : 0;
    *rate = si ? si->ra_report.bit_rate : 0;
    *failed = g.failed;
    pthread_mutex_unlock(&g_m);
}

int rtw88_nbt_rx(void (*frame)(const unsigned char* f, unsigned n, int hw_decrypted))
{
    struct sk_buff_head q;
    struct sk_buff* s;
    struct urb* u;
    int n = 0, k = 0;
    pthread_mutex_lock(&g_m);
    if ((u = g.gone ? 0 : g.in) != 0)
        g.in = u->next;
    pthread_mutex_unlock(&g_m);
    if (!u) {
        usleep(100000);
        return g.gone ? -1 : 0;
    }
    n = wusb_in(g.u, u->transfer_buffer, u->transfer_buffer_length, 500);
    pthread_mutex_lock(&g_m);
    if (n > 0) {
        u->status = 0;
        u->actual_length = (u32)n;
        (u->complete)(u);   /* rtw88 queues it for its rx work and submits the urb again */
    } else {
        u->next = g.in;   /* nothing (500 ms) or gone: first again */
        g.in = u;
        if (n < 0)
            g.gone = 1;
    }
    run_works();
    skb_queue_head_init(&q);
    while ((s = skb_dequeue(&g.rx)) != 0)
        skb_queue_tail(&q, s);
    n = g.gone ? -1 : 0;
    pthread_mutex_unlock(&g_m);
    while ((s = skb_dequeue(&q)) != 0) {
        const struct ieee80211_rx_status* st = (const struct ieee80211_rx_status*)s->cb;
        frame(s->data, s->len, (st->flag & RX_FLAG_DECRYPTED) != 0);
        kfree_skb(s);
        ++k;
    }
    return n < 0 ? -1 : k;
}

void rtw88_nbt_stop(void)
{
    pthread_mutex_lock(&g_m);
    if (g.hw) {
        struct rtw_dev* d = (struct rtw_dev*)g.hw->priv;
        struct ieee80211_sta* sta = g.sta;
        struct ieee80211_vif* vif = g.vif;
        clear_ptk_locked();
        clear_gtk_locked();
        if (sta)
            rtw_ops.sta_remove(g.hw, vif, sta);
        g.sta = 0;
        if (g.ap) {
            vif->bss_conf.enable_beacon = 0;
            rtw_ops.bss_info_changed(g.hw, vif, &vif->bss_conf, BSS_CHANGED_BEACON_ENABLED);
            rtw_ops.stop_ap(g.hw, vif, &vif->bss_conf);
        }
        if (vif)
            rtw_ops.remove_interface(g.hw, vif);
        g.vif = 0;
        if (test_bit(RTW_FLAG_RUNNING, d->flags))
            rtw_ops.stop(g.hw, false);
        rtw_usb_disconnect(&g.intf);   /* frees hw */
        free(sta);
        free(vif);
    }
    skb_queue_purge(&g.rx);
    memset(&g, 0, sizeof(g));   /* the works still queued went with rtw88's memory */
    pthread_mutex_unlock(&g_m);
}
