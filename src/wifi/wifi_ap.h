/* nbt_wifi: the access point - one station (the iPhone), WPA2-PSK with CCMP, 802.11a/g + HT 20 MHz, WMM, no
 * aggregation (block ack requests are declined), legacy power save (TIM, PS-Poll). No I/O of its own: frames go out
 * and events up through struct ap_io (nbt_wifi.c on the stick, test_wifi_host.c with synthetic frames).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 * (license and the section 7 permission for the head unit's libraries: NOTICE.md, "GPLv3 parts")
 */
#ifndef NBT_WIFI_AP_H
#define NBT_WIFI_AP_H

struct ap_cfg {
    char ssid[33];
    char passphrase[64];
    char country[3];
    unsigned channel;           /* 36 (5 GHz) or 1..13 */
    unsigned char bssid[6];
    unsigned beacon_tu;         /* the beacon interval (100) */
    int ht_40;                  /* 40 MHz HT40+ (ch 36+40) on 2x2 RTL8812BU */
    int ht_2ss;                 /* 2 spatial streams (MCS 0..15) on 2x2 RTL8812BU */
    int ampdu_rx;               /* 1: accept RX ADDBA (Block Ack + 32-slot reorder buffer) on QoS TIDs 0..7 */
    int hw_pair;                /* 1: sta.hw_ccmp is for the station's own key alone, and is watched (AP_HW_*) */
};

enum { AP_JOINED = 1,     /* associated (WPA2 starts) */
       AP_CONNECTED,      /* the 4-way handshake is done: data flows */
       AP_LEFT,           /* disassociated / deauthenticated / timed out: reason in the event */
       AP_BEACON_CHANGED, /* the beacon changed (TIM): push ap_beacon() into the chip again */
       AP_HW_OFF          /* cfg.hw_pair: the chip's CCMP is not used any more (hw_ccmp is 0 by now): AP_HW_* in the event */
};

/* the frame's rate for the chip (RTWN_RIDX_*: 4 = OFDM 6 Mbit/s, 11 = OFDM 54, 12 + n = HT MCS n) */
#define AP_RATE_OFDM6 4
#define AP_RATE_OFDM54 11
#define AP_RATE_MCS(n) (12 + (n))

struct ap_io {
    void* ctx;
    /* an 802.11 frame out (header first, no FCS): mgmt 1 = a management frame, mcast 1 = no ACK; rate; sgi = short
     * guard interval; 0, -1 */
    int (*send)(void* ctx, const unsigned char* frame, unsigned n, int mgmt, int mcast, unsigned rate, int sgi);
    void (*to_stack)(void* ctx, const unsigned char* eth, unsigned n);   /* an Ethernet frame from the station */
    void (*event)(void* ctx, int ev, const unsigned char mac[6], unsigned arg);   /* AP_*; arg: AID / reason */
    void (*log)(void* ctx, const char* text);
    void (*random)(void* ctx, unsigned char* out, unsigned n);
    long long (*now_ms)(void* ctx);
};

#define AP_PSQ 64               /* frames kept for a dozing station */
#define AP_BA_TIDS 8            /* WMM QoS TIDs 0..7 eligible for RX Block Ack */
#define AP_BA_SIZE 32           /* MPDUs per TID RX reorder window (divides 4096 evenly) */
#define AP_BA_TIMEOUT_MS 40     /* max ms to wait for a missing MPDU before advancing window */

struct ap_ba_slot {
    unsigned char present;
    unsigned char amsdu;
    unsigned char prot;
    unsigned short seq;
    unsigned body_n;
    unsigned long long pn;
    long long rx_ms;
    unsigned char da[6];
    unsigned char sa[6];
    unsigned char body[2320];
};

struct ap_ba {
    int active;
    unsigned short head_ssn;     /* next expected 12-bit sequence number (0..4095) */
    unsigned short buf_size;     /* negotiated window size (1..AP_BA_SIZE) */
    unsigned short timeout_tu;
    unsigned stored;             /* occupied slots in slots[] */
    long long last_rx_ms;
    struct ap_ba_slot* slots;    /* [AP_BA_SIZE], allocated when ADDBA is accepted */
};

