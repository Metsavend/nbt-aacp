/* nbt_wifi: the network side of kcompat.h: lists, a small sk_buff, and of mac80211 / cfg80211 the types rtw88's
 * compiled files use (only their members those files read) and its calls (rtw88_glue.c: the ones an access point
 * reaches; the others are never called).
 * SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause (as rtw88)
 * Copyright (C) 2026 ghreyy59
 */
#ifndef NBT_RTW88_KCOMPAT_MAC80211_H
#define NBT_RTW88_KCOMPAT_MAC80211_H

/* ---- linux/list.h ---- */
#define LIST_HEAD_INIT(n) { &(n), &(n) }
#define LIST_HEAD(n) struct list_head n = LIST_HEAD_INIT(n)
static __inline void __list_add(struct list_head* n, struct list_head* prev, struct list_head* next)
{
    next->prev = n;
    n->next = next;
    n->prev = prev;
    prev->next = n;
}
#define list_add(n, h) __list_add(n, h, (h)->next)
#define list_add_tail(n, h) __list_add(n, (h)->prev, h)
static __inline void list_del(struct list_head* e)
{
    e->prev->next = e->next;
    e->next->prev = e->prev;
}
#define list_del_init(e) (list_del(e), INIT_LIST_HEAD(e))
#define list_empty(h) ((h)->next == (h))
#define list_entry(p, t, m) container_of(p, t, m)
#define list_first_entry(h, t, m) list_entry((h)->next, t, m)
#define list_first_entry_or_null(h, t, m) (list_empty(h) ? 0 : list_first_entry(h, t, m))
#define list_for_each_entry(pos, head, m)                                                                             \
    for (pos = list_entry((head)->next, __typeof__(*pos), m); &pos->m != (head);                                    \
         pos = list_entry(pos->m.next, __typeof__(*pos), m))
#define list_for_each_entry_safe(pos, n, head, m)                                                                     \
    for (pos = list_entry((head)->next, __typeof__(*pos), m), n = list_entry(pos->m.next, __typeof__(*pos), m);     \
         &pos->m != (head); pos = n, n = list_entry(n->m.next, __typeof__(*n), m))

/* ---- linux/skbuff.h: one buffer, no fragments ---- */
struct sk_buff {
    struct sk_buff *next, *prev;
    u8 *head, *data;
    unsigned len, tail, end;   /* tail, end: offsets from head */
    u8 cb[48];
    u16 protocol, queue_mapping;
    u32 priority;
};
struct sk_buff_head {
    struct sk_buff *next, *prev;
    u32 qlen;
    spinlock_t lock;
};
static __inline struct sk_buff* dev_alloc_skb(unsigned n)
{
    struct sk_buff* s = (struct sk_buff*)calloc(1, sizeof(*s));
    if (s && !(s->head = (u8*)calloc(1, n ? n : 1))) {
        free(s);
        return 0;
    }
    if (s) {
        s->data = s->head;
        s->end = n;
    }
    return s;
}
#define alloc_skb(n, f) dev_alloc_skb(n)
static __inline void kfree_skb(struct sk_buff* s)
{
    if (s)
        free(s->head);
    free(s);
}
#define dev_kfree_skb(s) kfree_skb(s)
#define dev_kfree_skb_any(s) kfree_skb(s)
#define dev_kfree_skb_irq(s) kfree_skb(s)
#define skb_headroom(s) ((unsigned)((s)->data - (s)->head))
#define skb_tail_pointer(s) ((s)->head + (s)->tail)
static __inline void skb_reserve(struct sk_buff* s, unsigned n)
{
    s->data += n;
    s->tail += n;
}
static __inline void* skb_put(struct sk_buff* s, unsigned n)
{
    void* p = s->head + s->tail;
    s->tail += n;
    s->len += n;
    return p;
}
static __inline void* skb_put_zero(struct sk_buff* s, unsigned n) { return memset(skb_put(s, n), 0, n); }
static __inline void* skb_put_data(struct sk_buff* s, const void* d, unsigned n) { return memcpy(skb_put(s, n), d, n); }
static __inline void* skb_push(struct sk_buff* s, unsigned n)
{
    s->data -= n;
    s->len += n;
    return s->data;
}
static __inline u8* skb_pull(struct sk_buff* s, unsigned n)
{
    s->data += n;
    s->len -= n;
    return s->data;
}
static __inline struct sk_buff* skb_copy(const struct sk_buff* s, gfp_t f)
{
    struct sk_buff* c = dev_alloc_skb(s->end);
    (void)f;
    if (c) {
        memcpy(c->head, s->head, s->end);
        c->data = c->head + (s->data - s->head);
        c->len = s->len;
        c->tail = s->tail;
        memcpy(c->cb, s->cb, sizeof(c->cb));
    }
    return c;
}
static __inline void skb_queue_head_init(struct sk_buff_head* q)
{
    q->next = q->prev = (struct sk_buff*)q;
    q->qlen = 0;
}
static __inline void skb_queue_tail(struct sk_buff_head* q, struct sk_buff* s)
{
    s->next = (struct sk_buff*)q;
    s->prev = q->prev;
    q->prev->next = s;
    q->prev = s;
    ++q->qlen;
}
static __inline void skb_unlink(struct sk_buff* s, struct sk_buff_head* q)
{
    s->prev->next = s->next;
    s->next->prev = s->prev;
    --q->qlen;
}
static __inline struct sk_buff* skb_dequeue(struct sk_buff_head* q)
{
    struct sk_buff* s = q->qlen ? q->next : 0;
    if (s)
        skb_unlink(s, q);
    return s;
}
#define skb_queue_empty(q) ((q)->qlen == 0)
#define __skb_queue_tail(q, s) skb_queue_tail(q, s)
#define __skb_unlink(s, q) skb_unlink(s, q)
#define skb_peek(q) ((q)->qlen ? (q)->next : 0)
#define skb_reset_tail_pointer(s) ((s)->tail = (unsigned)((s)->data - (s)->head))
#define skb_queue_len(q) ((q)->qlen)
#define skb_queue_walk_safe(q, s, t)                                                                                  \
    for (s = (q)->next, t = s->next; s != (struct sk_buff*)(q); s = t, t = s->next)
