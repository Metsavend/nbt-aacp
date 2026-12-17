/* wifi.conf: the access point nbt_wifi makes on the USB Wi-Fi stick, also read by nbt_carplay (docs/WIRELESS-LOCAL-
 * WIFI.md). Lines "key=value", '#' comments, blank lines; keys: ssid (1..32 bytes), passphrase (8..63 printable ASCII
 * characters; empty: nbt_wifi makes a random one and keeps it in WIFI_PSK_FILE), country (2 letters), channel (auto, 36
 * or 1..13; auto = 36, 5 GHz).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 * (license and the section 7 permission for the head unit's libraries: NOTICE.md, "GPLv3 parts")
 */
#ifndef NBT_WIFI_CONF_H
#define NBT_WIFI_CONF_H

#define WIFI_CONF_FILE "/var/opt/hmi/data/rw/NbtAndroidAutoRT/wifi.conf"
#define WIFI_PSK_FILE "/var/opt/hmi/data/rw/NbtAndroidAutoRT/wifi.psk"   /* the made passphrase */
#define WIFI_OFF_FILE "/var/opt/hmi/data/rw/NbtAndroidAutoRT/wifi.off"   /* present: no local Wi-Fi */
#define WIFI_DEFAULT_SSID "NBT-CarPlay"
#define WIFI_DEFAULT_CHANNEL 36

struct wifi_conf {
    char ssid[33];
    char passphrase[64];
    char country[3];
    unsigned channel;
};

void wifi_conf_defaults(struct wifi_conf* c);
/* the text of a wifi.conf over the defaults: 0, or -1 with the first problem in err ("line 3: passphrase: ...") */
int wifi_conf_parse(const char* text, struct wifi_conf* c, char* err, unsigned err_size);
/* wifi.conf (missing: the defaults), then WIFI_PSK_FILE if the passphrase is empty (still empty: "") */
int wifi_conf_load(const char* path, const char* psk_path, struct wifi_conf* c, char* err, unsigned err_size);
int wifi_passphrase_ok(const char* p);   /* 8..63 printable ASCII characters */
int wifi_disabled(void);                 /* WIFI_OFF_FILE or NBT_WIFI=0 */

#endif