struct ap_sta {
    int state;                       /* 0 none, 1 authenticated, 2 associated (handshake), 3 connected */
    unsigned char mac[6];
    unsigned aid;
    int qos, ht, sgi20, ht40, sgi40, ht2ss;  /* WMM, HT capabilities, 40 MHz, 2x2 MIMO */
    int hw_ccmp;                     /* 1: hardware SEC_CAM holds PTK/GTK (cfg.hw_pair: PTK); TX uses ccmp_header() */
    int hw_ok;                       /* cfg.hw_pair: the last protected frame was decrypted by the chip */
    unsigned hw_failed;              /* cfg.hw_pair: protected frames in a row that were not */
    unsigned char rsn_ie[64];        /* the station's RSN element (association request), for message 2 */
    unsigned rsn_ie_n;
    unsigned char anonce[32], snonce[32];
    unsigned char ptk[48];
    unsigned long long replay;       /* our EAPOL-Key replay counter */
    int msg;                         /* 1: M1 sent (waiting for M2), 3: M3 sent (waiting for M4) */
    int tries;
    long long sent_ms, last_rx_ms, assoc_ms;
    long long connected_ms;          /* the handshake was done */
    unsigned long long tx_pn;
    unsigned long long rx_pn[17];    /* the last PN received per TID (0..15) and for frames without QoS (16) */
    unsigned rx_pn_valid;            /* a bit per rx_pn entry */
    unsigned seq;                    /* our QoS data sequence number (TID 0) */
    int dozing;
    struct {
        unsigned char f[1600];
        unsigned n;
    } psq[AP_PSQ];
    unsigned ps_head, ps_count;
    struct ap_ba ba[AP_BA_TIDS];
    unsigned ba_active_mask;
    unsigned long long rx_frames, tx_frames, rx_bad_mic, rx_replays, ps_dropped;
    unsigned long long rx_pn_max, rx_missed;   /* the highest PN taken; PNs below it not taken (lost on the way) */
    unsigned long long ba_reordered, ba_dups, ba_flushed;
    unsigned long long hw_rx_frames, hw_tx_frames;
    /* cfg.hw_pair: of hw_rx_frames those taken (no replay); decrypted / encrypted by us; not decrypted by the chip */
    unsigned long long hw_rx_taken, sw_rx_frames, sw_tx_frames, hw_rx_failed;
};

/* cfg.hw_pair (RTL8821AU): the chip has the station's key and does CCMP for its unicast frames; group frames
 * are done here, handshake frames go unencrypted as ever. The caller sets sta.hw_ccmp in AP_CONNECTED once the key is in
 * the chip.
 * - In: a frame the chip calls decrypted is taken as such only if it reads like one (LLC / SNAP); any other is decrypted
 *   here, so none is lost. Packet numbers are checked here either way.
 * - Out: a frame is left to the chip (ap.tx_hw while io.send runs) only while the last frame that came from the station was
 *   decrypted by it: then the key is there and right. What waits for a dozing station is encrypted here: it may go out
 *   when the chip has no key any more.
 * - The way back: no frame decrypted by the chip within AP_HW_PROOF_MS after the handshake, or more than AP_HW_FAILS in a row
 *   that were not: CCMP is done here from then on, the connection stays (AP_HW_OFF). */
#define AP_HW_PROOF_MS 8000
#define AP_HW_FAILS 50
enum { AP_HW_NO_PROOF = 1, AP_HW_FAILING };   /* AP_HW_OFF's arg */

struct ap {
    struct ap_cfg cfg;
    struct ap_io io;
    unsigned char pmk[32];
    unsigned char gtk[16];
    unsigned long long gtk_pn;
    unsigned char rsn_ie[22];        /* ours */
    int five_ghz;
    struct ap_sta sta;               /* one station */
    int tim_bit;                     /* the TIM in the beacon has the station's AID set */
    int tx_hw;                       /* cfg.hw_pair: the frame io.send gets now is for the chip to encrypt */
    long long keep_until;            /* no other station takes the connected one's place before that (ap_keep) */
    unsigned long long rx_mgmt, rx_data, rx_other;
};

int ap_init(struct ap* ap, const struct ap_cfg* cfg, const struct ap_io* io);   /* 0, -1 (PMK) */
void ap_free(struct ap* ap);                                                     /* frees BA reorder buffers */
unsigned ap_beacon(struct ap* ap, unsigned char* out, unsigned size);            /* the beacon frame: its length */
void ap_rx(struct ap* ap, const unsigned char* frame, unsigned n);               /* an 802.11 frame from the air */
void ap_rx_ex(struct ap* ap, const unsigned char* frame, unsigned n, int hw_decrypted);   /* 1: CCMP done by the chip */
void ap_from_stack(struct ap* ap, const unsigned char* eth, unsigned n);         /* an Ethernet frame to send */
void ap_ba_tick(struct ap* ap);   /* every 20 ms when BA is active: flush reorder gaps older than AP_BA_TIMEOUT_MS */
void ap_tick(struct ap* ap);      /* every 100 ms or so: EAPOL retries, BA timeouts, the station's silence */
void ap_deauth(struct ap* ap, unsigned reason);   /* the station (if any) */
/* the connected station keeps its place that long from now (-1: until the next call) */
void ap_keep(struct ap* ap, long long ms);
#define AP_KEEP_MS 15000      /* ... after it connected and after its session: a session takes 3 to 13 s to come (back) */
#define AP_SILENCE_MS 60000   /* a station silent that long is taken as gone */

#endif