static __inline void skb_queue_purge(struct sk_buff_head* q)
{
    struct sk_buff* s;
    while ((s = skb_dequeue(q)) != 0)
        kfree_skb(s);
}

/* ---- linux/etherdevice.h ---- */
#define ETH_ALEN 6
#define ETH_P_PAE 0x888e
#define ether_addr_copy(d, s) memcpy(d, s, ETH_ALEN)
#define ether_addr_equal(a, b) (!memcmp(a, b, ETH_ALEN))
#define eth_zero_addr(a) memset(a, 0, ETH_ALEN)
#define eth_broadcast_addr(a) memset(a, 0xff, ETH_ALEN)
#define is_multicast_ether_addr(a) (((const u8*)(a))[0] & 1)
static __inline bool is_broadcast_ether_addr(const u8* a) { return (a[0] & a[1] & a[2] & a[3] & a[4] & a[5]) == 0xff; }
static __inline bool is_zero_ether_addr(const u8* a) { return !(a[0] | a[1] | a[2] | a[3] | a[4] | a[5]); }
#define is_valid_ether_addr(a) (!is_multicast_ether_addr(a) && !is_zero_ether_addr(a))
void eth_random_addr(u8* a);

/* ---- odds and ends ---- */
#define U8_MAX 0xff
#define S8_MAX 127
#define S8_MIN (-128)
#define U16_MAX 0xffff
#define U32_MAX 0xffffffffu
#define ENOTSUPP 524
#define min3(a, b, c) min(min(a, b), c)
#define max3(a, b, c) max(max(a, b), c)
#define bcd2bin(x) (((u8)(x) & 15) + ((u8)(x) >> 4) * 10)   /* lib/bcd.c: of the low byte (phy.c passes val >> 8 * i) */
#define __le16_to_cpu(x) ((u16)(x))
#define le64_get_bits(v, m) ((u64)FIELD_GET(m, v))
enum led_brightness { LED_OFF = 0, LED_ON = 1, LED_FULL = 255 };
#define wake_up(q) ((void)0)
/* the waits for a firmware report: BT coexistence's queries and leaving LPS (a station's), not an access point's */
#define wait_event_timeout(q, cond, t) ((cond) ? 1 : 0)
#define wait_for_completion_timeout(c, t) ((c)->done ? 1UL : 0UL)

/* ---- mac80211 / cfg80211 ---- */
#define IEEE80211_NUM_ACS 4
#define IEEE80211_NUM_TIDS 16
#define IEEE80211_MAX_SSID_LEN 32
#define IEEE80211_MAX_DATA_LEN 2304
#define IEEE80211_HT_MCS_MASK_LEN 10
#define IEEE80211_HT_MPDU_DENSITY_2 4
#define NL80211_MAX_SUPP_RATES 32
#define NUM_NL80211_BANDS 4
#define NL80211_BANDS NUM_NL80211_BANDS
#define IEEE80211_IFACE_ITER_NORMAL 0
#define IEEE80211_CHAN_DISABLED 0x1
#define IEEE80211_CHAN_NO_IR 0x2
#define IEEE80211_CHAN_RADAR 0x8
#define IEEE80211_CHAN_NO_80MHZ 0x80
#define NL80211_SCAN_FLAG_RANDOM_ADDR 0x8
#define NL80211_SCAN_FLAG_RANDOM_SN (1 << 11)
#define RATE_INFO_FLAGS_MCS 0x1
#define RATE_INFO_FLAGS_VHT_MCS 0x2
#define RATE_INFO_FLAGS_SHORT_GI 0x4
enum rate_info_bw { RATE_INFO_BW_20 = 0, RATE_INFO_BW_5, RATE_INFO_BW_10, RATE_INFO_BW_40, RATE_INFO_BW_80,
                    RATE_INFO_BW_160 };
enum nl80211_band { NL80211_BAND_2GHZ, NL80211_BAND_5GHZ, NL80211_BAND_60GHZ, NL80211_BAND_6GHZ };
enum nl80211_chan_width { NL80211_CHAN_WIDTH_20_NOHT, NL80211_CHAN_WIDTH_20, NL80211_CHAN_WIDTH_40,
                          NL80211_CHAN_WIDTH_80, NL80211_CHAN_WIDTH_80P80, NL80211_CHAN_WIDTH_160 };
