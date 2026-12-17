/* Wireless Android Auto over nbt_wifi's 5 GHz access point and lwIP (no bridge board).
 * SPDX-License-Identifier: GPL-3.0-only
 */
#ifndef NBT_AA_WIFI_H
#define NBT_AA_WIFI_H
#ifdef __cplusplus
extern "C" {
#endif

int nbt_aa_wifi_run(const char* sock_path, const char* prefix);

#ifdef __cplusplus
}
#endif
#endif
