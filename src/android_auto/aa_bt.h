/* Automatic Wireless Android Auto trigger over NBT's stock WICOME Bluetooth stack.
 *
 * SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
 */
#ifndef NBT_AA_BT_H
#define NBT_AA_BT_H

struct wl_up;

#ifdef __cplusplus
extern "C" {
#endif

/* Start the background WICOME Bluetooth RFCOMM trigger thread using live AP data from nbt_wifi. */
int aa_bt_start(const struct wl_up* up, unsigned short port);

/* Update the live AP credentials advertised over RFCOMM (safe from any thread). */
void aa_bt_update(const struct wl_up* up);

/* Mark whether a TCP Android Auto session is active (ignores new RFCOMM requests while busy). */
void aa_bt_set_busy(int busy);

/* Disconnect any active /dev/AA1 handle, deregister the SDP UUID, close /dev/scp_pss, and join. */
void aa_bt_stop(void);

#ifdef __cplusplus
}
#endif

#endif