enum nl80211_iftype { NL80211_IFTYPE_UNSPECIFIED, NL80211_IFTYPE_ADHOC, NL80211_IFTYPE_STATION, NL80211_IFTYPE_AP,
                      NL80211_IFTYPE_AP_VLAN, NL80211_IFTYPE_WDS, NL80211_IFTYPE_MONITOR,
                      NL80211_IFTYPE_MESH_POINT };
enum nl80211_dfs_regions { NL80211_DFS_UNSET, NL80211_DFS_FCC, NL80211_DFS_ETSI, NL80211_DFS_JP };
enum nl80211_cqm_rssi_threshold_event { NL80211_CQM_RSSI_THRESHOLD_EVENT_LOW,
                                        NL80211_CQM_RSSI_THRESHOLD_EVENT_HIGH };
enum ieee80211_ac_numbers { IEEE80211_AC_VO, IEEE80211_AC_VI, IEEE80211_AC_BE, IEEE80211_AC_BK };
enum ieee80211_sta_rx_bandwidth { IEEE80211_STA_RX_BW_20, IEEE80211_STA_RX_BW_40, IEEE80211_STA_RX_BW_80,
                                  IEEE80211_STA_RX_BW_160 };
struct ieee80211_channel { enum nl80211_band band; u32 center_freq; u16 hw_value; u32 flags; int max_power; };
struct cfg80211_chan_def { struct ieee80211_channel* chan; enum nl80211_chan_width width; u32 center_freq1,
                           center_freq2; };
struct ieee80211_tx_queue_params { u16 txop, cw_min, cw_max; u8 aifs; bool acm, uapsd, mu_edca; };
struct cfg80211_sched_scan_plan { u32 interval, iterations; };
struct ieee80211_hdr { __le16 frame_control, duration_id; u8 addr1[ETH_ALEN], addr2[ETH_ALEN], addr3[ETH_ALEN];
                       __le16 seq_ctrl; u8 addr4[ETH_ALEN]; } __packed;
struct rate_info { u16 flags, legacy; u8 mcs, nss, bw, he_gi, he_dcm, he_ru_alloc, n_bonded_ch, eht_gi, eht_ru_alloc; };
struct led_classdev { int x; };
/* the members rtw88 uses, named and typed as in Linux 6.18 (include/net/cfg80211.h, mac80211.h, linux/ieee80211*.h) */
struct ieee80211_conf { u32 flags; int power_level; struct cfg80211_chan_def chandef; };
#define IEEE80211_CONF_IDLE (1 << 2)
struct ieee80211_mcs_info { u8 rx_mask[IEEE80211_HT_MCS_MASK_LEN]; __le16 rx_highest; u8 tx_params, reserved[3]; } __packed;
struct ieee80211_vht_mcs_info { __le16 rx_mcs_map, rx_highest, tx_mcs_map, tx_highest; } __packed;
struct ieee80211_sta_ht_cap { u16 cap; bool ht_supported; u8 ampdu_factor, ampdu_density; struct ieee80211_mcs_info mcs; };
struct ieee80211_sta_vht_cap { bool vht_supported; u32 cap; struct ieee80211_vht_mcs_info vht_mcs; };
struct ieee80211_rate { u32 flags; u16 bitrate, hw_value, hw_value_short; };
struct ieee80211_supported_band { struct ieee80211_channel* channels; struct ieee80211_rate* bitrates;
                                  enum nl80211_band band; int n_channels, n_bitrates;
                                  struct ieee80211_sta_ht_cap ht_cap; struct ieee80211_sta_vht_cap vht_cap; };
struct ieee80211_iface_limit { u16 max, types; };
struct ieee80211_iface_combination { const struct ieee80211_iface_limit* limits; u32 num_different_channels;
                                     u16 max_interfaces; u8 n_limits; };
enum nl80211_sar_type { NL80211_SAR_TYPE_POWER };
struct cfg80211_sar_freq_ranges { u32 start_freq, end_freq; };
struct cfg80211_sar_capa { enum nl80211_sar_type type; u32 num_freq_ranges;
                           const struct cfg80211_sar_freq_ranges* freq_ranges; };
struct cfg80211_sar_sub_specs { s32 power; u32 freq_range_index; };
struct cfg80211_sar_specs { enum nl80211_sar_type type; u32 num_sub_specs; struct cfg80211_sar_sub_specs sub_specs[]; };
enum nl80211_reg_initiator { NL80211_REGDOM_SET_BY_CORE, NL80211_REGDOM_SET_BY_USER, NL80211_REGDOM_SET_BY_DRIVER,
                             NL80211_REGDOM_SET_BY_COUNTRY_IE };
