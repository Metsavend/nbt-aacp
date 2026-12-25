/* nbt_wifi: the chip side for the sticks Linux's rtw88 drives (RTL8812BU / RTL8822BU: TP-Link Archer T3U). rtw88 runs
 * unchanged (kcompat.h); rtw88_glue.c drives it as mac80211 does, for one access point and one station.
 * SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause (as rtw88)
 * Copyright (C) 2026 ghreyy59
 */
#ifndef NBT_RTW88_NBT_H
#define NBT_RTW88_NBT_H

struct wusb;
struct ap_sta;

/* probe, power on, the country's regulatory domain, the access point's interface on the channel; mac: the stick's.
 * 0, else < 0 (rtw88_nbt_stop() either way) */
int rtw88_nbt_start(struct wusb* u, const unsigned char* fw, unsigned fw_size, unsigned channel, const char* country,
                    unsigned char mac[6]);
int rtw88_nbt_beacon(const unsigned char* b, unsigned n);   /* the first one starts the access point, then: a new TIM */
void rtw88_nbt_beacon_enable(int on);
int rtw88_nbt_tx(const unsigned char* f, unsigned n, int hw_encrypt);   /* an 802.11 frame, header first, no FCS: 0, -1 */
void rtw88_nbt_sta(const struct ap_sta* s, int joined);    /* the station associated (again) or left */
/* install GTK (keyidx 1) + pairwise PTK TK (keyidx 0) into rtw88 SEC_CAM for hardware CCMP TX/RX; 0 = ok, < 0 = error */
int rtw88_nbt_set_keys(const unsigned char ptk_tk[16], const unsigned char gtk[16]);
void rtw88_nbt_clear_ptk(void);
/* for the log: how strong the station is heard (dBm), the rate the firmware sends to it at (100 kbit/s), USB transfers failed */
void rtw88_nbt_stats(int* dbm, unsigned* rate, unsigned* failed);
/* one bulk-in transfer (at most 500 ms): its frames to frame(), called without rtw88's lock. Their number, -1: gone */
int rtw88_nbt_rx(void (*frame)(const unsigned char* f, unsigned n, int hw_decrypted));
void rtw88_nbt_stop(void);

#endif