struct regulatory_request { enum nl80211_reg_initiator initiator; char alpha2[3]; enum nl80211_dfs_regions dfs_region; };
#define REGULATORY_STRICT_REG BIT(1)
#define REGULATORY_COUNTRY_IE_IGNORE BIT(4)
struct wiphy { struct ieee80211_supported_band* bands[NUM_NL80211_BANDS]; u16 interface_modes, max_scan_ie_len;
               u32 flags, features, available_antennas_tx, available_antennas_rx, rts_threshold, regulatory_flags;
               u8 max_scan_ssids; const struct ieee80211_iface_combination* iface_combinations;
               int n_iface_combinations; const struct cfg80211_sar_capa* sar_capa;
               void (*reg_notifier)(struct wiphy* wiphy, struct regulatory_request* request);
               struct ieee80211_hw* hw; };   /* hw: wiphy_to_ieee80211_hw() */
#define wiphy_to_ieee80211_hw(w) ((w)->hw)
int regulatory_hint(struct wiphy* wiphy, const char* alpha2);
struct ieee80211_hw { struct ieee80211_conf conf; struct wiphy* wiphy; void* priv; int extra_tx_headroom, vif_data_size,
                      sta_data_size, txq_data_size; u16 queues; };
struct cfg80211_bitrate_mask { struct { u32 legacy; u8 ht_mcs[IEEE80211_HT_MCS_MASK_LEN]; u16 vht_mcs[8]; }
                               control[NUM_NL80211_BANDS]; };
struct ieee80211_mu_group_data { u8 membership[8], position[16]; };
struct ieee80211_bss_conf { const u8* bssid; u16 beacon_int, aid; u8 dtim_period; bool use_short_slot; u32 basic_rates;
                            s32 cqm_rssi_thold; u32 cqm_rssi_hyst; bool enable_beacon;
                            struct ieee80211_mu_group_data mu_group; };
struct ieee80211_vif_cfg { bool assoc, ps; u16 aid; };
struct ieee80211_vif { enum nl80211_iftype type; struct ieee80211_bss_conf bss_conf; struct ieee80211_vif_cfg cfg;
                       u8 addr[ETH_ALEN]; bool p2p; u32 driver_flags; struct ieee80211_txq* txq;
                       u8 drv_priv[] __aligned(sizeof(void*)); };
#define IEEE80211_VIF_BEACON_FILTER BIT(0)
#define IEEE80211_VIF_SUPPORTS_CQM_RSSI BIT(1)
#define ieee80211_vif_type_p2p(vif) ((vif)->type)
struct ieee80211_sta_agg { u16 max_amsdu_len, max_rc_amsdu_len, max_tid_amsdu_len[IEEE80211_NUM_TIDS]; };
struct ieee80211_link_sta { struct ieee80211_sta* sta; u8 addr[ETH_ALEN]; u32 supp_rates[NUM_NL80211_BANDS]; struct ieee80211_sta_ht_cap ht_cap;
                            struct ieee80211_sta_vht_cap vht_cap; struct ieee80211_sta_agg agg;
                            enum ieee80211_sta_rx_bandwidth bandwidth; };
struct ieee80211_sta { u8 addr[ETH_ALEN]; u16 aid; bool wme, tdls; struct ieee80211_link_sta deflink;
                       struct ieee80211_txq* txq[IEEE80211_NUM_TIDS + 1]; u8 drv_priv[] __aligned(sizeof(void*)); };
struct ieee80211_key_conf { u32 cipher; u8 icv_len, iv_len, hw_key_idx; s8 keyidx; u16 flags; s8 link_id; u8 keylen;
                             u8 key[]; };
#define IEEE80211_KEY_FLAG_GENERATE_IV BIT(1)
#define IEEE80211_KEY_FLAG_GENERATE_MMIC BIT(2)
#define IEEE80211_KEY_FLAG_PAIRWISE BIT(3)
#define IEEE80211_KEY_FLAG_SW_MGMT_TX BIT(4)
enum set_key_cmd { SET_KEY, DISABLE_KEY };
enum ieee80211_ampdu_mlme_action { IEEE80211_AMPDU_RX_START, IEEE80211_AMPDU_RX_STOP, IEEE80211_AMPDU_TX_START,
                                   IEEE80211_AMPDU_TX_STOP_CONT, IEEE80211_AMPDU_TX_STOP_FLUSH,
                                   IEEE80211_AMPDU_TX_STOP_FLUSH_CONT, IEEE80211_AMPDU_TX_OPERATIONAL };
#define IEEE80211_AMPDU_TX_START_IMMEDIATE 1
struct ieee80211_ampdu_params { enum ieee80211_ampdu_mlme_action action; struct ieee80211_sta* sta; u16 tid, ssn,
                                buf_size; bool amsdu; u16 timeout; };
#define ieee80211_stop_tx_ba_cb_irqsafe(vif, ra, tid) ((void)0)
struct station_info { u64 filled; struct rate_info txrate; };
#define NL80211_STA_INFO_TX_BITRATE 8
enum ieee80211_reconfig_type { IEEE80211_RECONFIG_TYPE_RESTART, IEEE80211_RECONFIG_TYPE_SUSPEND };
#define IEEE80211_RC_BW_CHANGED BIT(0)
#define IEEE80211_CONF_CHANGE_CHANNEL BIT(6)
#define IEEE80211_CONF_CHANGE_IDLE BIT(8)
#define BSS_CHANGED_ASSOC (1 << 0)
#define BSS_CHANGED_ERP_SLOT (1 << 3)
#define BSS_CHANGED_BEACON_INT (1 << 6)
#define BSS_CHANGED_BSSID (1 << 7)
#define BSS_CHANGED_BEACON (1 << 8)
#define BSS_CHANGED_BEACON_ENABLED (1 << 9)
#define BSS_CHANGED_CQM (1 << 10)
#define BSS_CHANGED_PS (1 << 17)
#define BSS_CHANGED_MU_GROUPS (1 << 23)
#define FIF_ALLMULTI (1 << 1)
#define FIF_FCSFAIL (1 << 2)
#define FIF_BCN_PRBRESP_PROMISC (1 << 4)
#define FIF_OTHER_BSS (1 << 6)
#define WLAN_CIPHER_SUITE_AES_CMAC 0x000fac06
#define WLAN_CIPHER_SUITE_GCMP 0x000fac08
#define WLAN_CIPHER_SUITE_GCMP_256 0x000fac09
#define WLAN_CIPHER_SUITE_CCMP_256 0x000fac0a
#define WLAN_CIPHER_SUITE_BIP_GMAC_128 0x000fac0b
#define WLAN_CIPHER_SUITE_BIP_GMAC_256 0x000fac0c
#define WLAN_CIPHER_SUITE_BIP_CMAC_256 0x000fac0d
struct ieee80211_tx_control { struct ieee80211_sta* sta; };
struct ieee80211_txq;
struct ieee80211_scan_request;
struct ieee80211_prep_tx_info;
/* the driver's entry points, as mac80211 calls them (rtw88's mac80211.c fills them, rtw88_glue.c calls them) */
struct ieee80211_ops {
    void (*tx)(struct ieee80211_hw* hw, struct ieee80211_tx_control* control, struct sk_buff* skb);
    int (*start)(struct ieee80211_hw* hw);
    void (*stop)(struct ieee80211_hw* hw, bool suspend);
    int (*add_interface)(struct ieee80211_hw* hw, struct ieee80211_vif* vif);
    int (*change_interface)(struct ieee80211_hw* hw, struct ieee80211_vif* vif, enum nl80211_iftype t, bool p2p);
    void (*remove_interface)(struct ieee80211_hw* hw, struct ieee80211_vif* vif);
    int (*config)(struct ieee80211_hw* hw, int radio_idx, u32 changed);
    void (*bss_info_changed)(struct ieee80211_hw* hw, struct ieee80211_vif* vif, struct ieee80211_bss_conf* info,
                             u64 changed);
    int (*start_ap)(struct ieee80211_hw* hw, struct ieee80211_vif* vif, struct ieee80211_bss_conf* link_conf);
    void (*stop_ap)(struct ieee80211_hw* hw, struct ieee80211_vif* vif, struct ieee80211_bss_conf* link_conf);
    void (*configure_filter)(struct ieee80211_hw* hw, unsigned changed_flags, unsigned* total_flags, u64 multicast);
    int (*set_tim)(struct ieee80211_hw* hw, struct ieee80211_sta* sta, bool set);
    int (*set_key)(struct ieee80211_hw* hw, enum set_key_cmd cmd, struct ieee80211_vif* vif, struct ieee80211_sta* sta,
                   struct ieee80211_key_conf* key);
    int (*hw_scan)(struct ieee80211_hw* hw, struct ieee80211_vif* vif, struct ieee80211_scan_request* req);
    void (*cancel_hw_scan)(struct ieee80211_hw* hw, struct ieee80211_vif* vif);
    void (*sw_scan_start)(struct ieee80211_hw* hw, struct ieee80211_vif* vif, const u8* mac_addr);
    void (*sw_scan_complete)(struct ieee80211_hw* hw, struct ieee80211_vif* vif);
    int (*set_rts_threshold)(struct ieee80211_hw* hw, int radio_idx, u32 value);
    int (*sta_add)(struct ieee80211_hw* hw, struct ieee80211_vif* vif, struct ieee80211_sta* sta);
    int (*sta_remove)(struct ieee80211_hw* hw, struct ieee80211_vif* vif, struct ieee80211_sta* sta);
    void (*link_sta_rc_update)(struct ieee80211_hw* hw, struct ieee80211_vif* vif, struct ieee80211_link_sta* link_sta,
                               u32 changed);
    void (*sta_statistics)(struct ieee80211_hw* hw, struct ieee80211_vif* vif, struct ieee80211_sta* sta,
                           struct station_info* sinfo);
    int (*conf_tx)(struct ieee80211_hw* hw, struct ieee80211_vif* vif, unsigned link_id, u16 ac,
                   const struct ieee80211_tx_queue_params* params);
    int (*ampdu_action)(struct ieee80211_hw* hw, struct ieee80211_vif* vif, struct ieee80211_ampdu_params* params);
    void (*flush)(struct ieee80211_hw* hw, struct ieee80211_vif* vif, u32 queues, bool drop);
    int (*set_antenna)(struct ieee80211_hw* hw, int radio_idx, u32 tx_ant, u32 rx_ant);
    int (*get_antenna)(struct ieee80211_hw* hw, int radio_idx, u32* tx_ant, u32* rx_ant);
    int (*set_bitrate_mask)(struct ieee80211_hw* hw, struct ieee80211_vif* vif, const struct cfg80211_bitrate_mask* mask);
    void (*mgd_prepare_tx)(struct ieee80211_hw* hw, struct ieee80211_vif* vif, struct ieee80211_prep_tx_info* info);
    const void *add_chanctx, *remove_chanctx, *change_chanctx, *switch_vif_chanctx;   /* mac80211's emulation: unused */
    void (*reconfig_complete)(struct ieee80211_hw* hw, enum ieee80211_reconfig_type reconfig_type);
    void (*wake_tx_queue)(struct ieee80211_hw* hw, struct ieee80211_txq* txq);
    bool (*can_aggregate_in_amsdu)(struct ieee80211_hw* hw, struct sk_buff* head, struct sk_buff* skb);
    int (*set_sar_specs)(struct ieee80211_hw* hw, const struct cfg80211_sar_specs* sar);
};
#define ieee80211_emulate_add_chanctx 0
#define ieee80211_emulate_remove_chanctx 0
#define ieee80211_emulate_change_chanctx 0
#define ieee80211_emulate_switch_vif_chanctx 0
/* skb->cb; control and status kept apart (Linux overlaps them in a union, rtw88 never needs both at once) */
struct ieee80211_tx_info { u32 flags; struct { struct ieee80211_vif* vif; struct ieee80211_key_conf* hw_key; u8 use_rts:1; }
                           control; struct { void* status_driver_data[16 / sizeof(void*)]; } status; };
#define IEEE80211_SKB_CB(skb) ((struct ieee80211_tx_info*)(skb)->cb)
#define IEEE80211_TX_CTL_REQ_TX_STATUS BIT(0)
#define IEEE80211_TX_CTL_NO_ACK BIT(2)
#define IEEE80211_TX_STAT_NOACK_TRANSMITTED BIT(31)
#define IEEE80211_MAX_MPDU_LEN_VHT_11454 11454
#define IEEE80211_TX_CTL_AMPDU BIT(6)
#define IEEE80211_TX_STAT_ACK BIT(9)
struct ieee80211_rx_status { u64 mactime; u32 flag; u16 freq; u8 encoding:3, bw:4; u8 rate_idx, nss, band; s8 signal;
                             u8 chains; s8 chain_signal[4]; };
#define RX_FLAG_DECRYPTED BIT(1)
#define RX_FLAG_FAILED_FCS_CRC BIT(5)
#define RX_FLAG_NO_SIGNAL_VAL BIT(8)
#define RX_FLAG_MACTIME_START (2 << 16)
#define RX_FLAG_NO_PSDU BIT(29)
enum mac80211_rx_encoding { RX_ENC_LEGACY = 0, RX_ENC_HT, RX_ENC_VHT };
struct ieee80211_hdr_3addr { __le16 frame_control, duration_id; u8 addr1[ETH_ALEN], addr2[ETH_ALEN], addr3[ETH_ALEN];
                             __le16 seq_ctrl; } __packed;
struct ieee80211_mgmt { __le16 frame_control, duration; u8 da[ETH_ALEN], sa[ETH_ALEN], bssid[ETH_ALEN]; __le16 seq_ctrl;
                        union { struct { __le64 timestamp; __le16 beacon_int, capab_info; u8 variable[0]; } __packed beacon,
                                probe_resp; } u; } __packed;
#define WLAN_CIPHER_SUITE_WEP40 0x000fac01
#define WLAN_CIPHER_SUITE_TKIP 0x000fac02
#define WLAN_CIPHER_SUITE_CCMP 0x000fac04
#define WLAN_CIPHER_SUITE_WEP104 0x000fac05
#define IEEE80211_CHAN_NO_HT40MINUS BIT(5)
#define IEEE80211_HT_CAP_LDPC_CODING 0x0001
#define IEEE80211_HT_CAP_SUP_WIDTH_20_40 0x0002
#define IEEE80211_HT_CAP_SGI_20 0x0020
#define IEEE80211_HT_CAP_SGI_40 0x0040
#define IEEE80211_HT_CAP_TX_STBC 0x0080
#define IEEE80211_HT_CAP_RX_STBC 0x0300
#define IEEE80211_HT_CAP_RX_STBC_SHIFT 8
#define IEEE80211_HT_CAP_MAX_AMSDU 0x0800
#define IEEE80211_HT_CAP_DSSSCCK40 0x1000
#define IEEE80211_HT_MCS_TX_DEFINED 0x01
#define IEEE80211_HT_MAX_AMPDU_64K 3
#define IEEE80211_VHT_CAP_MAX_MPDU_LENGTH_11454 0x00000002
#define IEEE80211_VHT_CAP_RXLDPC 0x00000010
#define IEEE80211_VHT_CAP_SHORT_GI_80 0x00000020
#define IEEE80211_VHT_CAP_TXSTBC 0x00000080
#define IEEE80211_VHT_CAP_RXSTBC_1 0x00000100
#define IEEE80211_VHT_CAP_RXSTBC_MASK 0x00000700
#define IEEE80211_VHT_CAP_SU_BEAMFORMER_CAPABLE 0x00000800
#define IEEE80211_VHT_CAP_SU_BEAMFORMEE_CAPABLE 0x00001000
#define IEEE80211_VHT_CAP_BEAMFORMEE_STS_SHIFT 13
#define IEEE80211_VHT_CAP_SOUNDING_DIMENSIONS_SHIFT 16
#define IEEE80211_VHT_CAP_SOUNDING_DIMENSIONS_MASK (7 << IEEE80211_VHT_CAP_SOUNDING_DIMENSIONS_SHIFT)
#define IEEE80211_VHT_CAP_MU_BEAMFORMER_CAPABLE 0x00080000
#define IEEE80211_VHT_CAP_MU_BEAMFORMEE_CAPABLE 0x00100000
#define IEEE80211_VHT_CAP_HTC_VHT 0x00400000
#define IEEE80211_VHT_CAP_MAX_A_MPDU_LENGTH_EXPONENT_MASK (7 << 23)
enum ieee80211_vht_mcs_support { IEEE80211_VHT_MCS_SUPPORT_0_7, IEEE80211_VHT_MCS_SUPPORT_0_8,
                                 IEEE80211_VHT_MCS_SUPPORT_0_9, IEEE80211_VHT_MCS_NOT_SUPPORTED };
enum ieee80211_smps_mode { IEEE80211_SMPS_AUTOMATIC, IEEE80211_SMPS_OFF, IEEE80211_SMPS_STATIC, IEEE80211_SMPS_DYNAMIC };
#define WIPHY_FLAG_SUPPORTS_TDLS BIT(15)
#define WIPHY_FLAG_TDLS_EXTERNAL_SETUP BIT(16)
#define NL80211_FEATURE_SCAN_RANDOM_MAC_ADDR (1 << 29)
/* rtw_register_hw's, never called here (nbt_wifi is the only user) */
#define ieee80211_hw_set(hw, flag) ((void)0)
#define wiphy_ext_feature_set(wiphy, f) ((void)0)
#define SET_IEEE80211_PERM_ADDR(hw, addr) ((void)0)
#define IEEE80211_STYPE_NULLFUNC 0x0040
#define IEEE80211_STYPE_QOS_NULLFUNC 0x00c0
#define ieee80211_is_any_nullfunc(fc)                                                                                     (((fc) & (IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE)) == (IEEE80211_FTYPE_DATA | IEEE80211_STYPE_NULLFUNC) ||        ((fc) & (IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE)) == (IEEE80211_FTYPE_DATA | IEEE80211_STYPE_QOS_NULLFUNC))
#define ieee80211_tx_info_clear_status(i) memset(&(i)->status, 0, sizeof((i)->status))
/* rtw_register_hw's, rtw_fw_recovery's and the aggregation work's: not used (nbt_wifi is the only user, no A-MPDU yet) */
#define ieee80211_register_hw(hw) 0
#define ieee80211_unregister_hw(hw) ((void)0)
#define ieee80211_restart_hw(hw) ((void)0)
#define ieee80211_iter_keys_rcu(hw, vif, it, data) ((void)0)
#define ieee80211_start_tx_ba_session(sta, tid, t) (-EOPNOTSUPP)
#define ieee80211_request_smps(vif, link, m) ((void)0)
/* mac80211's own Tx queues: nbt_wifi hands every frame to rtw_ops.tx */
#define ieee80211_tx_dequeue(hw, txq) ((struct sk_buff*)0)
#define ieee80211_txq_get_depth(txq, cnt, bytes) (*(cnt) = 0)
#define timer_container_of(var, t, field) container_of(t, __typeof__(*(var)), field)
#define skb_get_queue_mapping(skb) ((skb)->queue_mapping)
struct ieee80211_txq { struct ieee80211_vif* vif; struct ieee80211_sta* sta; u8 tid, ac;
                       u8 drv_priv[] __aligned(sizeof(void*)); };
struct cfg80211_ssid { u8 ssid[IEEE80211_MAX_SSID_LEN]; u8 ssid_len; };
struct cfg80211_match_set { struct cfg80211_ssid ssid; };
struct cfg80211_scan_request { int n_ssids; struct cfg80211_ssid* ssids; u32 n_channels; const u8* ie; size_t ie_len;
                               u16 duration; bool duration_mandatory, no_cck; u32 flags; u8 mac_addr[ETH_ALEN],
                               mac_addr_mask[ETH_ALEN]; struct ieee80211_channel* channels[]; };
struct ieee80211_scan_ies { const u8* ies[NUM_NL80211_BANDS]; size_t len[NUM_NL80211_BANDS]; const u8* common_ies;
                            size_t common_ie_len; };
struct ieee80211_scan_request { struct ieee80211_scan_ies ies; struct cfg80211_scan_request req; };
struct cfg80211_scan_info { u64 scan_start_tsf; u8 tsf_bssid[ETH_ALEN]; bool aborted; };
#define cfg80211_ssid_eq(a, b) ((a)->ssid_len == (b)->ssid_len && !memcmp((a)->ssid, (b)->ssid, (a)->ssid_len))
u32 cfg80211_calculate_bitrate(struct rate_info* r);
#define IEEE80211_FCTL_FTYPE 0x000c
#define IEEE80211_FCTL_STYPE 0x00f0
#define IEEE80211_FCTL_TODS 0x0100
#define IEEE80211_FCTL_FROMDS 0x0200
#define IEEE80211_FTYPE_MGMT 0x0000
#define IEEE80211_FTYPE_CTL 0x0004
#define IEEE80211_FTYPE_DATA 0x0008
#define IEEE80211_STYPE_BEACON 0x0080
#define IEEE80211_STYPE_PROBE_RESP 0x0050
#define IEEE80211_SCTL_SEQ 0xfff0
static __inline bool ieee80211_has_tods(__le16 fc) { return (fc & IEEE80211_FCTL_TODS) != 0; }
static __inline bool ieee80211_has_fromds(__le16 fc) { return (fc & IEEE80211_FCTL_FROMDS) != 0; }
#define ieee80211_is_mgmt(fc) (((fc) & IEEE80211_FCTL_FTYPE) == IEEE80211_FTYPE_MGMT)
#define ieee80211_is_ctl(fc) (((fc) & IEEE80211_FCTL_FTYPE) == IEEE80211_FTYPE_CTL)
#define ieee80211_is_data(fc) (((fc) & IEEE80211_FCTL_FTYPE) == IEEE80211_FTYPE_DATA)
#define ieee80211_is_beacon(fc) (((fc) & (IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE)) == IEEE80211_STYPE_BEACON)
#define ieee80211_is_probe_resp(fc)                                                                                   \
    (((fc) & (IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE)) == IEEE80211_STYPE_PROBE_RESP)
/* linux/average.h: an exponentially weighted moving average, as the kernel's */
#define DECLARE_EWMA(name, _precision, _weight_rcp)                                                                   \
    struct ewma_##name { unsigned long internal; };                                                                 \
    static __inline void ewma_##name##_init(struct ewma_##name* e) { e->internal = 0; }                              \
    static __inline unsigned long ewma_##name##_read(struct ewma_##name* e) { return e->internal >> (_precision); }  \
    static __inline void ewma_##name##_add(struct ewma_##name* e, unsigned long val)                                 \
    {                                                                                                               \
        unsigned long in = e->internal, w = ilog2(_weight_rcp), p = _precision;                                     \
        e->internal = in ? (((in << w) - in) + (val << p)) >> w : (val << p);                                       \
    }
struct ieee80211_regdomain;
struct cfg80211_wowlan;
struct cfg80211_pkt_pattern;
struct cfg80211_sched_scan_request;

/* what rtw88's compiled files call in mac80211 (rtw88_glue.c) */
struct sk_buff* ieee80211_beacon_get_tim(struct ieee80211_hw* hw, struct ieee80211_vif* vif, u16* tim_offset,
                                         u16* tim_length, unsigned link_id);
struct ieee80211_sta* ieee80211_find_sta(struct ieee80211_vif* vif, const u8* addr);
#define ieee80211_find_sta_by_ifaddr(hw, addr, localaddr) ieee80211_find_sta(0, addr)
int ieee80211_channel_to_frequency(int chan, enum nl80211_band band);
#define ieee80211_tx_status_irqsafe(hw, skb) kfree_skb(skb)   /* mac80211 frees a sent frame that wants no report */
/* a station's (reserved pages, beacon filter) and the scan's: never called for an access point */
#define ieee80211_nullfunc_get(hw, vif, link_id, qos_ok) ((struct sk_buff*)0)
#define ieee80211_pspoll_get(hw, vif) ((struct sk_buff*)0)
#define ieee80211_probereq_get(hw, src, ssid, ssid_len, tailroom) ((struct sk_buff*)0)
#define ieee80211_proberesp_get(hw, vif) ((struct sk_buff*)0)
#define ieee80211_cqm_rssi_notify(vif, e, level, gfp) ((void)0)
#define ieee80211_connection_loss(vif) ((void)0)
#define ieee80211_scan_completed(hw, info) ((void)0)
#define ieee80211_stop_queues(hw) ((void)0)
#define ieee80211_wake_queues(hw) ((void)0)
#define get_random_mask_addr(buf, addr, mask) ((void)0)
#define cfg80211_get_ies_channel_number(ie, ielen, band) 0
#define ieee80211_free_txskb(hw, skb) kfree_skb(skb)
#define ieee80211_purge_tx_queue(hw, q) skb_queue_purge(q)
struct ieee80211_hw* ieee80211_alloc_hw(size_t priv_len, const struct ieee80211_ops* ops);
void ieee80211_free_hw(struct ieee80211_hw* hw);
void ieee80211_rx_irqsafe(struct ieee80211_hw* hw, struct sk_buff* skb);
#define SET_IEEE80211_DEV(hw, d) ((void)0)
#define ieee80211_queue_work(hw, w) rtw88_queue_work(w, 0)
#define ieee80211_queue_delayed_work(hw, d, delay) rtw88_queue_work(&(d)->work, delay)
void ieee80211_iterate_active_interfaces_atomic(struct ieee80211_hw* hw, u32 flags,
                                                void (*it)(void* data, u8* mac, struct ieee80211_vif* vif),
                                                void* data);
void ieee80211_iterate_stations_atomic(struct ieee80211_hw* hw, void (*it)(void* data, struct ieee80211_sta* sta),
                                       void* data);

#endif
