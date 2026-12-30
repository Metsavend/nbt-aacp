/*-
 * nbt_wifi: the RTL8821AU's register programming, ported from FreeBSD's rtwn(4) driver (sys/dev/rtwn: if_rtwn*.c,
 * rtl8192c/, rtl8188e/, rtl8812a/, rtl8821a/, usb/) to a user program on QNX 6.5: the chip's power on and off, its
 * efuse (MAC address, Tx power), the firmware download, the MAC / baseband / RF tables, the DMA queues, the channel
 * and Tx power, the receive filter and the beacon queue, in the order rtwn_init(), rtwn_run() and rtwn_stop() use
 * them for one hostap vap. FreeBSD's functions are kept as they are, apart from the lines marked "nbt_wifi"; the glue
 * at the end (rtwn_r21au_*) is new. No net80211: nbt_wifi's own access point (wifi_ap.c) makes the frames.
 *
 * Source: FreeBSD freebsd-src main, commit c87fbaa73f684022d4b0f3cce09442ff9634bf1b (2026-12-14).
 *
 * Copyright (c) 2010 Damien Bergamini <damien.bergamini@free.fr>
 * Copyright (c) 2014 Kevin Lo <kevlo@FreeBSD.org>
 * Copyright (c) 2015-2016 Andriy Voskoboinyk <avos@FreeBSD.org>
 * Copyright (c) 2016 Andriy Voskoboinyk <avos@FreeBSD.org>
 * Copyright (C) 2026 Valentin Radu (the port and the glue)
 *
 * The parts from rtl8192c/ (r92c_*) and if_rtwn*.c are under this licence (ISC):
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 *
 * The other parts (rtl8188e/, rtl8812a/, rtl8821a/, usb/, the glue) under this one (BSD-2-Clause):
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 * SPDX-License-Identifier: ISC AND BSD-2-Clause
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "rtwn_port.h"
#include "r21a_priv.h"

/* sc_fix_spur / sc_set_media_status for the RTL8821AU (rtwn_nop_softc_chan, r12a_set_media_status) */
static void
r21a_fix_spur_nop(struct rtwn_softc *sc, struct ieee80211_channel *c)
{
	(void)sc;
	(void)c;
}

/* ---- FreeBSD's functions ---- */

/* the functions below, as FreeBSD's headers declare them */
int r92c_llt_write(struct rtwn_softc *sc, uint32_t addr, uint32_t data);
int r92c_llt_init(struct rtwn_softc *sc);
static int rtwn_efuse_switch_power(struct rtwn_softc *sc);
int rtwn_efuse_read_next(struct rtwn_softc *sc, uint8_t *val);
static int rtwn_efuse_read_data(struct rtwn_softc *sc, uint8_t *rom, uint8_t off, uint8_t msk);
static int rtwn_efuse_read(struct rtwn_softc *sc, uint8_t *rom, uint16_t size);
static int rtwn_efuse_read_prepare(struct rtwn_softc *sc, uint8_t *rom, uint16_t size);
int rtwn_read_rom(struct rtwn_softc *sc);
void r12a_parse_rom_common(struct rtwn_softc *sc, uint8_t *buf);
void r21a_parse_rom(struct rtwn_softc *sc, uint8_t *buf);
int r21a_power_on(struct rtwn_softc *sc);
void r21a_power_off(struct rtwn_softc *sc);
int r21a_check_condition(struct rtwn_softc *sc, const uint8_t cond[]);
void r21a_crystalcap_write(struct rtwn_softc *sc);
int r21a_init_bcnq1_boundary(struct rtwn_softc *sc);
void r21a_init_ampdu_fwhw(struct rtwn_softc *sc);
void r21a_fw_reset(struct rtwn_softc *sc, int reason);
void r12a_fw_download_enable(struct rtwn_softc *sc, int enable);
static int rtwn_fw_loadpage(struct rtwn_softc *sc, int page, const uint8_t *buf, int len);
static int rtwn_fw_checksum_report(struct rtwn_softc *sc);
int rtwn_load_firmware(struct rtwn_softc *sc);
int r88e_fw_cmd(struct rtwn_softc *sc, uint8_t id, const void *buf, int len);
void r12a_iq_calib_fw(struct rtwn_softc *sc);
int r21a_iq_calib_fw_supported(struct rtwn_softc *sc);
void r12a_save_bb_afe_vals(struct rtwn_softc *sc, uint32_t vals[], const uint16_t regs[], int size);
void r12a_restore_bb_afe_vals(struct rtwn_softc *sc, uint32_t vals[], const uint16_t regs[], int size);
void r12a_save_rf_vals(struct rtwn_softc *sc, uint32_t vals[], const uint8_t regs[], int size);
void r12a_restore_rf_vals(struct rtwn_softc *sc, uint32_t vals[], const uint8_t regs[], int size);
void r21a_iq_calib_sw(struct rtwn_softc *sc);
void r12a_iq_calib(struct rtwn_softc *sc);
static void rtwn_usb_setup_queues(struct rtwn_softc *sc);
static int rtwn_dma_init(struct rtwn_softc *sc);
static int rtwn_mac_init(struct rtwn_softc *sc);
static void rtwn_mrr_init(struct rtwn_softc *sc);
static void rtwn_set_mode(struct rtwn_softc *sc, uint8_t mode, int id);
static int rtwn_set_bssid(struct rtwn_softc *sc, const uint8_t *bssid, int id);
static int rtwn_set_macaddr(struct rtwn_softc *sc, const uint8_t *addr, int id);
void r92c_init_beacon_timer(struct rtwn_softc *sc);
static void rtwn_init_beacon_reg(struct rtwn_softc *sc);
static void rtwn_set_ack_preamble(struct rtwn_softc *sc);
static void rtwn_usb_drop_incorrect_tx(struct rtwn_softc *sc);
int r92cu_set_qmap(struct rtwn_softc *sc);
void r92c_init_edca(struct rtwn_softc *sc);
void r12a_init_edca(struct rtwn_softc *sc);
int r92c_init_rf_chain(struct rtwn_softc *sc, const struct rtwn_rf_prog *rf_prog, int chain);
void r12a_init_bb(struct rtwn_softc *sc);
void r12a_init_rf(struct rtwn_softc *sc);
void r12a_init_intr(struct rtwn_softc *sc);
void r12a_init_antsel(struct rtwn_softc *sc);
uint32_t r12a_c_cut_rf_read(struct rtwn_softc *sc, int chain, uint8_t addr);
void r12a_rf_write(struct rtwn_softc *sc, int chain, uint8_t addr, uint32_t val);
void r12au_init_rx_agg(struct rtwn_softc *sc);
void r12au_init_burstlen_usb2(struct rtwn_softc *sc);
static void r12au_arfb_init(struct rtwn_softc *sc);
void r12au_init_ampdu(struct rtwn_softc *sc);
void r12au_post_init(struct rtwn_softc *sc);
void r92cu_init_tx_agg(struct rtwn_softc *sc);
void r21au_init_tx_agg(struct rtwn_softc *sc);
void rtwn_set_basicrates(struct rtwn_softc *sc, uint32_t rates);
static void r12a_write_txpower_ht(struct rtwn_softc *sc, int chain, struct ieee80211_channel *c, uint8_t power[RTWN_RIDX_COUNT]);
static void r12a_write_txpower_vht(struct rtwn_softc *sc, int chain, struct ieee80211_channel *c, uint8_t power[RTWN_RIDX_COUNT]);
static void r12a_write_txpower_cck(struct rtwn_softc *sc, int chain, struct ieee80211_channel *c, uint8_t power[RTWN_RIDX_COUNT]);
static void r12a_write_txpower_ofdm(struct rtwn_softc *sc, int chain, struct ieee80211_channel *c, uint8_t power[RTWN_RIDX_COUNT]);
static void r12a_tx_power_training(struct rtwn_softc *sc, int chain, const struct ieee80211_channel *c, uint8_t power[RTWN_RIDX_COUNT]);
static void r12a_write_txpower(struct rtwn_softc *sc, int chain, struct ieee80211_channel *c, uint8_t power[RTWN_RIDX_COUNT]);
static int r12a_get_power_group(struct rtwn_softc *sc, struct ieee80211_channel *c);
static void r12a_get_txpower(struct rtwn_softc *sc, int chain, struct ieee80211_channel *c, uint8_t power[RTWN_RIDX_COUNT]);
static void r12a_set_txpower(struct rtwn_softc *sc, struct ieee80211_channel *c);
void r12a_fix_spur(struct rtwn_softc *sc, struct ieee80211_channel *c);
static void r12a_set_band(struct rtwn_softc *sc, struct ieee80211_channel *c);
void r12a_set_chan(struct rtwn_softc *sc, struct ieee80211_channel *c);
static void r21a_bypass_ext_lna_2ghz(struct rtwn_softc *sc);
void r21a_set_band_2ghz(struct rtwn_softc *sc, uint32_t basicrates);
void r21a_set_band_5ghz(struct rtwn_softc *sc, uint32_t basicrates);
void rtwn_set_multi(struct rtwn_softc *sc);
static void rtwn_rxfilter_update_mgt(struct rtwn_softc *sc);
void rtwn_rxfilter_set(struct rtwn_softc *sc);
void rtwn_set_promisc(struct rtwn_softc *sc);
void rtwn_rxfilter_update(struct rtwn_softc *sc);
void rtwn_rxfilter_init(struct rtwn_softc *sc);
void r12a_beacon_init(struct rtwn_softc *sc, void *buf, int id);
void r21a_beacon_init(struct rtwn_softc *sc, void *buf, int id);
void r21a_beacon_select(struct rtwn_softc *sc, int id);
void r12a_beacon_set_rate(void *buf, int is5ghz);
static void rtwn_reset_beacon_valid(struct rtwn_softc *sc, int id);
static int rtwn_check_beacon_valid(struct rtwn_softc *sc, int id);
void rtwn_switch_bcnq(struct rtwn_softc *sc, int id);
void rtwn_init_cam(struct rtwn_softc *sc);
void rtwn_init_seccfg(struct rtwn_softc *sc);
int r12au_align_rx(int totlen, int len);


int
r92c_llt_write(struct rtwn_softc *sc, uint32_t addr, uint32_t data)
{
	int ntries, error;

	error = rtwn_write_4(sc, R92C_LLT_INIT,
	    SM(R92C_LLT_INIT_OP, R92C_LLT_INIT_OP_WRITE) |
	    SM(R92C_LLT_INIT_ADDR, addr) |
	    SM(R92C_LLT_INIT_DATA, data));
	if (error != 0)
		return (error);
	/* Wait for write operation to complete. */
	for (ntries = 0; ntries < 20; ntries++) {
		if (MS(rtwn_read_4(sc, R92C_LLT_INIT), R92C_LLT_INIT_OP) ==
		    R92C_LLT_INIT_OP_NO_ACTIVE)
			return (0);
		rtwn_delay(sc, 10);
	}
	return (ETIMEDOUT);
}

int
r92c_llt_init(struct rtwn_softc *sc)
{
	int i, error;

	/* Reserve pages [0; page_count]. */
	for (i = 0; i < sc->page_count; i++) {
		if ((error = r92c_llt_write(sc, i, i + 1)) != 0)
			return (error);
	}
	/* NB: 0xff indicates end-of-list. */
	if ((error = r92c_llt_write(sc, i, 0xff)) != 0)
		return (error);
	/*
	 * Use pages [page_count + 1; pktbuf_count - 1]
	 * as ring buffer.
	 */
	for (++i; i < sc->pktbuf_count - 1; i++) {
		if ((error = r92c_llt_write(sc, i, i + 1)) != 0)
			return (error);
	}
	/* Make the last page point to the beginning of the ring buffer. */
	error = r92c_llt_write(sc, i, sc->page_count + 1);
	return (error);
}

static int
rtwn_efuse_switch_power(struct rtwn_softc *sc)
{
	uint32_t reg;
	int error;

	error = rtwn_write_1(sc, R92C_EFUSE_ACCESS, R92C_EFUSE_ACCESS_ON);
	if (error != 0)
		return (error);

	reg = rtwn_read_2(sc, R92C_SYS_FUNC_EN);
	if (!(reg & R92C_SYS_FUNC_EN_ELDR)) {
		error = rtwn_write_2(sc, R92C_SYS_FUNC_EN,
		    reg | R92C_SYS_FUNC_EN_ELDR);
		if (error != 0)
			return (error);
	}
	reg = rtwn_read_2(sc, R92C_SYS_CLKR);
	if ((reg & (R92C_SYS_CLKR_LOADER_EN | R92C_SYS_CLKR_ANA8M)) !=
	    (R92C_SYS_CLKR_LOADER_EN | R92C_SYS_CLKR_ANA8M)) {
		error = rtwn_write_2(sc, R92C_SYS_CLKR,
		    reg | R92C_SYS_CLKR_LOADER_EN | R92C_SYS_CLKR_ANA8M);
		if (error != 0)
			return (error);
	}

	return (0);
}

int
rtwn_efuse_read_next(struct rtwn_softc *sc, uint8_t *val)
{
	uint32_t reg;
	int ntries, error;

	if (sc->next_rom_addr >= sc->efuse_maxlen)
		return (EFAULT);

	reg = rtwn_read_4(sc, R92C_EFUSE_CTRL);
	reg = RW(reg, R92C_EFUSE_CTRL_ADDR, sc->next_rom_addr);
	reg &= ~R92C_EFUSE_CTRL_VALID;

	error = rtwn_write_4(sc, R92C_EFUSE_CTRL, reg);
	if (error != 0)
		return (error);
	/* Wait for read operation to complete. */
	for (ntries = 0; ntries < 100; ntries++) {
		reg = rtwn_read_4(sc, R92C_EFUSE_CTRL);
		if (reg & R92C_EFUSE_CTRL_VALID)
			break;
		rtwn_delay(sc, 10);
	}
	if (ntries == 100) {
		device_printf(sc->sc_dev,
		    "could not read efuse byte at address 0x%x\n",
		    sc->next_rom_addr);
		return (ETIMEDOUT);
	}

	*val = MS(reg, R92C_EFUSE_CTRL_DATA);
	sc->next_rom_addr++;

	return (0);
}

static int
rtwn_efuse_read_data(struct rtwn_softc *sc, uint8_t *rom, uint8_t off,
    uint8_t msk)
{
	uint8_t reg;
	int addr, i, error;

	for (i = 0; i < 4; i++) {
		if (msk & (1 << i))
			continue;

		addr = off * 8 + i * 2;
		if (addr + 1 >= sc->efuse_maplen)
			return (EFAULT);

		error = rtwn_efuse_read_next(sc, &reg);
		if (error != 0)
			return (error);
		RTWN_DPRINTF(sc, RTWN_DEBUG_ROM, "rom[0x%03X] == 0x%02X\n",
		    addr, reg);
		rom[addr] = reg;

		error = rtwn_efuse_read_next(sc, &reg);
		if (error != 0)
			return (error);
		RTWN_DPRINTF(sc, RTWN_DEBUG_ROM, "rom[0x%03X] == 0x%02X\n",
		    addr + 1, reg);
		rom[addr + 1] = reg;
	}

	return (0);
}

static int
rtwn_efuse_read(struct rtwn_softc *sc, uint8_t *rom, uint16_t size)
{
#define RTWN_CHK(res) do {	\
	if ((error = res) != 0)	\
		goto end;	\
} while(0)
	uint8_t msk, off, reg;
	int error;

	/* Read full ROM image. */
	sc->next_rom_addr = 0;
	memset(rom, 0xff, size);

	RTWN_CHK(rtwn_efuse_read_next(sc, &reg));
	while (reg != 0xff) {
		/* check for extended header */
		if ((sc->sc_flags & RTWN_FLAG_EXT_HDR) &&
		    (reg & 0x1f) == 0x0f) {
			off = reg >> 5;
			RTWN_CHK(rtwn_efuse_read_next(sc, &reg));

			if ((reg & 0x0f) != 0x0f)
				off = ((reg & 0xf0) >> 1) | off;
			else
				continue;
		} else
			off = reg >> 4;
		msk = reg & 0xf;

		RTWN_CHK(rtwn_efuse_read_data(sc, rom, off, msk));
		RTWN_CHK(rtwn_efuse_read_next(sc, &reg));
	}

end:

#ifdef RTWN_DEBUG
	if (sc->sc_debug & RTWN_DEBUG_ROM)
		rtwn_dump_rom_contents(sc, rom, size);
#endif

	/* Device-specific: nbt_wifi: sc_efuse_postread is a no-op on the RTL8821AU */

	if (error != 0) {
		device_printf(sc->sc_dev, "%s: error while reading ROM\n",
		    __func__);
	}

	return (error);
#undef RTWN_CHK
}

static int
rtwn_efuse_read_prepare(struct rtwn_softc *sc, uint8_t *rom, uint16_t size)
{
	int error;

	/* nbt_wifi: sc_efuse_preread is a no-op on the RTL8821AU */

	error = rtwn_efuse_switch_power(sc);
	if (error != 0)
		goto fail;

	error = rtwn_efuse_read(sc, rom, size);

fail:
	rtwn_write_1(sc, R92C_EFUSE_ACCESS, R92C_EFUSE_ACCESS_OFF);

	return (error);
}

int
rtwn_read_rom(struct rtwn_softc *sc)
{
	uint8_t *rom;
	int error;

	rom = malloc(sc->efuse_maplen);
	if (rom == NULL)
		return (ENOMEM);

	/* Read full ROM image. */
	RTWN_LOCK(sc);
	error = rtwn_efuse_read_prepare(sc, rom, sc->efuse_maplen);
	RTWN_UNLOCK(sc);
	if (error != 0)
		goto fail;

	/* Parse & save data in softc. */
	r21a_parse_rom(sc, rom);

fail:
	free(rom);

	return (error);
}

void
r12a_parse_rom_common(struct rtwn_softc *sc, uint8_t *buf)
{
	struct r12a_softc *rs = sc->sc_priv;
	struct r12a_rom *rom = (struct r12a_rom *)buf;
	int i, j, k;

	sc->thermal_meter = rom->thermal_meter;
	rs->crystalcap = RTWN_GET_ROM_VAR(rom->crystalcap,
	    R12A_ROM_CRYSTALCAP_DEF);
	rs->tx_bbswing_2g = RTWN_GET_ROM_VAR(rom->tx_bbswing_2g, 0);
	rs->tx_bbswing_5g = RTWN_GET_ROM_VAR(rom->tx_bbswing_5g, 0);

	for (i = 0; i < sc->ntxchains; i++) {
		struct r12a_tx_pwr_2g *pwr_2g = &rom->tx_pwr[i].pwr_2g;
		struct r12a_tx_pwr_5g *pwr_5g = &rom->tx_pwr[i].pwr_5g;
		struct r12a_tx_pwr_diff_2g *pwr_diff_2g =
		    &rom->tx_pwr[i].pwr_diff_2g;
		struct r12a_tx_pwr_diff_5g *pwr_diff_5g =
		    &rom->tx_pwr[i].pwr_diff_5g;

		for (j = 0; j < R12A_GROUP_2G - 1; j++) {
			rs->cck_tx_pwr[i][j] =
			    RTWN_GET_ROM_VAR(pwr_2g->cck[j],
				R12A_DEF_TX_PWR_2G);
			rs->ht40_tx_pwr_2g[i][j] =
			    RTWN_GET_ROM_VAR(pwr_2g->ht40[j],
				R12A_DEF_TX_PWR_2G);
		}
		rs->cck_tx_pwr[i][j] = RTWN_GET_ROM_VAR(pwr_2g->cck[j],
		    R12A_DEF_TX_PWR_2G);

		rs->cck_tx_pwr_diff_2g[i][0] = 0;
		rs->ofdm_tx_pwr_diff_2g[i][0] = RTWN_SIGN4TO8(
		    MS(pwr_diff_2g->ht20_ofdm, LOW_PART));
		rs->bw20_tx_pwr_diff_2g[i][0] = RTWN_SIGN4TO8(
		    MS(pwr_diff_2g->ht20_ofdm, HIGH_PART));
		rs->bw40_tx_pwr_diff_2g[i][0] = 0;

		for (j = 1, k = 0; k < nitems(pwr_diff_2g->diff123); j++, k++) {
			rs->cck_tx_pwr_diff_2g[i][j] = RTWN_SIGN4TO8(
			    MS(pwr_diff_2g->diff123[k].ofdm_cck, LOW_PART));
			rs->ofdm_tx_pwr_diff_2g[i][j] = RTWN_SIGN4TO8(
			    MS(pwr_diff_2g->diff123[k].ofdm_cck, HIGH_PART));
			rs->bw20_tx_pwr_diff_2g[i][j] = RTWN_SIGN4TO8(
			    MS(pwr_diff_2g->diff123[k].ht40_ht20, LOW_PART));
			rs->bw40_tx_pwr_diff_2g[i][j] = RTWN_SIGN4TO8(
			    MS(pwr_diff_2g->diff123[k].ht40_ht20, HIGH_PART));
		}

		for (j = 0; j < R12A_GROUP_5G; j++) {
			rs->ht40_tx_pwr_5g[i][j] =
			    RTWN_GET_ROM_VAR(pwr_5g->ht40[j],
				R12A_DEF_TX_PWR_5G);
		}

		rs->ofdm_tx_pwr_diff_5g[i][0] = RTWN_SIGN4TO8(
		    MS(pwr_diff_5g->ht20_ofdm, LOW_PART));
		rs->ofdm_tx_pwr_diff_5g[i][1] = RTWN_SIGN4TO8(
		    MS(pwr_diff_5g->ofdm_ofdm[0], HIGH_PART));
		rs->ofdm_tx_pwr_diff_5g[i][2] = RTWN_SIGN4TO8(
		    MS(pwr_diff_5g->ofdm_ofdm[0], LOW_PART));
		rs->ofdm_tx_pwr_diff_5g[i][3] = RTWN_SIGN4TO8(
		    MS(pwr_diff_5g->ofdm_ofdm[1], LOW_PART));

		rs->bw20_tx_pwr_diff_5g[i][0] = RTWN_SIGN4TO8(
		    MS(pwr_diff_5g->ht20_ofdm, HIGH_PART));
		rs->bw40_tx_pwr_diff_5g[i][0] = 0;
		for (j = 1, k = 0; k < nitems(pwr_diff_5g->ht40_ht20);
		    j++, k++) {
			rs->bw20_tx_pwr_diff_5g[i][j] = RTWN_SIGN4TO8(
			    MS(pwr_diff_5g->ht40_ht20[k], LOW_PART));
			rs->bw40_tx_pwr_diff_5g[i][j] = RTWN_SIGN4TO8(
			    MS(pwr_diff_5g->ht40_ht20[k], HIGH_PART));
		}

		for (j = 0; j < nitems(pwr_diff_5g->ht80_ht160); j++) {
			rs->bw80_tx_pwr_diff_5g[i][j] = RTWN_SIGN4TO8(
			    MS(pwr_diff_5g->ht80_ht160[j], HIGH_PART));
			rs->bw160_tx_pwr_diff_5g[i][j] = RTWN_SIGN4TO8(
			    MS(pwr_diff_5g->ht80_ht160[j], LOW_PART));
		}
	}

	rs->regulatory = MS(rom->rf_board_opt, R92C_ROM_RF1_REGULATORY);
	rs->board_type =
	    MS(RTWN_GET_ROM_VAR(rom->rf_board_opt, R92C_BOARD_TYPE_DONGLE),
		R92C_ROM_RF1_BOARD_TYPE);
	RTWN_DPRINTF(sc, RTWN_DEBUG_ROM, "%s: regulatory type=%d\n",
	    __func__, rs->regulatory);
}

void
r21a_parse_rom(struct rtwn_softc *sc, uint8_t *buf)
{
	struct r12a_softc *rs = sc->sc_priv;
	struct r12a_rom *rom = (struct r12a_rom *)buf;
	uint8_t pa_type, lna_type_2g, lna_type_5g;

	/* Read PA/LNA types. */
	pa_type = RTWN_GET_ROM_VAR(rom->pa_type, 0);
	lna_type_2g = RTWN_GET_ROM_VAR(rom->lna_type_2g, 0);
	lna_type_5g = RTWN_GET_ROM_VAR(rom->lna_type_5g, 0);

	rs->ext_pa_2g = R21A_ROM_IS_PA_EXT_2GHZ(pa_type);
	rs->ext_pa_5g = R21A_ROM_IS_PA_EXT_5GHZ(pa_type);
	rs->ext_lna_2g = R21A_ROM_IS_LNA_EXT(lna_type_2g);
	rs->ext_lna_5g = R21A_ROM_IS_LNA_EXT(lna_type_5g);

	RTWN_LOCK(sc);
	rs->bt_coex =
	    !!(rtwn_read_4(sc, R92C_MULTI_FUNC_CTRL) & R92C_MULTI_BT_FUNC_EN);
	RTWN_UNLOCK(sc);
	rs->bt_ant_num = (rom->rf_bt_opt & R12A_RF_BT_OPT_ANT_NUM);

	/* Read MAC address. */
	IEEE80211_ADDR_COPY(sc->sc_ic.ic_macaddr, rom->macaddr_21a);

	/* Execute common part of initialization. */
	r12a_parse_rom_common(sc, buf);
}

int
r21a_power_on(struct rtwn_softc *sc)
{
#define RTWN_CHK(res) do {	\
	if (res != 0)		\
		return (EIO);	\
} while(0)
	int ntries;

	/* Clear suspend and power down bits.*/
	RTWN_CHK(rtwn_setbits_1_shift(sc, R92C_APS_FSMCO,
	    R92C_APS_FSMCO_AFSM_HSUS | R92C_APS_FSMCO_APDM_HPDN, 0, 1));

	/* Disable GPIO9 as EXT WAKEUP. */
	RTWN_CHK(rtwn_setbits_1(sc, R92C_GPIO_INTM + 2, 0x01, 0));

	/* Enable WL suspend. */
	RTWN_CHK(rtwn_setbits_1_shift(sc, R92C_APS_FSMCO,
	    R92C_APS_FSMCO_AFSM_HSUS | R92C_APS_FSMCO_AFSM_PCIE, 0, 1));

	/* Enable LDOA12 MACRO block for all interfaces. */
	RTWN_CHK(rtwn_setbits_1(sc, R92C_LDOA15_CTRL, 0, R92C_LDOA15_CTRL_EN));

	/* Disable BT_GPS_SEL pins. */
	RTWN_CHK(rtwn_setbits_1(sc, 0x067, 0x10, 0));

	/* 1 ms delay. */
	rtwn_delay(sc, 1000);

	/* Release analog Ips to digital isolation. */
	RTWN_CHK(rtwn_setbits_1(sc, R92C_SYS_ISO_CTRL,
	    R92C_SYS_ISO_CTRL_IP2MAC, 0));

	/* Disable SW LPS and WL suspend. */
	RTWN_CHK(rtwn_setbits_1_shift(sc, R92C_APS_FSMCO,
	    R92C_APS_FSMCO_APFM_RSM |
	    R92C_APS_FSMCO_AFSM_HSUS |
	    R92C_APS_FSMCO_AFSM_PCIE, 0, 1));

	/* Wait for power ready bit. */
	for (ntries = 0; ntries < 5000; ntries++) {
		if (rtwn_read_4(sc, R92C_APS_FSMCO) & R92C_APS_FSMCO_SUS_HOST)
			break;
		rtwn_delay(sc, 10);
	}
	if (ntries == 5000) {
		device_printf(sc->sc_dev,
		    "timeout waiting for chip power up\n");
		return (ETIMEDOUT);
	}

	/* Release WLON reset. */
	RTWN_CHK(rtwn_setbits_1_shift(sc, R92C_APS_FSMCO, 0,
	    R92C_APS_FSMCO_RDY_MACON, 2));

	/* Disable HWPDN. */
	RTWN_CHK(rtwn_setbits_1_shift(sc, R92C_APS_FSMCO,
	    R92C_APS_FSMCO_APDM_HPDN, 0, 1));

	/* Disable WL suspend. */
	RTWN_CHK(rtwn_setbits_1_shift(sc, R92C_APS_FSMCO,
	    R92C_APS_FSMCO_AFSM_HSUS | R92C_APS_FSMCO_AFSM_PCIE, 0, 1));

	RTWN_CHK(rtwn_setbits_1_shift(sc, R92C_APS_FSMCO, 0,
	    R92C_APS_FSMCO_APFM_ONMAC, 1));
	for (ntries = 0; ntries < 5000; ntries++) {
		if (!(rtwn_read_2(sc, R92C_APS_FSMCO) &
		    R92C_APS_FSMCO_APFM_ONMAC))
			break;
		rtwn_delay(sc, 10);
	}
	if (ntries == 5000)
		return (ETIMEDOUT);

	/* Switch DPDT_SEL_P output from WL BB. */
	RTWN_CHK(rtwn_setbits_1(sc, R92C_LEDCFG3, 0, 0x01));

	/* switch for PAPE_G/PAPE_A from WL BB; switch LNAON from WL BB. */
	RTWN_CHK(rtwn_setbits_1(sc, 0x067, 0, 0x30));

	RTWN_CHK(rtwn_setbits_1(sc, 0x025, 0x40, 0));

	/* Enable falling edge triggering interrupt. */
	RTWN_CHK(rtwn_setbits_1(sc, R92C_GPIO_INTM + 1, 0, 0x02));

	/* Enable GPIO9 interrupt mode. */
	RTWN_CHK(rtwn_setbits_1(sc, 0x063, 0, 0x02));

	/* Enable GPIO9 input mode. */
	RTWN_CHK(rtwn_setbits_1(sc, 0x062, 0x02, 0));

	/* Enable HSISR GPIO interrupt. */
	RTWN_CHK(rtwn_setbits_1(sc, R92C_HSIMR, 0, 0x01));

	/* Enable HSISR GPIO9 interrupt. */
	RTWN_CHK(rtwn_setbits_1(sc, R92C_HSIMR + 2, 0, 0x02));

	/* XTAL trim. */
	RTWN_CHK(rtwn_setbits_1(sc, R92C_APE_PLL_CTRL_EXT + 2, 0xFF, 0x82));

	RTWN_CHK(rtwn_setbits_1(sc, R92C_AFE_MISC, 0, 0x40));

	/* Enable MAC DMA/WMAC/SCHEDULE/SEC blocks. */
	RTWN_CHK(rtwn_write_2(sc, R92C_CR, 0x0000));
	RTWN_CHK(rtwn_setbits_2(sc, R92C_CR, 0,
	    R92C_CR_HCI_TXDMA_EN | R92C_CR_TXDMA_EN |
	    R92C_CR_HCI_RXDMA_EN | R92C_CR_RXDMA_EN |
	    R92C_CR_PROTOCOL_EN | R92C_CR_SCHEDULE_EN |
	    ((sc->sc_hwcrypto != RTWN_CRYPTO_SW) ? R92C_CR_ENSEC : 0) |
	    R92C_CR_CALTMR_EN));

	if (rtwn_read_4(sc, R92C_SYS_CFG) & R92C_SYS_CFG_TRP_BT_EN)
		RTWN_CHK(rtwn_setbits_1(sc, R92C_LDO_SWR_CTRL, 0, 0x40));

	return (0);
#undef RTWN_CHK
}

void
r21a_power_off(struct rtwn_softc *sc)
{
	struct r12a_softc *rs = sc->sc_priv;
	int error, ntries;

	/* Stop Rx. */
	error = rtwn_write_1(sc, R92C_CR, 0);
	if (error == ENXIO)	/* hardware gone */
		return;

	/* Move card to Low Power state. */
	/* Block all Tx queues. */
	rtwn_write_1(sc, R92C_TXPAUSE, R92C_TX_QUEUE_ALL);

	for (ntries = 0; ntries < 10; ntries++) {
		/* Should be zero if no packet is transmitting. */
		if (rtwn_read_4(sc, R88E_SCH_TXCMD) == 0)
			break;

		rtwn_delay(sc, 5000);
	}
	if (ntries == 10) {
		device_printf(sc->sc_dev, "%s: failed to block Tx queues\n",
		    __func__);
		return;
	}

	/* CCK and OFDM are disabled, and clock are gated. */
	rtwn_setbits_1(sc, R92C_SYS_FUNC_EN, R92C_SYS_FUNC_EN_BBRSTB, 0);

	rtwn_delay(sc, 1);

	/* Reset whole BB. */
	rtwn_setbits_1(sc, R92C_SYS_FUNC_EN, R92C_SYS_FUNC_EN_BB_GLB_RST, 0);

	/* Reset MAC TRX. */
	rtwn_write_1(sc, R92C_CR,
	    R92C_CR_HCI_TXDMA_EN | R92C_CR_HCI_RXDMA_EN);

	/* check if removed later. (?) */
	rtwn_setbits_1_shift(sc, R92C_CR, R92C_CR_ENSEC, 0, 1);

	/* Respond TxOK to scheduler */
	rtwn_setbits_1(sc, R92C_DUAL_TSF_RST, 0, R92C_DUAL_TSF_RST_TXOK);

	/* If firmware in ram code, do reset. */
#ifndef RTWN_WITHOUT_UCODE
	if (rtwn_read_1(sc, R92C_MCUFWDL) & R92C_MCUFWDL_RAM_DL_SEL)
		r21a_fw_reset(sc, RTWN_FW_RESET_SHUTDOWN);
#endif

	/* Reset MCU. */
	rtwn_setbits_1_shift(sc, R92C_SYS_FUNC_EN, R92C_SYS_FUNC_EN_CPUEN,
	    0, 1);
	rtwn_write_1(sc, R92C_MCUFWDL, 0);

	/* Move card to Disabled state. */
	/* Turn off RF. */
	rtwn_write_1(sc, R92C_RF_CTRL, 0);

	rtwn_setbits_1(sc, R92C_LEDCFG3, 0x01, 0);

	/* Enable rising edge triggering interrupt. */
	rtwn_setbits_1(sc, R92C_GPIO_INTM + 1, 0x02, 0);

	/* Release WLON reset. */
	rtwn_setbits_1_shift(sc, R92C_APS_FSMCO, 0,
	    R92C_APS_FSMCO_RDY_MACON, 2);

	/* Turn off MAC by HW state machine */
	rtwn_setbits_1_shift(sc, R92C_APS_FSMCO, 0, R92C_APS_FSMCO_APFM_OFF,
	    1);
	for (ntries = 0; ntries < 10; ntries++) {
		/* Wait until it will be disabled. */
		if ((rtwn_read_2(sc, R92C_APS_FSMCO) &
		    R92C_APS_FSMCO_APFM_OFF) == 0)
			break;

		rtwn_delay(sc, 5000);
	}
	if (ntries == 10) {
		device_printf(sc->sc_dev, "%s: could not turn off MAC\n",
		    __func__);
		return;
	}

	/* Analog Ips to digital isolation. */
	rtwn_setbits_1(sc, R92C_SYS_ISO_CTRL, 0, R92C_SYS_ISO_CTRL_IP2MAC);

	/* Disable LDOA12 MACRO block. */
	rtwn_setbits_1(sc, R92C_LDOA15_CTRL, R92C_LDOA15_CTRL_EN, 0);

	/* Enable WL suspend. */
	rtwn_setbits_1_shift(sc, R92C_APS_FSMCO, R92C_APS_FSMCO_AFSM_PCIE,
	    R92C_APS_FSMCO_AFSM_HSUS, 1);

	/* Enable GPIO9 as EXT WAKEUP. */
	rtwn_setbits_1(sc, R92C_GPIO_INTM + 2, 0, 0x01);

	rs->rs_flags &= ~(R12A_IQK_RUNNING | R12A_RADAR_ENABLED);
}

int
r21a_check_condition(struct rtwn_softc *sc, const uint8_t cond[])
{
	struct r12a_softc *rs = sc->sc_priv;
	uint8_t mask;
	int i;

	RTWN_DPRINTF(sc, RTWN_DEBUG_RESET,
	    "%s: condition byte 0: %02X; ext 5ghz pa/lna %d/%d\n",
	    __func__, cond[0], rs->ext_pa_5g, rs->ext_lna_5g);

	if (cond[0] == 0)
		return (1);

	mask = 0;
	if (rs->ext_pa_5g)
		mask |= R21A_COND_EXT_PA_5G;
	if (rs->ext_lna_5g)
		mask |= R21A_COND_EXT_LNA_5G;
	if (rs->bt_coex)
		mask |= R21A_COND_BT;
	if (!rs->ext_pa_2g && !rs->ext_lna_2g &&
	    !rs->ext_pa_5g && !rs->ext_lna_5g && !rs->bt_coex)
		mask = R21A_COND_BOARD_DEF;

	if (mask == 0)
		return (0);

	for (i = 0; i < RTWN_MAX_CONDITIONS && cond[i] != 0; i++)
		if (cond[i] == mask)
			return (1);

	return (0);
}

void
r21a_crystalcap_write(struct rtwn_softc *sc)
{
	struct r12a_softc *rs = sc->sc_priv;
	uint32_t reg;
	uint8_t val;

	val = rs->crystalcap & 0x3f;
	reg = rtwn_bb_read(sc, R92C_MAC_PHY_CTRL);
	reg = RW(reg, R21A_MAC_PHY_CRYSTALCAP, val | (val << 6));
	rtwn_bb_write(sc, R92C_MAC_PHY_CTRL, reg);
}

int
r21a_init_bcnq1_boundary(struct rtwn_softc *sc)
{
#define RTWN_CHK(res) do {	\
	if (res != 0)		\
		return (EIO);	\
} while(0)
	RTWN_CHK(rtwn_write_1(sc, R88E_TXPKTBUF_BCNQ1_BDNY,
	    R21A_BCNQ0_BOUNDARY));
	RTWN_CHK(rtwn_write_1(sc, R21A_DWBCN1_CTRL + 1,
	    R21A_BCNQ0_BOUNDARY));
	RTWN_CHK(rtwn_setbits_1_shift(sc, R21A_DWBCN1_CTRL, 0,
	    R21A_DWBCN1_CTRL_SEL_EN, 2));

	return (0);
#undef RTWN_CHK
}

void
r21a_init_ampdu_fwhw(struct rtwn_softc *sc)
{
	rtwn_write_1(sc, R92C_FWHW_TXQ_CTRL,
	    R92C_FWHW_TXQ_CTRL_AMPDU_RTY_NEW);
	rtwn_write_4(sc, R92C_FAST_EDCA_CTRL, 0x03087777);
}

void
r21a_fw_reset(struct rtwn_softc *sc, int reason)
{

	/* Reset MCU IO wrapper. */
	rtwn_setbits_1(sc, R92C_RSV_CTRL, 0x02, 0);
	rtwn_setbits_1(sc, R92C_RSV_CTRL + 1, 0x01, 0);

	rtwn_setbits_1_shift(sc, R92C_SYS_FUNC_EN,
	    R92C_SYS_FUNC_EN_CPUEN, 0, 1);

	/* Enable MCU IO wrapper. */
	rtwn_setbits_1(sc, R92C_RSV_CTRL, 0x02, 0);
	rtwn_setbits_1(sc, R92C_RSV_CTRL + 1, 0, 0x01);

	rtwn_setbits_1_shift(sc, R92C_SYS_FUNC_EN,
	    0, R92C_SYS_FUNC_EN_CPUEN, 1);
}

void
r12a_fw_download_enable(struct rtwn_softc *sc, int enable)
{
	if (enable) {
		/* MCU firmware download enable. */
		rtwn_setbits_1(sc, R92C_MCUFWDL, 0, R92C_MCUFWDL_EN);
		/* 8051 reset. */
		rtwn_setbits_1_shift(sc, R92C_MCUFWDL, R92C_MCUFWDL_ROM_DLEN,
		    0, 2);
	} else {
		/* MCU download disable. */
		rtwn_setbits_1(sc, R92C_MCUFWDL, R92C_MCUFWDL_EN, 0);
	}
}

static int
rtwn_fw_loadpage(struct rtwn_softc *sc, int page, const uint8_t *buf,
    int len)
{
	uint32_t reg;
	uint16_t off;
	int mlen, error;

	reg = rtwn_read_4(sc, R92C_MCUFWDL);
	reg = RW(reg, R92C_MCUFWDL_PAGE, page);
	rtwn_write_4(sc, R92C_MCUFWDL, reg);

	error = 0;
	off = sc->fw_start_addr;
	while (len > 0) {
		if (len > R92C_FW_MAX_BLOCK_SIZE)
			mlen = R92C_FW_MAX_BLOCK_SIZE;
		else if (len > 4)
			mlen = 4;
		else
			mlen = 1;
		/* nbt_wifi: rtwn_usb_fw_write_block */
		error = rtwn_usb_write_region_1(sc, off, (uint8_t *)(uintptr_t)buf,
		    mlen);
		if (error != 0)
			break;
		off += mlen;
		buf += mlen;
		len -= mlen;
	}

	if (error != 0) {
		RTWN_DPRINTF(sc, RTWN_DEBUG_FIRMWARE,
		    "%s: could not load firmware page %d (offset %u)\n",
		    __func__, page, off);
	}

	return (error);
}

static int
rtwn_fw_checksum_report(struct rtwn_softc *sc)
{
	int ntries;

	for (ntries = 0; ntries < 25; ntries++) {
		if (rtwn_read_4(sc, R92C_MCUFWDL) & R92C_MCUFWDL_CHKSUM_RPT)
			break;
		rtwn_delay(sc, 10000);
	}
	if (ntries == 25) {
		RTWN_DPRINTF(sc, RTWN_DEBUG_FIRMWARE,
		    "timeout waiting for checksum report\n");
		return (ETIMEDOUT);
	}

	return (0);
}

int
rtwn_load_firmware(struct rtwn_softc *sc)
{
	const struct r92c_fw_hdr *hdr;
	const u_char *ptr;
	size_t len;
	int ntries, error;

	/* nbt_wifi: the image nbt_wifi read (and checked) from the firmware folder */
	if (sc->fw_data == NULL) {
		device_printf(sc->sc_dev,
		    "failed loadfirmware of file %s\n", sc->fwname);
		return (ENOENT);
	}

	len = sc->fw_size;
	if (len < sizeof(*hdr) || len > sc->fwsize_limit) {
		device_printf(sc->sc_dev, "wrong firmware size (%zu)\n", len);
		error = EINVAL;
		goto fail;
	}
	ptr = sc->fw_data;
	hdr = (const struct r92c_fw_hdr *)ptr;
	/* Check if there is a valid FW header and skip it. */
	if ((le16toh(hdr->signature) >> 4) == sc->fwsig) {
		sc->fwver = le16toh(hdr->version);

		RTWN_DPRINTF(sc, RTWN_DEBUG_FIRMWARE,
		    "FW (%s) V%u.%u %02u-%02u %02u:%02u\n",
		    sc->fwname,
		    le16toh(hdr->version), le16toh(hdr->subversion),
		    hdr->month, hdr->date, hdr->hour, hdr->minute);
		ptr += sizeof(*hdr);
		len -= sizeof(*hdr);
	}

	if (rtwn_read_1(sc, R92C_MCUFWDL) & R92C_MCUFWDL_RAM_DL_SEL) {
		rtwn_write_1(sc, R92C_MCUFWDL, 0);
		r21a_fw_reset(sc, RTWN_FW_RESET_DOWNLOAD);
	}

	/* Enable firmware download. */
	r12a_fw_download_enable(sc, 1);

	error = 0;	/* compiler warning */
	for (ntries = 0; ntries < 3; ntries++) {
		const u_char *curr_ptr = ptr;
		const int maxpages = len / R92C_FW_PAGE_SIZE;
		int page;

		/* Reset the FWDL checksum. */
		rtwn_setbits_1(sc, R92C_MCUFWDL, 0, R92C_MCUFWDL_CHKSUM_RPT);

		for (page = 0; page < maxpages; page++) {
			error = rtwn_fw_loadpage(sc, page, curr_ptr,
			    R92C_FW_PAGE_SIZE);
			if (error != 0)
				break;
			curr_ptr += R92C_FW_PAGE_SIZE;
		}
		if (page != maxpages)
			continue;

		if (len % R92C_FW_PAGE_SIZE != 0) {
			error = rtwn_fw_loadpage(sc, page, curr_ptr,
			    len % R92C_FW_PAGE_SIZE);
			if (error != 0)
				continue;
		}

		/* Wait for checksum report. */
		error = rtwn_fw_checksum_report(sc);
		if (error == 0)
			break;
	}
	if (ntries == 3) {
		device_printf(sc->sc_dev,
		    "%s: failed to upload firmware %s (error %d)\n",
		    __func__, sc->fwname, error);
		goto fail;
	}

	/* Disable firmware download. */
	r12a_fw_download_enable(sc, 0);

	rtwn_setbits_4(sc, R92C_MCUFWDL, R92C_MCUFWDL_WINTINI_RDY,
	    R92C_MCUFWDL_RDY);

	r21a_fw_reset(sc, RTWN_FW_RESET_CHECKSUM);

	/* Wait for firmware readiness. */
	for (ntries = 0; ntries < 20; ntries++) {
		if (rtwn_read_4(sc, R92C_MCUFWDL) & R92C_MCUFWDL_WINTINI_RDY)
			break;
		rtwn_delay(sc, 10000);
	}
	if (ntries == 20) {
		device_printf(sc->sc_dev,
		    "timeout waiting for firmware readiness\n");
		error = ETIMEDOUT;
		goto fail;
	}

	error = 0;	/* nbt_wifi: sc_fw_write_finish is a no-op on the RTL8821AU */
fail:
	return (error);
}

int
r88e_fw_cmd(struct rtwn_softc *sc, uint8_t id, const void *buf, int len)
{
	struct r88e_fw_cmd cmd;
	int ntries, error;

	if (!(sc->sc_flags & RTWN_FW_LOADED)) {
		RTWN_DPRINTF(sc, RTWN_DEBUG_FIRMWARE, "%s: firmware "
		    "was not loaded; command (id %d) will be discarded\n",
		    __func__, id);
		return (0);
	}

	/* Wait for current FW box to be empty. */
	for (ntries = 0; ntries < 100; ntries++) {
		if (!(rtwn_read_1(sc, R92C_HMETFR) & (1 << sc->fwcur)))
			break;
		rtwn_delay(sc, 2000);
	}
	if (ntries == 100) {
		device_printf(sc->sc_dev,
		    "could not send firmware command\n");
		return (ETIMEDOUT);
	}
	memset(&cmd, 0, sizeof(cmd));
	cmd.id = id;
	KASSERT(len <= sizeof(cmd.msg),
	    ("%s: firmware command too long (%d > %zu)\n",
	    __func__, len, sizeof(cmd.msg)));
	memcpy(cmd.msg, buf, len);

	/* Write the first word last since that will trigger the FW. */
	/* nbt_wifi: le32dec() instead of *(uint32_t *) (strict aliasing at -O2) */
	if (len > 3) {
		error = rtwn_write_4(sc, R88E_HMEBOX_EXT(sc->fwcur),
		    le32dec((uint8_t *)&cmd + 4));
		if (error != 0)
			return (error);
	}
	error = rtwn_write_4(sc, R92C_HMEBOX(sc->fwcur), le32dec(&cmd));
	if (error != 0)
		return (error);

	sc->fwcur = (sc->fwcur + 1) % R92C_H2C_NBOX;

	return (0);
}

void
r12a_iq_calib_fw(struct rtwn_softc *sc)
{
	struct r12a_softc *rs = sc->sc_priv;
	struct ieee80211_channel *c = sc->sc_ic.ic_curchan;
	struct r12a_fw_cmd_iq_calib cmd;


	if (rs->rs_flags & R12A_IQK_RUNNING)
		return;

	RTWN_DPRINTF(sc, RTWN_DEBUG_CALIB, "Starting IQ calibration (FW)\n");

	cmd.chan = rtwn_chan2centieee(c);
	if (IEEE80211_IS_CHAN_5GHZ(c))
		cmd.band_bw = RTWN_CMD_IQ_BAND_5GHZ;
	else
		cmd.band_bw = RTWN_CMD_IQ_BAND_2GHZ;

	/* TODO: 160MHz */
	if (IEEE80211_IS_CHAN_VHT80(c))
		cmd.band_bw |= RTWN_CMD_IQ_CHAN_WIDTH_80;
	else if (IEEE80211_IS_CHAN_HT40(c) || IEEE80211_IS_CHAN_VHT40(c))
		cmd.band_bw |= RTWN_CMD_IQ_CHAN_WIDTH_40;
	else
		cmd.band_bw |= RTWN_CMD_IQ_CHAN_WIDTH_20;

	cmd.ext_5g_pa_lna = RTWN_CMD_IQ_EXT_PA_5G(rs->ext_pa_5g);
	cmd.ext_5g_pa_lna |= RTWN_CMD_IQ_EXT_LNA_5G(rs->ext_lna_5g);

	if (r88e_fw_cmd(sc, R12A_CMD_IQ_CALIBRATE, &cmd, sizeof(cmd)) != 0) {
		RTWN_DPRINTF(sc, RTWN_DEBUG_CALIB,
		    "error while sending IQ calibration command to FW!\n");
		return;
	}

	rs->rs_flags |= R12A_IQK_RUNNING;
}

int
r21a_iq_calib_fw_supported(struct rtwn_softc *sc)
{
	if (sc->fwver == 0x16)
		return (1);

	return (0);
}

void
r12a_save_bb_afe_vals(struct rtwn_softc *sc, uint32_t vals[],
    const uint16_t regs[], int size)
{
	int i;

	/* Select page C. */
	rtwn_bb_setbits(sc, R12A_TXAGC_TABLE_SELECT, 0x80000000, 0);

	for (i = 0; i < size; i++)
		vals[i] = rtwn_bb_read(sc, regs[i]);
}

void
r12a_restore_bb_afe_vals(struct rtwn_softc *sc, uint32_t vals[],
    const uint16_t regs[], int size)
{
	int i;

	/* Select page C. */
	rtwn_bb_setbits(sc, R12A_TXAGC_TABLE_SELECT, 0x80000000, 0);

	for (i = 0; i < size; i++)
		rtwn_bb_write(sc, regs[i], vals[i]);
}

void
r12a_save_rf_vals(struct rtwn_softc *sc, uint32_t vals[],
    const uint8_t regs[], int size)
{
	int c, i;

	/* Select page C. */
	rtwn_bb_setbits(sc, R12A_TXAGC_TABLE_SELECT, 0x80000000, 0);

	for (c = 0; c < sc->nrxchains; c++)
		for (i = 0; i < size; i++)
			vals[c * size + i] = rtwn_rf_read(sc, c, regs[i]);
}

void
r12a_restore_rf_vals(struct rtwn_softc *sc, uint32_t vals[],
    const uint8_t regs[], int size)
{
	int c, i;

	/* Select page C. */
	rtwn_bb_setbits(sc, R12A_TXAGC_TABLE_SELECT, 0x80000000, 0);

	for (c = 0; c < sc->nrxchains; c++)
		for (i = 0; i < size; i++)
			rtwn_rf_write(sc, c, regs[i], vals[c * size + i]);
}

void
r21a_iq_calib_sw(struct rtwn_softc *sc)
{
#define R21A_MAX_NRXCHAINS	2
	uint32_t saved_bb_vals[nitems(r21a_iq_bb_regs)];
	uint32_t saved_afe_vals[nitems(r21a_iq_afe_regs)];
	uint32_t saved_rf_vals[nitems(r21a_iq_rf_regs) * R21A_MAX_NRXCHAINS];

	KASSERT(sc->nrxchains <= R21A_MAX_NRXCHAINS,
	    ("nrxchains > %d (%d)\n", R21A_MAX_NRXCHAINS, sc->nrxchains));

	RTWN_DPRINTF(sc, RTWN_DEBUG_CALIB, "%s: SW IQ calibration: TODO\n",
	    __func__);

	/* Save registers. */
	r12a_save_bb_afe_vals(sc, saved_bb_vals, r21a_iq_bb_regs,
	    nitems(r21a_iq_bb_regs));
	r12a_save_bb_afe_vals(sc, saved_afe_vals, r21a_iq_afe_regs,
	    nitems(r21a_iq_afe_regs));
	r12a_save_rf_vals(sc, saved_rf_vals, r21a_iq_rf_regs,
	    nitems(r21a_iq_rf_regs));

#ifdef RTWN_TODO
	/* Configure MAC. */
	r12a_iq_config_mac(sc);
	r21a_iq_tx(sc);
#endif

	/* Restore registers. */
	r12a_restore_rf_vals(sc, saved_rf_vals, r21a_iq_rf_regs,
	    nitems(r21a_iq_rf_regs));
	r12a_restore_bb_afe_vals(sc, saved_afe_vals, r21a_iq_afe_regs,
	    nitems(r21a_iq_afe_regs));

	/* Select page C1. */
	rtwn_bb_setbits(sc, R12A_TXAGC_TABLE_SELECT, 0, 0x80000000);

	rtwn_bb_write(sc, R12A_SLEEP_NAV(0), 0);
	rtwn_bb_write(sc, R12A_PMPD(0), 0);
	rtwn_bb_write(sc, 0xc88, 0);
	rtwn_bb_write(sc, 0xc8c, 0x3c000000);
	rtwn_bb_write(sc, 0xc90, 0x80);
	rtwn_bb_write(sc, 0xc94, 0);
	rtwn_bb_write(sc, 0xcc4, 0x20040000);
	rtwn_bb_write(sc, 0xcc8, 0x20000000);
	rtwn_bb_write(sc, 0xcb8, 0);

	r12a_restore_bb_afe_vals(sc, saved_bb_vals, r21a_iq_bb_regs,
	    nitems(r21a_iq_bb_regs));
#undef R21A_MAX_NRXCHAINS
}

void
r12a_iq_calib(struct rtwn_softc *sc)
{
#ifndef RTWN_WITHOUT_UCODE
	if ((sc->sc_flags & RTWN_FW_LOADED) &&
	    rtwn_r12a_iq_calib_fw_supported(sc))
		r12a_iq_calib_fw(sc);
	else
#endif
		rtwn_r12a_iq_calib_sw(sc);
}

static void
rtwn_usb_setup_queues(struct rtwn_softc *sc)
{
	int hasnq, haslq, nqueues, nqpages, nrempages;

	/* Get Tx queues to USB endpoints mapping. */
	hasnq = haslq = 0;
	switch (sc->ntx) {
	case 4:
	case 3:
		haslq = 1;
		/* FALLTHROUGH */
	case 2:
		hasnq = 1;
		/* FALLTHROUGH */
	default:
		break;
	}
	nqueues = 1 + hasnq + haslq;

	/* Get the number of pages for each queue. */
	nqpages = (sc->page_count - sc->npubqpages) / nqueues;

	/*
	 * The remaining pages are assigned to the high priority
	 * queue.
	 */
	nrempages = (sc->page_count - sc->npubqpages) % nqueues;

	sc->nhqpages = nqpages + nrempages;
	sc->nnqpages = (hasnq ? nqpages : 0);
	sc->nlqpages = (haslq ? nqpages : 0);
}

static int
rtwn_dma_init(struct rtwn_softc *sc)
{
#define RTWN_CHK(res) do {	\
	if (res != 0)		\
		return (EIO);	\
} while(0)
	uint8_t tx_boundary;
	int error;

	/* Initialize LLT table. */
	error = r92c_llt_init(sc);
	if (error != 0)
		return (error);

	/* nbt_wifi: sc_enable_mac_txrx is a no-op on the RTL8821AU */

	/* Set the number of pages for each queue. */
	RTWN_DPRINTF(sc, RTWN_DEBUG_RESET,
	    "%s: pages per queue: high %d, normal %d, low %d, public %d\n",
	    __func__, sc->nhqpages, sc->nnqpages, sc->nlqpages,
	    sc->npubqpages);

	RTWN_CHK(rtwn_write_1(sc, R92C_RQPN_NPQ, sc->nnqpages));
	RTWN_CHK(rtwn_write_4(sc, R92C_RQPN,
	    /* Set number of pages for public queue. */
	    SM(R92C_RQPN_PUBQ, sc->npubqpages) |
	    /* Set number of pages for high priority queue. */
	    SM(R92C_RQPN_HPQ, sc->nhqpages) |
	    /* Set number of pages for low priority queue. */
	    SM(R92C_RQPN_LPQ, sc->nlqpages) |
	    /* Load values. */
	    R92C_RQPN_LD));

	/* Initialize TX buffer boundary. */
	KASSERT(sc->page_count < 255 && sc->page_count > 0,
	    ("page_count is %d\n", sc->page_count));
	tx_boundary = sc->page_count + 1;
	RTWN_CHK(rtwn_write_1(sc, R92C_TXPKTBUF_BCNQ_BDNY, tx_boundary));
	RTWN_CHK(rtwn_write_1(sc, R92C_TXPKTBUF_MGQ_BDNY, tx_boundary));
	RTWN_CHK(rtwn_write_1(sc, R92C_TXPKTBUF_WMAC_LBK_BF_HD, tx_boundary));
	RTWN_CHK(rtwn_write_1(sc, R92C_TRXFF_BNDY, tx_boundary));
	RTWN_CHK(rtwn_write_1(sc, R92C_TDECTRL + 1, tx_boundary));

	error = r21a_init_bcnq1_boundary(sc);
	if (error != 0)
		return (error);

	/* Set queue to USB pipe mapping. */
	/* Note: PCIe devices are using some magic number here. */
	error = r92cu_set_qmap(sc);
	if (error != 0)
		return (error);

	/* Configure Tx/Rx DMA (PCIe): nbt_wifi: none on USB */

	/* Set Tx/Rx transfer page boundary. */
	RTWN_CHK(rtwn_write_2(sc, R92C_TRXFF_BNDY + 2,
	    sc->rx_dma_size - 1));

	/* Set Tx/Rx transfer page size: nbt_wifi: a no-op on the RTL8821AU */

	return (0);
}

static int
rtwn_mac_init(struct rtwn_softc *sc)
{
	int i, error;

	/* Write MAC initialization values. */
	for (i = 0; i < sc->mac_size; i++) {
		error = rtwn_write_1(sc, sc->mac_prog[i].reg,
		    sc->mac_prog[i].val);
		if (error != 0)
			return (error);
	}

	return (0);
}

static void
rtwn_mrr_init(struct rtwn_softc *sc)
{
	int i;

	/* Drop rate index by 1 per retry. */
	for (i = 0; i < R92C_DARFRC_SIZE; i++) {
		rtwn_write_1(sc, R92C_DARFRC + i, i + 1);
		rtwn_write_1(sc, R92C_RARFRC + i, i + 1);
	}
}

static void
rtwn_set_mode(struct rtwn_softc *sc, uint8_t mode, int id)
{

	rtwn_setbits_1(sc, R92C_MSR, R92C_MSR_MASK << id * 2, mode << id * 2);
}

static int
rtwn_set_bssid(struct rtwn_softc *sc, const uint8_t *bssid, int id)
{
	int error;

	error = rtwn_write_4(sc, R92C_BSSID(id), le32dec(&bssid[0]));
	if (error != 0)
		return (error);
	error = rtwn_write_2(sc, R92C_BSSID(id) + 4, le16dec(&bssid[4]));

	return (error);
}

static int
rtwn_set_macaddr(struct rtwn_softc *sc, const uint8_t *addr, int id)
{
	int error;

	error = rtwn_write_4(sc, R92C_MACID(id), le32dec(&addr[0]));
	if (error != 0)
		return (error);
	error = rtwn_write_2(sc, R92C_MACID(id) + 4, le16dec(&addr[4]));

	return (error);
}

void
r92c_init_beacon_timer(struct rtwn_softc *sc)
{
	rtwn_write_1(sc, R92C_DRVERLYINT, 0x05);
}

static void
rtwn_init_beacon_reg(struct rtwn_softc *sc)
{
	rtwn_write_1(sc, R92C_BCN_CTRL(0), R92C_BCN_CTRL_DIS_TSF_UDT0);
	rtwn_write_1(sc, R92C_BCN_CTRL(1), R92C_BCN_CTRL_DIS_TSF_UDT0);
	rtwn_write_2(sc, R92C_TBTT_PROHIBIT, 0x6404);
	r92c_init_beacon_timer(sc);
	rtwn_write_1(sc, R92C_BCNDMATIM, 0x02);
	rtwn_write_2(sc, R92C_BCNTCFG, 0x660f);
}

static void
rtwn_set_ack_preamble(struct rtwn_softc *sc)
{
	uint32_t reg;

	reg = rtwn_read_4(sc, R92C_WMAC_TRXPTCL_CTL);
	if (sc->sc_ic.ic_flags & IEEE80211_F_SHPREAMBLE)
		reg |= R92C_WMAC_TRXPTCL_SHPRE;
	else
		reg &= ~R92C_WMAC_TRXPTCL_SHPRE;
	rtwn_write_4(sc, R92C_WMAC_TRXPTCL_CTL, reg);
}

static void
rtwn_usb_drop_incorrect_tx(struct rtwn_softc *sc)
{

	rtwn_setbits_1_shift(sc, R92C_TXDMA_OFFSET_CHK, 0,
	    R92C_TXDMA_OFFSET_DROP_DATA_EN, 1);
}

int
r92cu_set_qmap(struct rtwn_softc *sc)
{
	switch (sc->ntx) {
	case 1:
		return (rtwn_write_2(sc, R92C_TRXDMA_CTRL,
		    R92C_TRXDMA_CTRL_QMAP_HQ));
	case 2:
		return (rtwn_write_2(sc, R92C_TRXDMA_CTRL,
		    R92C_TRXDMA_CTRL_QMAP_HQ_NQ));
	default:
		return (rtwn_write_2(sc, R92C_TRXDMA_CTRL,
		    R92C_TRXDMA_CTRL_QMAP_3EP));
	}
}

void
r92c_init_edca(struct rtwn_softc *sc)
{
	/* SIFS */
	rtwn_write_2(sc, R92C_SPEC_SIFS, 0x100a);
	rtwn_write_2(sc, R92C_MAC_SPEC_SIFS, 0x100a);
	rtwn_write_2(sc, R92C_SIFS_CCK, 0x100a);
	rtwn_write_2(sc, R92C_SIFS_OFDM, 0x100a);
	/* TXOP */
	rtwn_write_4(sc, R92C_EDCA_BE_PARAM, 0x005ea42b);
	rtwn_write_4(sc, R92C_EDCA_BK_PARAM, 0x0000a44f);
	rtwn_write_4(sc, R92C_EDCA_VI_PARAM, 0x005ea324);
	rtwn_write_4(sc, R92C_EDCA_VO_PARAM, 0x002fa226);
}

void
r12a_init_edca(struct rtwn_softc *sc)
{
	r92c_init_edca(sc);

	/* 80 MHz clock */
	rtwn_write_1(sc, R92C_USTIME_TSF, 0x50);
	rtwn_write_1(sc, R92C_USTIME_EDCA, 0x50);
}

int
r92c_init_rf_chain(struct rtwn_softc *sc,
    const struct rtwn_rf_prog *rf_prog, int chain)
{
	int i, j;

	RTWN_DPRINTF(sc, RTWN_DEBUG_RESET, "%s: chain %d\n",
	    __func__, chain);

	for (i = 0; rf_prog[i].reg != NULL; i++) {
		const struct rtwn_rf_prog *prog = &rf_prog[i];

		while (!r21a_check_condition(sc, prog->cond)) {
			KASSERT(prog->next != NULL,
			    ("%s: wrong condition value (i %d)\n",
			    __func__, i));
			prog = prog->next;
		}

		for (j = 0; j < prog->count; j++) {
			RTWN_DPRINTF(sc, RTWN_DEBUG_RESET,
			    "RF: reg 0x%02x, val 0x%05x\n",
			    prog->reg[j], prog->val[j]);
			/*
			 * These are fake RF registers offsets that
			 * indicate a delay is required.
			 */
			/* NB: we are using 'value' to store required delay. */
			if (prog->reg[j] > 0xf8) {
				rtwn_delay(sc, prog->val[j]);
				continue;
			}

			rtwn_rf_write(sc, chain, prog->reg[j], prog->val[j]);
			rtwn_delay(sc, 1);
		}
	}

	return (i);
}

void
r12a_init_bb(struct rtwn_softc *sc)
{
	int i, j;

	rtwn_setbits_1(sc, R92C_SYS_FUNC_EN, 0, R92C_SYS_FUNC_EN_USBA);

	/* Enable BB and RF. */
	rtwn_setbits_1(sc, R92C_SYS_FUNC_EN, 0,
	    R92C_SYS_FUNC_EN_BBRSTB | R92C_SYS_FUNC_EN_BB_GLB_RST);

	/* PathA RF Power On. */
	rtwn_write_1(sc, R92C_RF_CTRL,
	    R92C_RF_CTRL_EN | R92C_RF_CTRL_RSTB | R92C_RF_CTRL_SDMRSTB);

	/* PathB RF Power On. */
	rtwn_write_1(sc, R12A_RF_B_CTRL,
	    R92C_RF_CTRL_EN | R92C_RF_CTRL_RSTB | R92C_RF_CTRL_SDMRSTB);

	/* Write BB initialization values. */
	for (i = 0; i < sc->bb_size; i++) {
		const struct rtwn_bb_prog *bb_prog = &sc->bb_prog[i];

		while (!r21a_check_condition(sc, bb_prog->cond)) {
			KASSERT(bb_prog->next != NULL,
			    ("%s: wrong condition value (i %d)\n",
			    __func__, i));
			bb_prog = bb_prog->next;
		}

		for (j = 0; j < bb_prog->count; j++) {
			RTWN_DPRINTF(sc, RTWN_DEBUG_RESET,
			    "BB: reg 0x%03x, val 0x%08x\n",
			    bb_prog->reg[j], bb_prog->val[j]);

			rtwn_bb_write(sc, bb_prog->reg[j], bb_prog->val[j]);
			rtwn_delay(sc, 1);
		}
	}

	/* XXX meshpoint mode? */

	/* Write AGC values. */
	for (i = 0; i < sc->agc_size; i++) {
		const struct rtwn_agc_prog *agc_prog = &sc->agc_prog[i];

		while (!r21a_check_condition(sc, agc_prog->cond)) {
			KASSERT(agc_prog->next != NULL,
			    ("%s: wrong condition value (2) (i %d)\n",
			    __func__, i));
			agc_prog = agc_prog->next;
		}

		for (j = 0; j < agc_prog->count; j++) {
			RTWN_DPRINTF(sc, RTWN_DEBUG_RESET,
			    "AGC: val 0x%08x\n", agc_prog->val[j]);

			rtwn_bb_write(sc, 0x81c, agc_prog->val[j]);
			rtwn_delay(sc, 1);
		}
	}

	for (i = 0; i < sc->nrxchains; i++) {
		rtwn_bb_write(sc, R12A_INITIAL_GAIN(i), 0x22);
		rtwn_delay(sc, 1);
		rtwn_bb_write(sc, R12A_INITIAL_GAIN(i), 0x20);
		rtwn_delay(sc, 1);
	}

	rtwn_r12a_crystalcap_write(sc);

	if (rtwn_bb_read(sc, R12A_CCK_RPT_FORMAT) & R12A_CCK_RPT_FORMAT_HIPWR)
		sc->sc_flags |= RTWN_FLAG_CCK_HIPWR;
}

void
r12a_init_rf(struct rtwn_softc *sc)
{
	int chain, i;

	for (chain = 0, i = 0; chain < sc->nrxchains; chain++, i++) {
		/* Write RF initialization values for this chain. */
		i += r92c_init_rf_chain(sc, &sc->rf_prog[i], chain);
	}
}

void
r12a_init_intr(struct rtwn_softc *sc)
{
	rtwn_write_4(sc, R88E_HIMR, 0);
	rtwn_write_4(sc, R88E_HIMRE, 0);
}

void
r12a_init_antsel(struct rtwn_softc *sc)
{
	uint32_t reg;

	rtwn_write_1(sc, R92C_LEDCFG2, 0x82);
	rtwn_bb_setbits(sc, R92C_FPGA0_RFPARAM(0), 0, 0x2000);
	reg = rtwn_bb_read(sc, R92C_FPGA0_RFIFACEOE(0));
	sc->sc_ant = MS(reg, R92C_FPGA0_RFIFACEOE0_ANT);
}

uint32_t
r12a_c_cut_rf_read(struct rtwn_softc *sc, int chain, uint8_t addr)
{
	uint32_t pi_mode, val;

	val = rtwn_bb_read(sc, R12A_HSSI_PARAM1(chain));
	pi_mode = (val & R12A_HSSI_PARAM1_PI) ? 1 : 0;

	rtwn_bb_setbits(sc, R12A_HSSI_PARAM2,
	    R12A_HSSI_PARAM2_READ_ADDR_MASK, addr);
	rtwn_delay(sc, 20);

	val = rtwn_bb_read(sc, pi_mode ? R12A_HSPI_READBACK(chain) :
	    R12A_LSSI_READBACK(chain));

	return (MS(val, R92C_LSSI_READBACK_DATA));
}

void
r12a_rf_write(struct rtwn_softc *sc, int chain, uint8_t addr,
    uint32_t val)
{
	rtwn_bb_write(sc, R12A_LSSI_PARAM(chain),
	    SM(R88E_LSSI_PARAM_ADDR, addr) |
	    SM(R92C_LSSI_PARAM_DATA, val));
}

void
r12au_init_rx_agg(struct rtwn_softc *sc)
{
	struct r12a_softc *rs = sc->sc_priv;

	/* Rx aggregation (USB). */
	rtwn_write_2(sc, R92C_RXDMA_AGG_PG_TH,
	    rs->ac_usb_dma_size | (rs->ac_usb_dma_time << 8));
	rtwn_setbits_1(sc, R92C_TRXDMA_CTRL, 0,
	    R92C_TRXDMA_CTRL_RXDMA_AGG_EN);
}

void
r12au_init_burstlen_usb2(struct rtwn_softc *sc)
{
	const uint8_t dma_count = R12A_DMA_MODE | SM(R12A_BURST_CNT, 3);

	if ((rtwn_read_1(sc, R92C_USB_INFO) & 0x30) == 0) {
		/* Set burst packet length to 512 B. */
		rtwn_setbits_1(sc, R12A_RXDMA_PRO, R12A_BURST_SZ_M,
		    dma_count | SM(R12A_BURST_SZ, R12A_BURST_SZ_USB2));
	} else {
		/* Set burst packet length to 64 B. */
		rtwn_setbits_1(sc, R12A_RXDMA_PRO, R12A_BURST_SZ_M,
		    dma_count | SM(R12A_BURST_SZ, R12A_BURST_SZ_USB1));
	}
}

static void
r12au_arfb_init(struct rtwn_softc *sc)
{
	/* ARFB table 9 for 11ac 5G 2SS. */
	rtwn_write_4(sc, R12A_ARFR_5G(0), 0x00000010);
	rtwn_write_4(sc, R12A_ARFR_5G(0) + 4, 0xfffff000);

	/* ARFB table 10 for 11ac 5G 1SS. */
	rtwn_write_4(sc, R12A_ARFR_5G(1), 0x00000010);
	rtwn_write_4(sc, R12A_ARFR_5G(1) + 4, 0x003ff000);

	/* ARFB table 11 for 11ac 2G 1SS. */
	rtwn_write_4(sc, R12A_ARFR_2G(0), 0x00000015);
	rtwn_write_4(sc, R12A_ARFR_2G(0) + 4, 0x003ff000);

	/* ARFB table 12 for 11ac 2G 2SS. */
	rtwn_write_4(sc, R12A_ARFR_2G(1), 0x00000015);
	rtwn_write_4(sc, R12A_ARFR_2G(1) + 4, 0xffcff000);
}

void
r12au_init_ampdu(struct rtwn_softc *sc)
{
	struct r12a_softc *rs = sc->sc_priv;

	/* Rx interval (USB3). */
	rtwn_write_1(sc, 0xf050, 0x01);

	/* burst length = 4 */
	rtwn_write_2(sc, R92C_RXDMA_STATUS, 0x7400);

	rtwn_write_1(sc, R92C_RXDMA_STATUS + 1, 0xf5);

	/* Setup AMPDU aggregation. */
	rtwn_write_1(sc, R12A_AMPDU_MAX_TIME, rs->ampdu_max_time);
	/*
	 * Note: The vendor driver (hal/rtl8812a_hal_init.c:SetHwReg8812A())
	 * also sets bit 31.
	 */
	/*
	 * TODO: this should be limited to the peer in STA mode,
	 * and perhaps the minimum A-MPDU of all VAPs/peers in
	 * multi-STA / other operating modes.
	 */
	rtwn_write_4(sc, R12A_AMPDU_MAX_LENGTH,
	    rs->ampdu_max_size | (1<<31));

	/* 80 MHz clock (again?) */
	rtwn_write_1(sc, R92C_USTIME_TSF, 0x50);
	rtwn_write_1(sc, R92C_USTIME_EDCA, 0x50);

	rtwn_r12a_init_burstlen(sc);

	/* Enable single packet AMPDU. */
	rtwn_setbits_1(sc, R12A_HT_SINGLE_AMPDU, 0,
	    R12A_HT_SINGLE_AMPDU_PKT_ENA);

	/* 11K packet length for VHT. */
	rtwn_write_1(sc, R92C_RX_PKT_LIMIT, 0x18);

	rtwn_write_1(sc, R92C_PIFS, 0);

	rtwn_write_2(sc, R92C_MAX_AGGR_NUM, 0x1f1f);

	rtwn_r12a_init_ampdu_fwhw(sc);

	/* Do not reset MAC. */
	rtwn_setbits_1(sc, R92C_RSV_CTRL, 0, 0x60);

	r12au_arfb_init(sc);
}

void
r12au_post_init(struct rtwn_softc *sc)
{

	/* Setup RTS BW (equal to data BW). */
	rtwn_setbits_1(sc, R92C_QUEUE_CTRL, 0x08, 0);

	rtwn_write_1(sc, R12A_EARLY_MODE_CONTROL + 3, 0x01);

	/* Reset USB mode switch setting. */
	rtwn_write_1(sc, R12A_SDIO_CTRL, 0);
	rtwn_write_1(sc, R92C_ACLK_MON, 0);

	rtwn_write_1(sc, R92C_USB_HRPWM, 0);

	/* nbt_wifi: no rate control (nbt_wifi picks the rates itself) */
}

void
r92cu_init_tx_agg(struct rtwn_softc *sc)
{
	uint32_t reg;

	reg = rtwn_read_4(sc, R92C_TDECTRL);
	reg = RW(reg, R92C_TDECTRL_BLK_DESC_NUM, sc->tx_agg_desc_num);
	rtwn_write_4(sc, R92C_TDECTRL, reg);
}

void
r21au_init_tx_agg(struct rtwn_softc *sc)
{
	r92cu_init_tx_agg(sc);

	rtwn_write_1(sc, R21A_DWBCN1_CTRL, sc->tx_agg_desc_num << 1);
}

void
rtwn_set_basicrates(struct rtwn_softc *sc, uint32_t rates)
{

	RTWN_DPRINTF(sc, RTWN_DEBUG_RA, "%s: rates 0x%08X\n", __func__, rates);

	rtwn_setbits_4(sc, R92C_RRSR, R92C_RRSR_RATE_BITMAP_M, rates);
}

/*
 * Configure the initial RTS rate to use.
 */
void
rtwn_set_rts_rate(struct rtwn_softc *sc, uint32_t rates)
{
	uint8_t ridx;

	/*
	 * We shouldn't set the initial RTS/CTS generation rate
	 * as the highest available rate - that may end up
	 * with trying to configure something like MCS1 RTS/CTS.
	 *
	 * Instead, choose a suitable low OFDM/CCK rate based
	 * on the basic rate bitmask.  Assume the caller
	 * has filtered out CCK modes in 5GHz.
	 */
	rates &= (1 << RTWN_RIDX_CCK1) | (1 << RTWN_RIDX_CCK55) |
	    (1 << RTWN_RIDX_CCK11) | (1 << RTWN_RIDX_OFDM6) |
	    (1 << RTWN_RIDX_OFDM9) | (1 << RTWN_RIDX_OFDM12) |
	    (1 << RTWN_RIDX_OFDM18) | (1 << RTWN_RIDX_OFDM24);
	if (rates == 0) {
		device_printf(sc->sc_dev,
		    "WARNING: no configured basic RTS rate!\n");
		return;
	}
	ridx = fls(rates) - 1;

	RTWN_DPRINTF(sc, RTWN_DEBUG_RA,
	    "%s: mask=0x%08x, ridx=%d\n",
	    __func__, rates, ridx);

	rtwn_write_1(sc, R92C_INIRTS_RATE_SEL, ridx);
}

static void
r12a_write_txpower_ht(struct rtwn_softc *sc, int chain,
    struct ieee80211_channel *c, uint8_t power[RTWN_RIDX_COUNT])
{

	/* Write per-MCS Tx power. */
	rtwn_bb_write(sc, R12A_TXAGC_MCS3_0(chain),
	    SM(R12A_TXAGC_MCS0, power[RTWN_RIDX_HT_MCS(0)]) |
	    SM(R12A_TXAGC_MCS1, power[RTWN_RIDX_HT_MCS(1)]) |
	    SM(R12A_TXAGC_MCS2, power[RTWN_RIDX_HT_MCS(2)]) |
	    SM(R12A_TXAGC_MCS3, power[RTWN_RIDX_HT_MCS(3)]));
	rtwn_bb_write(sc, R12A_TXAGC_MCS7_4(chain),
	    SM(R12A_TXAGC_MCS4, power[RTWN_RIDX_HT_MCS(4)]) |
	    SM(R12A_TXAGC_MCS5, power[RTWN_RIDX_HT_MCS(5)]) |
	    SM(R12A_TXAGC_MCS6, power[RTWN_RIDX_HT_MCS(6)]) |
	    SM(R12A_TXAGC_MCS7, power[RTWN_RIDX_HT_MCS(7)]));
	if (sc->ntxchains >= 2) {
		rtwn_bb_write(sc, R12A_TXAGC_MCS11_8(chain),
		    SM(R12A_TXAGC_MCS8,  power[RTWN_RIDX_HT_MCS(8)]) |
		    SM(R12A_TXAGC_MCS9,  power[RTWN_RIDX_HT_MCS(9)]) |
		    SM(R12A_TXAGC_MCS10, power[RTWN_RIDX_HT_MCS(10)]) |
		    SM(R12A_TXAGC_MCS11, power[RTWN_RIDX_HT_MCS(11)]));
		rtwn_bb_write(sc, R12A_TXAGC_MCS15_12(chain),
		    SM(R12A_TXAGC_MCS12, power[RTWN_RIDX_HT_MCS(12)]) |
		    SM(R12A_TXAGC_MCS13, power[RTWN_RIDX_HT_MCS(13)]) |
		    SM(R12A_TXAGC_MCS14, power[RTWN_RIDX_HT_MCS(14)]) |
		    SM(R12A_TXAGC_MCS15, power[RTWN_RIDX_HT_MCS(15)]));
	}

	/* TODO: HT MCS 16 -> 31 */
}

static void
r12a_write_txpower_vht(struct rtwn_softc *sc, int chain,
    struct ieee80211_channel *c, uint8_t power[RTWN_RIDX_COUNT])
{

	/* 1SS, MCS 0..3 */
	rtwn_bb_write(sc, R12A_TXAGC_NSS1IX3_1IX0(chain),
	    SM(R12A_TXAGC_NSS1_MCS0, power[RTWN_RIDX_VHT_MCS(0, 0)]) |
	    SM(R12A_TXAGC_NSS1_MCS1, power[RTWN_RIDX_VHT_MCS(0, 1)]) |
	    SM(R12A_TXAGC_NSS1_MCS2, power[RTWN_RIDX_VHT_MCS(0, 2)]) |
	    SM(R12A_TXAGC_NSS1_MCS3, power[RTWN_RIDX_VHT_MCS(0, 3)]));

	/* 1SS, MCS 4..7 */
	rtwn_bb_write(sc, R12A_TXAGC_NSS1IX7_1IX4(chain),
	    SM(R12A_TXAGC_NSS1_MCS4, power[RTWN_RIDX_VHT_MCS(0, 4)]) |
	    SM(R12A_TXAGC_NSS1_MCS5, power[RTWN_RIDX_VHT_MCS(0, 5)]) |
	    SM(R12A_TXAGC_NSS1_MCS6, power[RTWN_RIDX_VHT_MCS(0, 6)]) |
	    SM(R12A_TXAGC_NSS1_MCS7, power[RTWN_RIDX_VHT_MCS(0, 7)]));

	/* 1SS, MCS 8,9 ; 2SS MCS0, 1 */
	if (sc->ntxchains == 1) {
		rtwn_bb_write(sc, R12A_TXAGC_NSS2IX1_1IX8(chain),
		    SM(R12A_TXAGC_NSS1_MCS8, power[RTWN_RIDX_VHT_MCS(0, 8)]) |
		    SM(R12A_TXAGC_NSS1_MCS9, power[RTWN_RIDX_VHT_MCS(0, 9)]) |
		    SM(R12A_TXAGC_NSS2_MCS0, 0) |
		    SM(R12A_TXAGC_NSS2_MCS1, 0));
	} else {
		rtwn_bb_write(sc, R12A_TXAGC_NSS2IX1_1IX8(chain),
		    SM(R12A_TXAGC_NSS1_MCS8, power[RTWN_RIDX_VHT_MCS(0, 8)]) |
		    SM(R12A_TXAGC_NSS1_MCS9, power[RTWN_RIDX_VHT_MCS(0, 9)]) |
		    SM(R12A_TXAGC_NSS2_MCS0, power[RTWN_RIDX_VHT_MCS(1, 0)]) |
		    SM(R12A_TXAGC_NSS2_MCS1, power[RTWN_RIDX_VHT_MCS(1, 1)]));
	}

	/* 2SS MCS 2..5 */
	if (sc->ntxchains > 1) {
		rtwn_bb_write(sc, R12A_TXAGC_NSS2IX5_2IX2(chain),
		    SM(R12A_TXAGC_NSS2_MCS2, power[RTWN_RIDX_VHT_MCS(1, 2)]) |
		    SM(R12A_TXAGC_NSS2_MCS3, power[RTWN_RIDX_VHT_MCS(1, 3)]) |
		    SM(R12A_TXAGC_NSS2_MCS4, power[RTWN_RIDX_VHT_MCS(1, 4)]) |
		    SM(R12A_TXAGC_NSS2_MCS5, power[RTWN_RIDX_VHT_MCS(1, 5)]));
	}

	/* 2SS MCS 6..9 */
	if (sc->ntxchains > 1) {
		rtwn_bb_write(sc, R12A_TXAGC_NSS2IX9_2IX6(chain),
		    SM(R12A_TXAGC_NSS2_MCS2, power[RTWN_RIDX_VHT_MCS(1, 6)]) |
		    SM(R12A_TXAGC_NSS2_MCS3, power[RTWN_RIDX_VHT_MCS(1, 7)]) |
		    SM(R12A_TXAGC_NSS2_MCS4, power[RTWN_RIDX_VHT_MCS(1, 8)]) |
		    SM(R12A_TXAGC_NSS2_MCS5, power[RTWN_RIDX_VHT_MCS(1, 9)]));
	}

	/* TODO: 3SS, 4SS VHT rates */
}

static void
r12a_write_txpower_cck(struct rtwn_softc *sc, int chain,
    struct ieee80211_channel *c, uint8_t power[RTWN_RIDX_COUNT])
{

	if (IEEE80211_IS_CHAN_2GHZ(c)) {
		/* Write per-CCK rate Tx power. */
		rtwn_bb_write(sc, R12A_TXAGC_CCK11_1(chain),
		    SM(R12A_TXAGC_CCK1,  power[RTWN_RIDX_CCK1]) |
		    SM(R12A_TXAGC_CCK2,  power[RTWN_RIDX_CCK2]) |
		    SM(R12A_TXAGC_CCK55, power[RTWN_RIDX_CCK55]) |
		    SM(R12A_TXAGC_CCK11, power[RTWN_RIDX_CCK11]));
	}
}

static void
r12a_write_txpower_ofdm(struct rtwn_softc *sc, int chain,
    struct ieee80211_channel *c, uint8_t power[RTWN_RIDX_COUNT])
{

	/* Write per-OFDM rate Tx power. */
	rtwn_bb_write(sc, R12A_TXAGC_OFDM18_6(chain),
	    SM(R12A_TXAGC_OFDM06, power[RTWN_RIDX_OFDM6]) |
	    SM(R12A_TXAGC_OFDM09, power[RTWN_RIDX_OFDM9]) |
	    SM(R12A_TXAGC_OFDM12, power[RTWN_RIDX_OFDM12]) |
	    SM(R12A_TXAGC_OFDM18, power[RTWN_RIDX_OFDM18]));
	rtwn_bb_write(sc, R12A_TXAGC_OFDM54_24(chain),
	    SM(R12A_TXAGC_OFDM24, power[RTWN_RIDX_OFDM24]) |
	    SM(R12A_TXAGC_OFDM36, power[RTWN_RIDX_OFDM36]) |
	    SM(R12A_TXAGC_OFDM48, power[RTWN_RIDX_OFDM48]) |
	    SM(R12A_TXAGC_OFDM54, power[RTWN_RIDX_OFDM54]));
}

static void
r12a_tx_power_training(struct rtwn_softc *sc, int chain,
    const struct ieee80211_channel *c, uint8_t power[RTWN_RIDX_COUNT])
{
	uint32_t write_data;
	int32_t power_level;
	int i;

	write_data = 0;

	power_level = (int32_t) power[RTWN_RIDX_HT_MCS(7)];
	for (i = 0; i < 3; i++) {
		if (i == 0)
			power_level -= 10;
		else if (i == 1)
			power_level -= 8;
		else
			power_level -= 6;

		/* Handle underflow and the minimum value (2) */
		if (power_level < 2)
			power_level = 2;

		write_data |= ((power_level & 0xff) << (i * 8));
	}

	rtwn_bb_setbits(sc, R12A_TX_PWR_TRAINING(chain),
	    0x00ffffff, write_data);
}

static void
r12a_write_txpower(struct rtwn_softc *sc, int chain,
    struct ieee80211_channel *c, uint8_t power[RTWN_RIDX_COUNT])
{

	r12a_write_txpower_cck(sc, chain, c, power);
	r12a_write_txpower_ofdm(sc, chain, c, power);
	r12a_write_txpower_ht(sc, chain, c, power);
	r12a_write_txpower_vht(sc, chain, c, power);

	r12a_tx_power_training(sc, chain, c, power);
}

static int
r12a_get_power_group(struct rtwn_softc *sc, struct ieee80211_channel *c)
{
	uint8_t chan;
	int group;

	chan = rtwn_chan2centieee(c);
	if (IEEE80211_IS_CHAN_2GHZ(c)) {
		if (chan <= 2)			group = 0;
		else if (chan <= 5)		group = 1;
		else if (chan <= 8)		group = 2;
		else if (chan <= 11)		group = 3;
		else if (chan <= 14)		group = 4;
		else {
			KASSERT(0, ("wrong 2GHz channel %d!\n", chan));
			return (-1);
		}
	} else if (IEEE80211_IS_CHAN_5GHZ(c)) {
		if (chan < 36)
			return (-1);

		if (chan <= 42)			group = 0;
		else if (chan <= 48)		group = 1;
		else if (chan <= 58)		group = 2;
		else if (chan <= 64)		group = 3;
		else if (chan <= 106)		group = 4;
		else if (chan <= 114)		group = 5;
		else if (chan <= 122)		group = 6;
		else if (chan <= 130)		group = 7;
		else if (chan <= 138)		group = 8;
		else if (chan <= 144)		group = 9;
		else if (chan <= 155)		group = 10;
		else if (chan <= 161)		group = 11;
		else if (chan <= 171)		group = 12;
		else if (chan <= 177)		group = 13;
		else {
			KASSERT(0, ("wrong 5GHz channel %d!\n", chan));
			return (-1);
		}
	} else {
		KASSERT(0, ("wrong channel band (flags %08X)\n", c->ic_flags));
		return (-1);
	}

	return (group);
}

static void
r12a_get_txpower(struct rtwn_softc *sc, int chain,
    struct ieee80211_channel *c, uint8_t power[RTWN_RIDX_COUNT])
{
	struct r12a_softc *rs = sc->sc_priv;
	int i, ridx, group, max_mcs, max_vht_mcs;

	/* Determine channel group. */
	group = r12a_get_power_group(sc, c);
	if (group == -1) {	/* shouldn't happen */
		device_printf(sc->sc_dev, "%s: incorrect channel\n", __func__);
		return;
	}

	max_mcs = RTWN_RIDX_HT_MCS(sc->ntxchains * 8 - 1);
	max_vht_mcs = RTWN_RIDX_VHT_MCS(sc->ntxchains, 9) - 1;

	/* XXX regulatory */
	/* XXX net80211 regulatory */

	if (IEEE80211_IS_CHAN_2GHZ(c)) {
		for (ridx = RTWN_RIDX_CCK1; ridx <= RTWN_RIDX_CCK11; ridx++)
			power[ridx] = rs->cck_tx_pwr[chain][group];
		for (ridx = RTWN_RIDX_OFDM6; ridx <= max_mcs; ridx++)
			power[ridx] = rs->ht40_tx_pwr_2g[chain][group];

		for (ridx = RTWN_RIDX_OFDM6; ridx <= RTWN_RIDX_OFDM54; ridx++)
			power[ridx] += rs->ofdm_tx_pwr_diff_2g[chain][0];

		for (i = 0; i < sc->ntxchains; i++) {
			uint8_t min_mcs;
			uint8_t pwr_diff;

			if (IEEE80211_IS_CHAN_VHT80(c)) {
				/* Vendor driver uses HT40 values here. */
				pwr_diff = rs->bw40_tx_pwr_diff_2g[chain][i];
			} else
			if (IEEE80211_IS_CHAN_HT40(c) || IEEE80211_IS_CHAN_VHT40(c))
				pwr_diff = rs->bw40_tx_pwr_diff_2g[chain][i];
			else
				pwr_diff = rs->bw20_tx_pwr_diff_2g[chain][i];

			min_mcs = RTWN_RIDX_HT_MCS(i * 8);
			for (ridx = min_mcs; ridx <= max_mcs; ridx++)
				power[ridx] += pwr_diff;
		}
	} else {	/* 5GHz */
		/* OFDM + HT */
		for (ridx = RTWN_RIDX_OFDM6; ridx <= max_mcs; ridx++)
			power[ridx] = rs->ht40_tx_pwr_5g[chain][group];
		/* VHT */
		for (ridx = RTWN_RIDX_VHT_MCS_SHIFT; ridx <= max_vht_mcs; ridx++)
			power[ridx] = rs->ht40_tx_pwr_5g[chain][group];

		/* Add power for OFDM rates */
		for (ridx = RTWN_RIDX_OFDM6; ridx <= RTWN_RIDX_OFDM54; ridx++)
			power[ridx] += rs->ofdm_tx_pwr_diff_5g[chain][0];

		for (i = 0; i < sc->ntxchains; i++) {
			uint8_t min_mcs;
			uint8_t pwr_diff;

			if (IEEE80211_IS_CHAN_VHT80(c)) {
				/* TODO: calculate base value. */
				pwr_diff = rs->bw80_tx_pwr_diff_5g[chain][i];
			} else
			if (IEEE80211_IS_CHAN_HT40(c) || IEEE80211_IS_CHAN_VHT40(c))
				pwr_diff = rs->bw40_tx_pwr_diff_5g[chain][i];
			else
				pwr_diff = rs->bw20_tx_pwr_diff_5g[chain][i];

			/* Adjust HT rates */
			min_mcs = RTWN_RIDX_HT_MCS(i * 8);
			for (ridx = min_mcs; ridx <= max_mcs; ridx++)
				power[ridx] += pwr_diff;

			/* Adjust VHT rates */
			for (ridx = RTWN_RIDX_VHT_MCS(i, 0);
			    ridx <= RTWN_RIDX_VHT_MCS(i, 9);
			    ridx++)
				power[ridx] += pwr_diff;

		}
	}

	/* Apply max limit. */
	for (ridx = RTWN_RIDX_CCK1; ridx <= max_mcs; ridx++) {
		if (power[ridx] > R92C_MAX_TX_PWR)
			power[ridx] = R92C_MAX_TX_PWR;
	}
	for (ridx = RTWN_RIDX_VHT_MCS(0, 0);
	    ridx <= RTWN_RIDX_VHT_MCS(3, 9);
	    ridx++) {
		if (power[ridx] > R92C_MAX_TX_PWR)
			power[ridx] = R92C_MAX_TX_PWR;
	}

#ifdef RTWN_DEBUG
	if (sc->sc_debug & RTWN_DEBUG_TXPWR) {
		/* Dump per-rate Tx power values. */
		printf("Tx power for chain %d:\n", chain);
		for (ridx = RTWN_RIDX_CCK1; ridx <= max_mcs; ridx++)
			printf("Rate %d = %u\n", ridx, power[ridx]);
		/* TODO: dump VHT 0..9 for each spatial stream */
	}
#endif
}

static void
r12a_set_txpower(struct rtwn_softc *sc, struct ieee80211_channel *c)
{
	uint8_t power[RTWN_RIDX_COUNT];
	int i;

	for (i = 0; i < sc->ntxchains; i++) {
		memset(power, 0, sizeof(power));
		/* Compute per-rate Tx power values. */
		r12a_get_txpower(sc, i, c, power);
		/* Write per-rate Tx power values to hardware. */
		r12a_write_txpower(sc, i, c, power);
	}
}

void
r12a_fix_spur(struct rtwn_softc *sc, struct ieee80211_channel *c)
{
	struct r12a_softc *rs = sc->sc_priv;
	uint16_t chan = rtwn_chan2centieee(c);

	if (rs->chip & R12A_CHIP_C_CUT) {
		if (IEEE80211_IS_CHAN_HT40(c) && chan == 11) {
			rtwn_bb_setbits(sc, R12A_RFMOD, 0, 0xc00);
			rtwn_bb_setbits(sc, R12A_ADC_BUF_CLK, 0, 0x40000000);
		} else {
			rtwn_bb_setbits(sc, R12A_RFMOD, 0x400, 0x800);

			if ((IEEE80211_IS_CHAN_B(c) ||
			    IEEE80211_IS_CHAN_ANYG(c) ||
			    IEEE80211_IS_CHAN_HT20(c)) &&	/* 2GHz, 20 MHz */
			    (chan == 13 || chan == 14)) {
				rtwn_bb_setbits(sc, R12A_RFMOD, 0, 0x300);
				rtwn_bb_setbits(sc, R12A_ADC_BUF_CLK,
				    0, 0x40000000);
			} else if (IEEE80211_IS_CHAN_HT40(c) ||
			    IEEE80211_IS_CHAN_VHT40(c)) {
				/* XXX double check! */
				rtwn_bb_setbits(sc, R12A_ADC_BUF_CLK,
				    0, 0x40000000);
			} else if (IEEE80211_IS_CHAN_VHT80(c)) {
				/* XXX double check! */
				rtwn_bb_setbits(sc, R12A_RFMOD, 0x100, 0x200);
				rtwn_bb_setbits(sc, R12A_ADC_BUF_CLK,
				    0x40000000, 0);
			}
		}
	} else {
		/* Set ADC clock to 160M to resolve 2480 MHz spur. */
		if ((IEEE80211_IS_CHAN_B(c) ||
		    IEEE80211_IS_CHAN_ANYG(c) ||
		    IEEE80211_IS_CHAN_HT20(c)) &&	/* 2GHz, 20 MHz */
		    (chan == 13 || chan == 14))
			rtwn_bb_setbits(sc, R12A_RFMOD, 0, 0x300);
		else if (IEEE80211_IS_CHAN_2GHZ(c))
			rtwn_bb_setbits(sc, R12A_RFMOD, 0x100, 0x200);
	}
}

static void
r12a_set_band(struct rtwn_softc *sc, struct ieee80211_channel *c)
{
	struct r12a_softc *rs = sc->sc_priv;
	uint32_t basicrates;
	uint8_t swing;
	int i;

	/* Check if band was changed. */
	if ((sc->sc_flags & (RTWN_STARTED | RTWN_RUNNING)) !=
	    RTWN_STARTED && IEEE80211_IS_CHAN_5GHZ(c) ^
	    !(rtwn_read_1(sc, R12A_CCK_CHECK) & R12A_CCK_CHECK_5GHZ))
		return;

	/*
	 * nbt_wifi: the basic rates of net80211's default rate sets (11a: 6, 12,
	 * 24 Mbit/s; 11g: 1, 2, 5.5, 11 Mbit/s), as rtwn_get_rates() returns them.
	 */
	if (IEEE80211_IS_CHAN_5GHZ(c))
		basicrates = (1 << RTWN_RIDX_OFDM6) | (1 << RTWN_RIDX_OFDM12) |
		    (1 << RTWN_RIDX_OFDM24);
	else
		basicrates = (1 << RTWN_RIDX_CCK1) | (1 << RTWN_RIDX_CCK2) |
		    (1 << RTWN_RIDX_CCK55) | (1 << RTWN_RIDX_CCK11);
	if (IEEE80211_IS_CHAN_2GHZ(c)) {
		rtwn_r12a_set_band_2ghz(sc, basicrates);
		swing = rs->tx_bbswing_2g;
	} else if (IEEE80211_IS_CHAN_5GHZ(c)) {
		rtwn_r12a_set_band_5ghz(sc, basicrates);
		swing = rs->tx_bbswing_5g;
	} else {
		KASSERT(0, ("wrong channel flags %08X\n", c->ic_flags));
		return;
	}

	/* XXX PATH_B is set by vendor driver. */
	for (i = 0; i < 2; i++) {
		uint16_t val = 0;

		switch ((swing >> i * 2) & 0x3) {
		case 0:
			val = 0x200;	/* 0 dB	*/
			break;
		case 1:
			val = 0x16a;	/* -3 dB */
			break;
		case 2:
			val = 0x101;	/* -6 dB */
			break;
		case 3:
			val = 0xb6;	/* -9 dB */
			break;
		}

		rtwn_bb_setbits(sc, R12A_TX_SCALE(i), R12A_TX_SCALE_SWING_M,
		    val << R12A_TX_SCALE_SWING_S);
	}
}

void
r12a_set_chan(struct rtwn_softc *sc, struct ieee80211_channel *c)
{
	uint32_t val;
	uint16_t chan;
	int i;

	r12a_set_band(sc, c);

	chan = rtwn_chan2centieee(c);
	if (36 <= chan && chan <= 48)
		val = 0x09280000;
	else if (50 <= chan && chan <= 64)
		val = 0x08a60000;
	else if (100 <= chan && chan <= 116)
		val = 0x08a40000;
	else if (118 <= chan)
		val = 0x08240000;
	else
		val = 0x12d40000;

	rtwn_bb_setbits(sc, R12A_FC_AREA, 0x1ffe0000, val);

	for (i = 0; i < sc->nrxchains; i++) {
		if (36 <= chan && chan <= 64)
			val = 0x10100;
		else if (100 <= chan && chan <= 140)
			val = 0x30100;
		else if (140 < chan)
			val = 0x50100;
		else
			val = 0x00000;

		rtwn_rf_setbits(sc, i, R92C_RF_CHNLBW, 0x70300, val);

		/* RTL8812AU-specific */
		rtwn_r12a_fix_spur(sc, c);

		KASSERT(chan <= 0xff, ("%s: chan %d\n", __func__, chan));
		rtwn_rf_setbits(sc, i, R92C_RF_CHNLBW, 0xff, chan);
	}

	if (IEEE80211_IS_CHAN_VHT80(c)) {	/* 80 MHz */
		uint8_t ext20 = 0, ext40 = 0;
		uint8_t txsc;
		/* calculate ext20/ext40 */
		if (c->ic_ieee > c->ic_vht_ch_freq1) {
			if (c->ic_ieee - c->ic_vht_ch_freq1 == 2) {
				ext20 = R12A_DATA_SEC_PRIM_UP_20;
				ext40 = R12A_DATA_SEC_PRIM_UP_40;
			} else {
				ext20 = R12A_DATA_SEC_PRIM_UPPER_20;
				ext40 = R12A_DATA_SEC_PRIM_UP_40;
			}
		} else {
			if (c->ic_vht_ch_freq1 - c->ic_ieee == 2) {
				ext20 = R12A_DATA_SEC_PRIM_DOWN_20;
				ext40 = R12A_DATA_SEC_PRIM_DOWN_40;
			} else {
				ext20 = R12A_DATA_SEC_PRIM_LOWER_20;
				ext40 = R12A_DATA_SEC_PRIM_DOWN_40;
			}
		}
		/* Form txsc from sec20/sec40 config */
		txsc = SM(R12A_DATA_SEC_TXSC_20M, ext20);
		txsc |= SM(R12A_DATA_SEC_TXSC_40M, ext40);

		rtwn_setbits_2(sc, R92C_WMAC_TRXPTCL_CTL, 0x180, 0x100);

		/* DATA_SEC, for ext20/ext40 */
		rtwn_write_1(sc, R12A_DATA_SEC, txsc);

		/* ADCCLK */
		rtwn_bb_setbits(sc, R12A_RFMOD, 0x003003c3, 0x00300202);

		/* ADC160 - Set bit 30 */
		rtwn_bb_setbits(sc, R12A_ADC_BUF_CLK, 0, 0x40000000);

		/* ADCCLK, ext20 */
		/* discard high 4 bits */
		val = rtwn_bb_read(sc, R12A_RFMOD);
		val = RW(val, R12A_RFMOD_EXT_CHAN, ext20);
		rtwn_bb_write(sc, R12A_RFMOD, val);

		/* CCA2ND, ext20 */
		val = rtwn_bb_read(sc, R12A_CCA_ON_SEC);
		val = RW(val, R12A_CCA_ON_SEC_EXT_CHAN, ext20);
		rtwn_bb_write(sc, R12A_CCA_ON_SEC, val);

		/* PEAK_TH */
		if (rtwn_read_1(sc, 0x837) & 0x04)
			val = 0x01400000;
		else if (sc->nrxchains == 2 && sc->ntxchains == 2)
			val = 0x01800000;
		else
			val = 0x01c00000;

		rtwn_bb_setbits(sc, R12A_L1_PEAK_TH, 0x03c00000, val);
		/* BWMASK */
		val = 0x0;

	} else if (IEEE80211_IS_CHAN_HT40(c) ||
	    IEEE80211_IS_CHAN_VHT40(c)) {	/* 40 MHz */
		uint8_t ext_chan;

		if (IEEE80211_IS_CHAN_HT40U(c))
			ext_chan = R12A_DATA_SEC_PRIM_DOWN_20;
		else
			ext_chan = R12A_DATA_SEC_PRIM_UP_20;

		rtwn_setbits_2(sc, R92C_WMAC_TRXPTCL_CTL, 0x100, 0x80);
		rtwn_write_1(sc, R12A_DATA_SEC, ext_chan);

		rtwn_bb_setbits(sc, R12A_RFMOD, 0x003003c3, 0x00300201);
		rtwn_bb_setbits(sc, R12A_ADC_BUF_CLK, 0x40000000, 0);

		/* discard high 4 bits */
		val = rtwn_bb_read(sc, R12A_RFMOD);
		val = RW(val, R12A_RFMOD_EXT_CHAN, ext_chan);
		rtwn_bb_write(sc, R12A_RFMOD, val);

		val = rtwn_bb_read(sc, R12A_CCA_ON_SEC);
		val = RW(val, R12A_CCA_ON_SEC_EXT_CHAN, ext_chan);
		rtwn_bb_write(sc, R12A_CCA_ON_SEC, val);

		if (rtwn_read_1(sc, 0x837) & 0x04)
			val = 0x01800000;
		else if (sc->nrxchains == 2 && sc->ntxchains == 2)
			val = 0x01c00000;
		else
			val = 0x02000000;

		rtwn_bb_setbits(sc, R12A_L1_PEAK_TH, 0x03c00000, val);

		if (IEEE80211_IS_CHAN_HT40U(c))
			rtwn_bb_setbits(sc, R92C_CCK0_SYSTEM, 0x10, 0);
		else
			rtwn_bb_setbits(sc, R92C_CCK0_SYSTEM, 0, 0x10);

		val = 0x400;
	} else {	/* 20 MHz */
		rtwn_setbits_2(sc, R92C_WMAC_TRXPTCL_CTL, 0x180, 0);
		rtwn_write_1(sc, R12A_DATA_SEC, R12A_DATA_SEC_NO_EXT);

		rtwn_bb_setbits(sc, R12A_RFMOD, 0x003003c3, 0x00300200);
		rtwn_bb_setbits(sc, R12A_ADC_BUF_CLK, 0x40000000, 0);

		if (sc->nrxchains == 2 && sc->ntxchains == 2)
			val = 0x01c00000;
		else
			val = 0x02000000;

		rtwn_bb_setbits(sc, R12A_L1_PEAK_TH, 0x03c00000, val);

		val = 0xc00;
	}

	/* RTL8812AU-specific */
	rtwn_r12a_fix_spur(sc, c);

	for (i = 0; i < sc->nrxchains; i++)
		rtwn_rf_setbits(sc, i, R92C_RF_CHNLBW, 0xc00, val);

	/* Set Tx power for this new channel. */
	r12a_set_txpower(sc, c);
}

static void
r21a_bypass_ext_lna_2ghz(struct rtwn_softc *sc)
{
	rtwn_bb_setbits(sc, R12A_RFE_INV(0), 0x00100000, 0);
	rtwn_bb_setbits(sc, R12A_RFE_INV(0), 0x00400000, 0);
	rtwn_bb_setbits(sc, R12A_RFE_PINMUX(0), 0, 0x07);
	rtwn_bb_setbits(sc, R12A_RFE_PINMUX(0), 0, 0x0700);
}

void
r21a_set_band_2ghz(struct rtwn_softc *sc, uint32_t basicrates)
{
	struct r12a_softc *rs = sc->sc_priv;

	/* Enable CCK / OFDM. */
	rtwn_bb_setbits(sc, R12A_OFDMCCK_EN,
	    0, R12A_OFDMCCK_EN_CCK | R12A_OFDMCCK_EN_OFDM);

	/* Turn off RF PA and LNA. */
	rtwn_bb_setbits(sc, R12A_RFE_PINMUX(0),
	    R12A_RFE_PINMUX_LNA_MASK, 0x7000);
	rtwn_bb_setbits(sc, R12A_RFE_PINMUX(0),
	    R12A_RFE_PINMUX_PA_A_MASK, 0x70);

	if (rs->ext_lna_2g) {
		/* Turn on 2.4 GHz external LNA. */
		rtwn_bb_setbits(sc, R12A_RFE_INV(0), 0, 0x00100000);
		rtwn_bb_setbits(sc, R12A_RFE_INV(0), 0x00400000, 0);
		rtwn_bb_setbits(sc, R12A_RFE_PINMUX(0), 0x05, 0x02);
		rtwn_bb_setbits(sc, R12A_RFE_PINMUX(0), 0x0500, 0x0200);
	} else {
		/* Bypass 2.4 GHz external LNA. */
		r21a_bypass_ext_lna_2ghz(sc);
	}

	/* Select AGC table. */
	rtwn_bb_setbits(sc, R12A_TX_SCALE(0), 0x0f00, 0);

	rtwn_bb_setbits(sc, R12A_TX_PATH, 0xf0, 0x10);
	rtwn_bb_setbits(sc, R12A_CCK_RX_PATH, 0x0f000000, 0x01000000);

	/* Write basic rates. */
	rtwn_set_basicrates(sc, basicrates);

	rtwn_write_1(sc, R12A_CCK_CHECK, 0);
}

void
r21a_set_band_5ghz(struct rtwn_softc *sc, uint32_t basicrates)
{
	struct r12a_softc *rs = sc->sc_priv;
	int ntries;

	rtwn_bb_setbits(sc, R12A_RFE_PINMUX(0),
	    R12A_RFE_PINMUX_LNA_MASK, 0x5000);
	rtwn_bb_setbits(sc, R12A_RFE_PINMUX(0),
	    R12A_RFE_PINMUX_PA_A_MASK, 0x40);

	if (rs->ext_lna_2g) {
		/* Bypass 2.4 GHz external LNA. */
		r21a_bypass_ext_lna_2ghz(sc);
	}

	rtwn_write_1(sc, R12A_CCK_CHECK, R12A_CCK_CHECK_5GHZ);

	for (ntries = 0; ntries < 100; ntries++) {
		if ((rtwn_read_2(sc, R12A_TXPKT_EMPTY) & 0x30) == 0x30)
			break;

		rtwn_delay(sc, 25);
	}
	if (ntries == 100) {
		device_printf(sc->sc_dev,
		    "%s: TXPKT_EMPTY check failed (%04X)\n",
		    __func__, rtwn_read_2(sc, R12A_TXPKT_EMPTY));
	}

	/* Enable OFDM. */
	rtwn_bb_setbits(sc, R12A_OFDMCCK_EN, R12A_OFDMCCK_EN_CCK,
	    R12A_OFDMCCK_EN_OFDM);

	/* Select AGC table. */
	rtwn_bb_setbits(sc, R12A_TX_SCALE(0), 0x0f00, 0x0100);

	rtwn_bb_setbits(sc, R12A_TX_PATH, 0xf0, 0);
	rtwn_bb_setbits(sc, R12A_CCK_RX_PATH, 0, 0x0f000000);

	/* Write basic rates. */
	rtwn_set_basicrates(sc, basicrates);
}

void
rtwn_set_multi(struct rtwn_softc *sc)
{
	uint32_t mfilt[2];

	RTWN_ASSERT_LOCKED(sc);

	/* nbt_wifi: every multicast address (mDNS, IPv6) */
	mfilt[0] = mfilt[1] = ~0;

	rtwn_write_4(sc, R92C_MAR + 0, mfilt[0]);
	rtwn_write_4(sc, R92C_MAR + 4, mfilt[1]);

	RTWN_DPRINTF(sc, RTWN_DEBUG_STATE, "%s: MC filter %08x:%08x\n",
	    __func__, mfilt[0], mfilt[1]);
}

static void
rtwn_rxfilter_update_mgt(struct rtwn_softc *sc)
{
	uint16_t filter;

	filter = 0x7f7f;
	if (sc->bcn_vaps == 0) {	/* STA and/or MONITOR mode vaps */
		filter &= ~(
		    R92C_RXFLTMAP_SUBTYPE(IEEE80211_FC0_SUBTYPE_ASSOC_REQ) |
		    R92C_RXFLTMAP_SUBTYPE(IEEE80211_FC0_SUBTYPE_REASSOC_REQ) |
		    R92C_RXFLTMAP_SUBTYPE(IEEE80211_FC0_SUBTYPE_PROBE_REQ));
	}
	if (sc->ap_vaps == sc->nvaps - sc->mon_vaps) {	/* AP vaps only */
		filter &= ~(
		    R92C_RXFLTMAP_SUBTYPE(IEEE80211_FC0_SUBTYPE_ASSOC_RESP) |
		    R92C_RXFLTMAP_SUBTYPE(IEEE80211_FC0_SUBTYPE_REASSOC_RESP));
	}
	rtwn_write_2(sc, R92C_RXFLTMAP0, filter);
}

void
rtwn_rxfilter_set(struct rtwn_softc *sc)
{
	if (!(sc->sc_flags & RTWN_RCR_LOCKED))
		rtwn_write_4(sc, R92C_RCR, sc->rcr);
}

void
rtwn_set_promisc(struct rtwn_softc *sc)
{
	struct rtwn_softc *ic = sc;	/* nbt_wifi: ic_promisc is in sc */
	uint32_t mask_all, mask_min;

	RTWN_ASSERT_LOCKED(sc);

	mask_all = R92C_RCR_ACF | R92C_RCR_ADF | R92C_RCR_AMF | R92C_RCR_AAP;
	mask_min = R92C_RCR_APM;

	if (sc->bcn_vaps == 0)
		mask_min |= R92C_RCR_CBSSID_BCN;
	if (sc->ap_vaps == 0)
		mask_min |= R92C_RCR_CBSSID_DATA;

	if (ic->sc_ic.ic_promisc == 0 && sc->mon_vaps == 0) {
		if (sc->bcn_vaps != 0)
			mask_all |= R92C_RCR_CBSSID_BCN;
		if (sc->ap_vaps != 0)	/* for Null data frames */
			mask_all |= R92C_RCR_CBSSID_DATA;

		sc->rcr &= ~mask_all;
		sc->rcr |= mask_min;
	} else {
		sc->rcr &= ~mask_min;
		sc->rcr |= mask_all;
	}

	/*
	 * Add FCS, to work around occasional 4 byte truncation.
	 * See the previous comment above R92C_RCR_APPFCS.
	 */
	sc->rcr |= R92C_RCR_APPFCS;

	rtwn_rxfilter_set(sc);
}

void
rtwn_rxfilter_update(struct rtwn_softc *sc)
{

	RTWN_ASSERT_LOCKED(sc);

	/* Filter for management frames. */
	rtwn_rxfilter_update_mgt(sc);

	/* Update Rx filter. */
	rtwn_set_promisc(sc);
}

void
rtwn_rxfilter_init(struct rtwn_softc *sc)
{

	RTWN_ASSERT_LOCKED(sc);

	/* Setup multicast filter. */
	rtwn_set_multi(sc);

	/* Reject all control frames. */
	rtwn_write_2(sc, R92C_RXFLTMAP1, 0x0000);

	/* Reject all data frames. */
	rtwn_write_2(sc, R92C_RXFLTMAP2, 0x0000);

	/* Append generic Rx filter bits. */
	sc->rcr |= R92C_RCR_AM | R92C_RCR_AB | R92C_RCR_APM |
	    R92C_RCR_HTC_LOC_CTRL | R92C_RCR_APP_PHYSTS |
	    R92C_RCR_APP_ICV | R92C_RCR_APP_MIC;

	/*
	 * Add FCS, to work around occasional 4 byte truncation
	 * with some frames.  This is more problematic on RTL8812/
	 * RTL8821 because they're also doing L3/L4 checksum offload
	 * and hardware encryption, so both are tagged as "passed"
	 * before the frame is truncated.
	 */
	sc->rcr |= R92C_RCR_APPFCS;

	/* Update dynamic Rx filter parts. */
	rtwn_rxfilter_update(sc);
}

/*
 * Enable/disable beacon generation in AP/IBSS/mesh modes.
 */
void
r92c_beacon_enable(struct rtwn_softc *sc, int id, int enable)
{

	if (enable) {
		rtwn_setbits_1(sc, R92C_BCN_CTRL(id),
		    0, R92C_BCN_CTRL_EN_BCN);
	} else {
		rtwn_setbits_1(sc, R92C_BCN_CTRL(id),
		    R92C_BCN_CTRL_EN_BCN, 0);
	}
}

void
r12a_beacon_init(struct rtwn_softc *sc, void *buf, int id)
{
	struct r12a_tx_desc *txd = (struct r12a_tx_desc *)buf;

	txd->flags0 = R12A_FLAGS0_LSG | R12A_FLAGS0_FSG | R12A_FLAGS0_BMCAST;

	/*
	 * NB: there is no need to setup HWSEQ_EN bit;
	 * QSEL_BEACON already implies it.
	 */
	txd->txdw1 = htole32(SM(R12A_TXDW1_QSEL, R12A_TXDW1_QSEL_BEACON));
	txd->txdw1 |= htole32(SM(R12A_TXDW1_MACID, RTWN_MACID_BC));

	txd->txdw3 = htole32(R12A_TXDW3_DRVRATE);
	txd->txdw3 |= htole32(SM(R12A_TXDW3_SEQ_SEL, id));

	txd->txdw4 = htole32(SM(R12A_TXDW4_DATARATE, RTWN_RIDX_CCK1));

	txd->txdw6 = htole32(SM(R21A_TXDW6_MBSSID, id));
}

void
r21a_beacon_init(struct rtwn_softc *sc, void *buf, int id)
{
	struct r12a_tx_desc *txd = (struct r12a_tx_desc *)buf;

	r12a_beacon_init(sc, buf, id);

	/* XXX sequence number for beacon 1 is not stable. */
	txd->txdw3 &= ~htole32(R12A_TXDW3_SEQ_SEL_M);
	txd->txdw3 |= htole32(SM(R12A_TXDW3_SEQ_SEL, id * 2));
}

void
r21a_beacon_select(struct rtwn_softc *sc, int id)
{
	switch (id) {
	case 0:
		/* Switch to port 0 beacon. */
		rtwn_setbits_1_shift(sc, R21A_DWBCN1_CTRL,
		    R21A_DWBCN1_CTRL_SEL_BCN1, 0, 2);
		break;
	case 1:
		/* Switch to port 1 beacon. */
		rtwn_setbits_1_shift(sc, R21A_DWBCN1_CTRL,
		    0, R21A_DWBCN1_CTRL_SEL_BCN1, 2);
		break;
	default:
		KASSERT(0, ("wrong port id %d\n", id));
		break;
	}
}

void
r12a_beacon_set_rate(void *buf, int is5ghz)
{
	struct r12a_tx_desc *txd = (struct r12a_tx_desc *)buf;

	txd->txdw4 &= ~htole32(R12A_TXDW4_DATARATE_M);
	if (is5ghz) {
		txd->txdw4 = htole32(SM(R12A_TXDW4_DATARATE,
		    RTWN_RIDX_OFDM6));
	} else
		txd->txdw4 = htole32(SM(R12A_TXDW4_DATARATE, RTWN_RIDX_CCK1));
}

static void
rtwn_reset_beacon_valid(struct rtwn_softc *sc, int id)
{

	KASSERT (id == 0 || id == 1, ("wrong port id %d\n", id));

	/* XXX cannot be cleared on RTL8188CE */
	rtwn_setbits_1_shift(sc, sc->bcn_status_reg[id],
	    R92C_TDECTRL_BCN_VALID, 0, 2);

	RTWN_DPRINTF(sc, RTWN_DEBUG_BEACON,
	    "%s: 'beacon valid' bit for vap %d was unset\n",
	    __func__, id);
}

static int
rtwn_check_beacon_valid(struct rtwn_softc *sc, int id)
{
	uint16_t reg;
	int ntries;

	if (id == RTWN_VAP_ID_INVALID)
		return (0);

	reg = sc->bcn_status_reg[id];
	for (ntries = 0; ntries < 10; ntries++) {
		if (rtwn_read_4(sc, reg) & R92C_TDECTRL_BCN_VALID) {
			RTWN_DPRINTF(sc, RTWN_DEBUG_BEACON,
			    "%s: beacon for vap %d was recognized\n",
			    __func__, id);
			break;
		}
		rtwn_delay(sc, sc->bcn_check_interval);
	}
	if (ntries == 10)
		return (ETIMEDOUT);

	return (0);
}

void
rtwn_switch_bcnq(struct rtwn_softc *sc, int id)
{

	if (sc->cur_bcnq_id != id) {
		/* Wait until any previous transmit completes. */
		(void) rtwn_check_beacon_valid(sc, sc->cur_bcnq_id);

		/* Change current port. */
		r21a_beacon_select(sc, id);
		sc->cur_bcnq_id = id;
	}

	/* Reset 'beacon valid' bit. */
	rtwn_reset_beacon_valid(sc, id);
}

void
rtwn_init_cam(struct rtwn_softc *sc)
{
	/* Invalidate all CAM entries. */
	rtwn_write_4(sc, R92C_CAMCMD,
	    R92C_CAMCMD_POLLING | R92C_CAMCMD_CLR);
}

void
rtwn_init_seccfg(struct rtwn_softc *sc)
{
	uint16_t seccfg;

	/* Select decryption / encryption flags. */
	seccfg = 0;
	switch (sc->sc_hwcrypto) {
	case RTWN_CRYPTO_SW:
		break;	/* nothing to do */
	case RTWN_CRYPTO_PAIR:
		/* NB: TXUCKEY_DEF / RXUCKEY_DEF are required for RTL8192C */
		/* nbt_wifi: R92C_SECCFG_RXDEC_ENA with the key (rtwn_seccfg_pair()) */
		seccfg = R92C_SECCFG_TXUCKEY_DEF | R92C_SECCFG_RXUCKEY_DEF |
		    R92C_SECCFG_TXENC_ENA |
		    R92C_SECCFG_MC_SRCH_DIS;
		break;
	case RTWN_CRYPTO_FULL:
		seccfg = R92C_SECCFG_TXUCKEY_DEF | R92C_SECCFG_RXUCKEY_DEF |
		    R92C_SECCFG_TXENC_ENA | R92C_SECCFG_RXDEC_ENA |
		    R92C_SECCFG_TXBCKEY_DEF | R92C_SECCFG_RXBCKEY_DEF;
		break;
	default:
		KASSERT(0, ("%s: case %d was not handled\n", __func__,
		    sc->sc_hwcrypto));
		break;
	}

	RTWN_DPRINTF(sc, RTWN_DEBUG_KEY, "%s: seccfg %04X, hwcrypto %d\n",
	    __func__, seccfg, sc->sc_hwcrypto);

	rtwn_write_2(sc, R92C_SECCFG, seccfg);
}

int
r12au_align_rx(int totlen, int len)
{
	if (totlen < len)
		return (roundup2(totlen, 8));

	return (totlen);
}

/* ---- the glue (new): rtwn_attach() / r21au_attach(), rtwn_init(), rtwn_run(), rtwn_stop() for one hostap vap ---- */

static void
r12a_set_media_status(struct rtwn_softc *sc, int macid)
{
	struct r12a_fw_cmd_msrrpt status;
	int error;

	if (macid & 0x8000)	/* RTWN_MACID_VALID */
		status.msrb0 = R12A_MSRRPT_B0_ASSOC;
	else
		status.msrb0 = R12A_MSRRPT_B0_DISASSOC;

	status.macid = (macid & ~0x8000);
	status.macid_end = 0;

	error = r88e_fw_cmd(sc, R12A_CMD_MSR_RPT, &status, sizeof(status));
	if (error != 0)
		device_printf(sc->sc_dev, "cannot change media status!\n");
}

void
rtwn_r21au_media_status(struct rtwn_softc *sc, int macid, int connected)
{
	r12a_set_media_status(sc, macid | (connected ? 0x8000 : 0));
}

/* r21au_attach(), r21a_attach_private(), rtwn_usb_attach_methods() and the part of rtwn_attach() before net80211:
 * the chip id, the ROM (efuse) */
int
rtwn_r21au_attach(struct rtwn_softc *sc)
{
	struct r12a_softc *rs;
	uint32_t reg;
	int error;

	rs = calloc(1, sizeof(*rs));
	if (rs == NULL)
		return (ENOMEM);
	rs->rs_flags			= R12A_RXCKSUM_EN | R12A_RXCKSUM6_EN;
	rs->rs_fix_spur			= r21a_fix_spur_nop;
	rs->rs_set_band_2ghz		= r21a_set_band_2ghz;
	rs->rs_set_band_5ghz		= r21a_set_band_5ghz;
	rs->rs_init_burstlen		= r12au_init_burstlen_usb2;
	rs->rs_init_ampdu_fwhw		= r21a_init_ampdu_fwhw;
	rs->rs_crystalcap_write		= r21a_crystalcap_write;
	rs->rs_iq_calib_fw_supported	= r21a_iq_calib_fw_supported;
	rs->rs_iq_calib_sw		= r21a_iq_calib_sw;
	rs->ampdu_max_time		= 0x5e;
	rs->ampdu_max_size		= 0xffff; /* 64k */
	rs->ac_usb_dma_size		= 0x01;
	rs->ac_usb_dma_time		= 0x10;
	sc->sc_priv			= rs;

	sc->tx_agg_desc_num		= 6;
	sc->sc_flags			= RTWN_FLAG_EXT_HDR;
	sc->mac_prog			= &rtl8821au_mac[0];
	sc->mac_size			= nitems(rtl8821au_mac);
	sc->bb_prog			= &rtl8821au_bb[0];
	sc->bb_size			= nitems(rtl8821au_bb);
	sc->agc_prog			= &rtl8821au_agc[0];
	sc->agc_size			= nitems(rtl8821au_agc);
	sc->rf_prog			= &rtl8821au_rf[0];
	sc->fwname			= "rtwn-rtl8821aufw";
	sc->fwsig			= 0x210;
	sc->fw_start_addr		= R92C_FW_START_ADDR;
	sc->page_count			= R21A_TX_PAGE_COUNT;
	sc->pktbuf_count		= R12A_TXPKTBUF_COUNT;
	sc->ackto			= 0x80;
	sc->npubqpages			= R12A_PUBQ_NPAGES;
	sc->page_size			= R21A_TX_PAGE_SIZE;
	sc->txdesc_len			= sizeof(struct r12au_tx_desc);
	sc->efuse_maxlen		= R12A_EFUSE_MAX_LEN;
	sc->efuse_maplen		= R12A_EFUSE_MAP_LEN;
	sc->rx_dma_size			= R12A_RX_DMA_BUFFER_SIZE;
	sc->fwsize_limit		= R12A_MAX_FW_SIZE;
	sc->bcn_status_reg[0]		= R92C_TDECTRL;
	sc->bcn_status_reg[1]		= R21A_DWBCN1_CTRL;
	sc->rcr				= R12A_RCR_DIS_CHK_14 |
					  R12A_RCR_VHT_ACK |
					  R12A_RCR_TCP_OFFLD_EN;
	sc->ntxchains			= 1;
	sc->nrxchains			= 1;
	sc->bcn_check_interval		= 100;
	sc->sc_hwcrypto			= RTWN_CRYPTO_SW;	/* WPA2 in nbt_wifi */
	sc->cur_bcnq_id			= RTWN_VAP_ID_INVALID;
	/* one hostap vap (rtwn_vap_create: ap_vaps, bcn_vaps) */
	sc->nvaps = sc->ap_vaps = sc->bcn_vaps = 1;
	sc->mon_vaps = 0;

	/* rtwn_read_chipid() */
	reg = rtwn_read_4(sc, R92C_SYS_CFG);
	if (sc->gone)
		return (ENXIO);
	if (reg & R92C_SYS_CFG_TRP_VAUX_EN) {	/* test chip */
		device_printf(sc->sc_dev, "test chip (SYS_CFG %08x): not supported\n", reg);
		return (EOPNOTSUPP);
	}
	error = rtwn_read_rom(sc);
	if (error != 0)
		return (error);
	/* rtwn_usb_setup_endpoints(): pages for each queue */
	rtwn_usb_setup_queues(sc);
	return (0);
}

/* rtwn_init(): power on, firmware, MAC, DMA, Rx filter, EDCA, aggregation, beacon registers, BB / RF, the channel, CAM,
 * security (software crypto: off), antenna, sequence numbers, MRR, post init; then the IQ calibration rtwn_calib_to()
 * runs 2 s after rtwn_run() */
int
rtwn_r21au_init(struct rtwn_softc *sc, struct ieee80211_channel *c)
{
	int error;

	sc->sc_flags |= RTWN_STARTED;
	sc->sc_ic.ic_curchan = c;

	/* Power on adapter. */
	error = r21a_power_on(sc);
	if (error != 0) {
		device_printf(sc->sc_dev, "power on failed (%d)\n", error);
		return (error);
	}

	/* Load 8051 microcode. */
	error = rtwn_load_firmware(sc);
	if (error == 0)
		sc->sc_flags |= RTWN_FW_LOADED;
	else
		return (error);	/* nbt_wifi: no AP without it */

	/* Init firmware commands ring. */
	sc->fwcur = 0;

	/* Initialize MAC block. */
	error = rtwn_mac_init(sc);
	if (error != 0) {
		device_printf(sc->sc_dev,
		    "%s: error while initializing MAC block\n", __func__);
		return (error);
	}

	/* Initialize DMA. */
	error = rtwn_dma_init(sc);
	if (error != 0)
		return (error);

	/* Drop incorrect TX (USB). */
	rtwn_usb_drop_incorrect_tx(sc);

	/* Set info size in Rx descriptors (in 64-bit words). */
	rtwn_write_1(sc, R92C_RX_DRVINFO_SZ, R92C_RX_DRVINFO_SZ_DEF);

	/* Init interrupts. */
	r12a_init_intr(sc);

	/* Set initial network type; MAC address of port 0. */
	rtwn_set_mode(sc, R92C_MSR_NOLINK, 0);
	rtwn_set_mode(sc, R92C_MSR_NOLINK, 1);
	error = rtwn_set_macaddr(sc, sc->sc_ic.ic_macaddr, 0);
	if (error != 0)
		return (error);

	/* Initialize Rx filter. */
	rtwn_rxfilter_init(sc);

	/* Set short/long retry limits. */
	rtwn_write_2(sc, R92C_RL,
	    SM(R92C_RL_SRL, 0x30) | SM(R92C_RL_LRL, 0x30));

	/* Initialize EDCA parameters. */
	r12a_init_edca(sc);

	rtwn_setbits_1(sc, R92C_FWHW_TXQ_CTRL, 0,
	    R92C_FWHW_TXQ_CTRL_AMPDU_RTY_NEW);
	/* Set ACK timeout. */
	rtwn_write_1(sc, R92C_ACKTO, sc->ackto);

	/* Setup aggregation. */
	r21au_init_tx_agg(sc);
	r12au_init_rx_agg(sc);

	/* Initialize beacon parameters. */
	rtwn_init_beacon_reg(sc);

	/* Init A-MPDU parameters. */
	r12au_init_ampdu(sc);

	/* Init MACTXEN / MACRXEN after setting RxFF boundary. */
	rtwn_setbits_1(sc, R92C_CR, 0, R92C_CR_MACTXEN | R92C_CR_MACRXEN);

	/* Initialize BB/RF blocks. */
	r12a_init_bb(sc);
	r12a_init_rf(sc);

	/* Initialize wireless band. */
	r12a_set_chan(sc, c);

	/* Clear per-station keys table. */
	rtwn_init_cam(sc);

	/* Enable decryption / encryption. */
	rtwn_init_seccfg(sc);

	/* Initialize antenna selection. */
	r12a_init_antsel(sc);

	/* Enable hardware sequence numbering. */
	rtwn_write_1(sc, R92C_HWSEQ_CTRL, R92C_TX_QUEUE_ALL);

	/* Disable BAR. */
	rtwn_write_4(sc, R92C_BAR_MODE_CTRL, 0x0201ffff);

	/* NAV limit. */
	rtwn_write_1(sc, R92C_NAV_UPPER, 0);

	/* Initialize GPIO setting. */
	rtwn_setbits_1(sc, R92C_GPIO_MUXCFG, R92C_GPIO_MUXCFG_ENBT, 0);

	/* Initialize MRR. */
	rtwn_mrr_init(sc);

	/* Device-specific post initialization. */
	r12au_post_init(sc);

	sc->sc_flags |= RTWN_RUNNING;
	return (sc->gone ? ENXIO : 0);
}

/* rtwn_run() for IEEE80211_M_HOSTAP and the parts of rtwn_newstate() / rtwn_tsf_sync_enable() it takes: AP mode, the
 * BSSID, the beacon interval, data frames in, the media status of our own node (macid 0), beaconing on (the beacon
 * itself: rtwn_r21au_beacon), the basic rates; then the IQ calibration */
int
rtwn_r21au_run_ap(struct rtwn_softc *sc, const uint8_t bssid[6], uint16_t intval)
{
	struct ieee80211_channel *c = sc->sc_ic.ic_curchan;
	uint32_t basicrates;

	/* Set media status to 'Associated'. */
	rtwn_set_mode(sc, R92C_MSR_AP, 0);

	/* Set AssocID. */
	rtwn_write_2(sc, R92C_BCN_PSR_RPT, 0xc000 | 0);

	/* Set BSSID. */
	rtwn_set_bssid(sc, bssid, 0);

	/* Set beacon interval. */
	rtwn_write_2(sc, R92C_BCN_INTERVAL(0), intval);

	/* Enable Rx of BAR control frames. */
	rtwn_write_2(sc, R92C_RXFLTMAP1,
	    1 << (IEEE80211_FC0_SUBTYPE_BAR >>
	    IEEE80211_FC0_SUBTYPE_SHIFT));

	/* Enable Rx of data frames. */
	rtwn_write_2(sc, R92C_RXFLTMAP2, 0xffff);

	/* Flush all AC queues. */
	rtwn_write_1(sc, R92C_TXPAUSE, 0);

	/* rtwn_newassoc() for the bss node: macid 0 */
	r12a_set_media_status(sc, 0 | 0x8000);

	/* rtwn_tsf_sync_enable(): reset TSF, enable beaconing */
	rtwn_write_1(sc, R92C_DUAL_TSF_RST, R92C_DUAL_TSF_RESET(0));
	r92c_beacon_enable(sc, 0, 1);

	/* Set ACK preamble type. */
	rtwn_set_ack_preamble(sc);

	/* Set basic rates mask (rtwn_calc_basicrates: 11a, 5 GHz; 11g otherwise). */
	if (IEEE80211_IS_CHAN_5GHZ(c))
		basicrates = ((1 << RTWN_RIDX_OFDM6) | (1 << RTWN_RIDX_OFDM12) |
		    (1 << RTWN_RIDX_OFDM24)) & R92C_RRSR_RATE_MASK_5GHZ;
	else
		basicrates = ((1 << RTWN_RIDX_CCK1) | (1 << RTWN_RIDX_CCK2) |
		    (1 << RTWN_RIDX_CCK55) | (1 << RTWN_RIDX_CCK11)) &
		    R92C_RRSR_RATE_MASK_2GHZ;
	rtwn_set_basicrates(sc, basicrates);
	rtwn_set_rts_rate(sc, basicrates);

	/* rtwn_calib_to() -> rtwn_temp_calib() -> rtwn_iq_calib() (the firmware's IQK, version 0x16) */
	r12a_iq_calib(sc);

	return (sc->gone ? ENXIO : 0);
}

void
rtwn_r21au_beacon_enable(struct rtwn_softc *sc, int on)
{
	r92c_beacon_enable(sc, 0, on);
}

/* rtwn_setup_beacon() / rtwn_tx_beacon_check() with nbt_wifi's frame: the descriptor of r21a_beacon_init() and
 * r12a_beacon_set_rate(), sent on the beacon queue (rtwn_r21au_send_beacon: the first bulk-out pipe, as
 * rtwn_usb_tx_start() takes for management frames); then the chip repeats it every beacon interval */
int rtwn_r21au_send(struct rtwn_softc *sc, int pipe, const uint8_t *buf, int len);	/* wifi_usb.c */

int
rtwn_r21au_beacon(struct rtwn_softc *sc, const uint8_t *frame, int len, int is5ghz)
{
	uint8_t buf[RTWN_TX_DESC_SIZE + 512];
	struct r12a_tx_desc *txd = (struct r12a_tx_desc *)buf;
	struct rtwn_tx_desc_common *common = (struct rtwn_tx_desc_common *)buf;
	int ntries, error = 0;

	if (len > 512 - 4)
		return (EINVAL);
	memset(buf, 0, sc->txdesc_len);
	r21a_beacon_init(sc, buf, 0);
	r12a_beacon_set_rate(buf, is5ghz);
	common->pktlen = htole16(len);
	common->offset = sc->txdesc_len;
	common->flags0 |= RTWN_FLAGS0_OWN;	/* r92cu_set_tx_desc_own() */
	common->txdw7.usb_checksum = 0;		/* r92cu_tx_checksum() */
	{
		uint16_t sum = 0;
		int i;
		for (i = 0; i < 32 / 2; i++)
			sum ^= le16dec(buf + 2 * i);
		common->txdw7.usb_checksum = htole16(sum);
	}
	(void)txd;
	memcpy(buf + sc->txdesc_len, frame, len);

	rtwn_switch_bcnq(sc, 0);
	for (ntries = 0; ntries < 5; ntries++) {
		rtwn_reset_beacon_valid(sc, 0);
		error = rtwn_r21au_send(sc, 0, buf, sc->txdesc_len + len);
		if (error != 0)
			continue;
		error = rtwn_check_beacon_valid(sc, 0);
		if (error == 0)
			break;
	}
	if (ntries == 5) {
		device_printf(sc->sc_dev,
		    "%s: cannot push beacon into chip, error %d!\n",
		    __func__, error);
		return (error);
	}
	return (0);
}

/* r12a_fill_tx_desc() (data, tid 0, no A-MPDU, a driver rate) / r12a_fill_tx_desc_raw() (management): one frame of
 * len bytes after the descriptor; r12a_tx_raid() for 11a / 11n 1x1 (5 GHz) or 11g / 11bgn 1x1 (2.4 GHz), the
 * descriptor's pktlen, offset, OWN and USB checksum as rtwn_usb_tx_start() */
void
rtwn_r21au_tx_desc(struct rtwn_softc *sc, uint8_t *buf, int len, int mgmt, int mcast, uint8_t ridx, int short_gi)
{
	struct r12a_tx_desc *txd = (struct r12a_tx_desc *)buf;
	struct rtwn_tx_desc_common *common = (struct rtwn_tx_desc_common *)buf;
	const int is5 = IEEE80211_IS_CHAN_5GHZ(sc->sc_ic.ic_curchan);
	uint8_t raid, qsel;
	int macid;

	memset(buf, 0, sc->txdesc_len);
	txd->flags0 |= R12A_FLAGS0_LSG | R12A_FLAGS0_FSG;
	if (mcast) {
		txd->flags0 |= R12A_FLAGS0_BMCAST;
		macid = RTWN_MACID_BC;
		qsel = R12A_TXDW1_QSEL_MGNT;
	} else {
		txd->txdw4 = htole32(R12A_TXDW4_RETRY_LMT_ENA);
		txd->txdw4 |= htole32(SM(R12A_TXDW4_RETRY_LMT, mgmt ? 7 : 12));
		if (mgmt) {
			/* r12a_fill_tx_desc_raw(): management frames with the broadcast macid (also to stations not
			 * associated yet: probe responses, authentication) */
			macid = RTWN_MACID_BC;
			qsel = R12A_TXDW1_QSEL_MGNT;
		} else {
			macid = 2;	/* rtwn_newassoc(): the first station (0: the bss node, 1: RTWN_MACID_BC) */
			qsel = R12A_TXDW1_QSEL_BE;	/* tid 0 */
			txd->txdw2 |= htole32(R12A_TXDW2_AGGBK);
			if (RTWN_RATE_IS_HT(ridx) && short_gi)
				txd->txdw5 |= htole32(R12A_TXDW5_DATA_SHORT);
		}
	}
	txd->txdw1 |= htole32(SM(R12A_TXDW1_QSEL, qsel));
	txd->txdw1 |= htole32(SM(R12A_TXDW1_MACID, macid));
	txd->txdw4 |= htole32(SM(R12A_TXDW4_DATARATE, ridx));
	/* Data rate fallback limit (max). */
	txd->txdw4 |= htole32(SM(R12A_TXDW4_DATARATE_FB_LMT, 0x1f));
	txd->txdw6 |= htole32(SM(R21A_TXDW6_MBSSID, 0));
	if (mcast || !RTWN_RATE_IS_HT(ridx))
		raid = is5 ? R12A_RAID_11G : R12A_RAID_11BG;
	else
		raid = is5 ? R12A_RAID_11GN_1 : R12A_RAID_11BGN_1;
	txd->txdw1 |= htole32(SM(R12A_TXDW1_RAID, raid));
	txd->txdw3 |= htole32(R12A_TXDW3_DRVRATE);
	/* HW sequence numbering for every frame. FreeBSD numbers QoS frames in software (one counter per TID); nbt_wifi
	 * sends QoS data on TID 0 only, so the chip's one counter still gives that TID increasing numbers (with gaps
	 * where management frames took one), which is all a receiver's duplicate check needs. */
	txd->txdw8 |= htole32(R12A_TXDW8_HWSEQ_EN);
	txd->txdw3 |= htole32(SM(R12A_TXDW3_SEQ_SEL, 0));

	common->pktlen = htole16(len);
	common->offset = sc->txdesc_len;
	common->flags0 |= RTWN_FLAGS0_OWN;
	common->txdw7.usb_checksum = 0;
	{
		uint16_t sum = 0;
		int i;
		for (i = 0; i < 32 / 2; i++)
			sum ^= le16dec(buf + 2 * i);
		common->txdw7.usb_checksum = htole16(sum);
	}
}

/* rtwn_rxeof() / rtwn_rx_common() for one frame of an Rx transfer: the Rx descriptor (24 bytes), the PHY status
 * (infosz), the shift, the frame with its FCS (APPFCS); a C2H report (r12au_classify_intr) is skipped. Returns the
 * frame without its FCS, or 0 (end, bad or a report); *used: bytes to the next descriptor (r12au_align_rx) */
const uint8_t *
rtwn_r21au_rx_next(struct rtwn_softc *sc, const uint8_t *buf, int len, int *used, int *flen, int *rssi, int *c2h)
{
	const struct r92c_rx_stat *stat = (const struct r92c_rx_stat *)buf;
	uint32_t rxdw0, rxdw2;
	int totlen, pktlen, infosz, shift;

	*used = len;
	*flen = 0;
	*rssi = 0;
	*c2h = 0;
	if (len < (int)sizeof(*stat))
		return (NULL);
	rxdw0 = le32toh(stat->rxdw0);
	rxdw2 = le32toh(stat->rxdw2);
	pktlen = MS(rxdw0, RTWN_RXDW0_PKTLEN);
	if (pktlen == 0)
		return (NULL);
	infosz = MS(rxdw0, RTWN_RXDW0_INFOSZ) * 8;
	shift = MS(rxdw0, RTWN_RXDW0_SHIFT);
	totlen = sizeof(*stat) + infosz + pktlen;
	if (totlen > len)
		return (NULL);	/* fragmented over two transfers: dropped */
	*used = r12au_align_rx(totlen, len);
	if (rxdw2 & R12A_RXDW2_RPT_C2H) {
		*c2h = 1;
		return (NULL);
	}
	if (rxdw0 & RTWN_RXDW0_CRCERR)
		return (NULL);
	/* nbt_wifi: with a key in the chip these come too (R92C_RCR_AICV): the caller tries and counts them */
	if ((rxdw0 & RTWN_RXDW0_ICVERR) && sc->sc_hwcrypto == RTWN_CRYPTO_SW)
		return (NULL);
	if (infosz != 0 && (rxdw0 & RTWN_RXDW0_PHYST)) {
		/* r88e_get_rssi_ofdm(): sig_qual, the PHY status' fifth byte */
		const uint8_t *physt = buf + sizeof(*stat);
		*rssi = ((physt[4] >> 1) & 0x7f) - 110;
	}
	pktlen -= shift;
	if (sc->rcr & R92C_RCR_APPFCS)
		pktlen -= 4;	/* IEEE80211_CRC_LEN */
	if (pktlen < 10)
		return (NULL);
	*flen = pktlen;
	return (buf + sizeof(*stat) + infosz + shift);
}

/* rtwn_stop(): power off (r21a_power_off resets the firmware and the MCU) */
void
rtwn_r21au_stop(struct rtwn_softc *sc)
{
	if (!(sc->sc_flags & RTWN_STARTED))
		return;
	sc->sc_flags &= ~(RTWN_STARTED | RTWN_RUNNING | RTWN_FW_LOADED);
	sc->fwver = 0;
	sc->cur_bcnq_id = RTWN_VAP_ID_INVALID;
	if (!sc->gone && sc->hwkey != RTWN_HWKEY_NONE) {
		/* nothing more goes out (as r21a_power_off() does it), so the key can go without waiting */
		if (rtwn_write_1(sc, R92C_TXPAUSE, R92C_TX_QUEUE_ALL) == 0)
			rtwn_r21au_key_del(sc, 1);
	}
	if (!sc->gone)
		r21a_power_off(sc);
}

/* ---- the station's key in the chip ---- */

/* The station's place in the key memory (CAM). FreeBSD's RTWN_CRYPTO_PAIR starts at 0 on this chip, Linux's rtw88 at 4
 * (0 to 3 are for its group keys). 0 it is, with FreeBSD's flags for it: should the chip take the "default key" of the
 * frame's key id (0) instead of the one with the station's address, it is the same entry. */
#define RTWN_KEY_ENTRY	0

/* rtwn_cam_write() */
static int
rtwn_cam_write(struct rtwn_softc *sc, uint32_t addr, uint32_t data)
{
	int error;

	error = rtwn_write_4(sc, R92C_CAMWRITE, data);
	if (error != 0)
		return (error);
	error = rtwn_write_4(sc, R92C_CAMCMD,
	    R92C_CAMCMD_POLLING | R92C_CAMCMD_WRITE |
	    SM(R92C_CAMCMD_ADDR, addr));

	return (error);
}

/* The chip decrypts what it receives (rx) or leaves it as it came; it encrypts what is marked for it either way, so
 * that nothing marked goes out in the clear. With rx also the frames whose MIC the chip finds wrong come up: neither
 * FreeBSD nor Linux asks for them, but without them nobody would see that the chip's decryption does not work. */
static int
rtwn_seccfg_pair(struct rtwn_softc *sc, int rx)
{
	int error;

	if (rx) {
		sc->hwkey_rx = 1;
		error = rtwn_write_4(sc, R92C_RCR, sc->rcr | R92C_RCR_AICV);
		if (error != 0)
			return (error);
	}
	error = rtwn_write_2(sc, R92C_SECCFG,
	    R92C_SECCFG_TXUCKEY_DEF | R92C_SECCFG_RXUCKEY_DEF |
	    R92C_SECCFG_TXENC_ENA | (rx ? R92C_SECCFG_RXDEC_ENA : 0) |
	    R92C_SECCFG_MC_SRCH_DIS);
	if (error != 0 || rx)
		return (error);
	error = rtwn_write_4(sc, R92C_RCR, sc->rcr);
	if (error == 0)
		sc->hwkey_rx = 0;
	return (error);
}

/* Linux's __rtw_mac_flush_prio_queue(), one look: 1 while pages of the best-effort data's queue are in use, 0 when all
 * are free, -1 on an error. The queue by r92cu_set_qmap(): low with three pipes or more, normal with two, else high. */
static int
rtwn_be_waiting(struct rtwn_softc *sc)
{
	const uint16_t rsvd = sc->ntx >= 3 ? R92C_RQPN + 1 :
	    sc->ntx == 2 ? R92C_RQPN_NPQ : R92C_RQPN;
	const uint16_t avail = sc->ntx >= 3 ? R92C_FIFOPAGE + 1 :
	    sc->ntx == 2 ? R92C_RQPN_NPQ + 1 : R92C_FIFOPAGE;
	uint8_t r, a;

	if (rtwn_usb_read_region_1(sc, rsvd, &r, 1) != 0 ||
	    rtwn_usb_read_region_1(sc, avail, &a, 1) != 0)
		return (-1);
	return (r != a);
}

/* rtwn_key_del_cb(), but not before the frames sent for the key are out: FreeBSD does not wait, Linux waits up to
 * 100 ms and then goes on. A frame marked for encryption must not find the key gone. */
int
rtwn_r21au_key_del(struct rtwn_softc *sc, int now)
{
	const long long t = rtwn_now_ms();
	int i, error;

	if (sc->hwkey == RTWN_HWKEY_NONE)
		return (0);
	if (sc->hwkey == RTWN_HWKEY_READY) {
		sc->hwkey = RTWN_HWKEY_LEAVING;
		sc->hwkey_out_ms = t;
	}
	if (sc->hwkey_rx) {
		error = rtwn_seccfg_pair(sc, 0);
		if (error != 0)
			return (error);
	}
	if (!now && sc->hwkey_tx_ms != 0) {
		if (t - sc->hwkey_tx_ms < RTWN_KEY_REST_MS)
			return (EBUSY);
		if (t - sc->hwkey_out_ms < RTWN_KEY_DRAIN_MS) {
			i = rtwn_be_waiting(sc);
			if (i != 0)
				return (i < 0 ? EIO : EBUSY);
		}
	}
	/* CTL0 first: without its valid bit the entry is not used */
	error = rtwn_cam_write(sc, R92C_CAM_CTL0(RTWN_KEY_ENTRY), 0);
	if (error == 0)
		error = rtwn_cam_write(sc, R92C_CAM_CTL1(RTWN_KEY_ENTRY), 0);
	/* Clear key. */
	for (i = 0; error == 0 && i < 4; i++)
		error = rtwn_cam_write(sc, R92C_CAM_KEY(RTWN_KEY_ENTRY, i), 0);
	if (error != 0)
		return (error);
	sc->hwkey = RTWN_HWKEY_NONE;
	sc->hwkey_tx_ms = 0;
	return (0);
}

/* rtwn_key_set_cb0() for a pairwise CCMP key; every error counts, and a slow bus ends it too (the caller holds its lock) */
int
rtwn_r21au_key_set(struct rtwn_softc *sc, const uint8_t mac[IEEE80211_ADDR_LEN],
    const uint8_t tk[16])
{
	const long long t = rtwn_now_ms();
	struct {
		uint32_t addr, data;
	} cam[8];
	int i, error;

	if (sc->sc_hwcrypto != RTWN_CRYPTO_PAIR || sc->gone)
		return (ENXIO);
	/* An old key goes without waiting: the handshake for the new one went out through the same queue, behind every
	 * frame sent for the old one, and the station has answered it. */
	error = rtwn_r21au_key_del(sc, 1);
	if (error != 0)
		return (error);

	/* Clear high bits. */
	cam[0].addr = R92C_CAM_CTL6(RTWN_KEY_ENTRY);
	cam[0].data = 0;
	cam[1].addr = R92C_CAM_CTL7(RTWN_KEY_ENTRY);
	cam[1].data = 0;
	/* Write key. */
	for (i = 0; i < 4; i++) {
		cam[2 + i].addr = R92C_CAM_KEY(RTWN_KEY_ENTRY, i);
		cam[2 + i].data = le32dec(&tk[i * 4]);
	}
	/* Write CTL0 last since that will validate the CAM entry. */
	cam[6].addr = R92C_CAM_CTL1(RTWN_KEY_ENTRY);
	cam[6].data = le32dec(&mac[2]);
	cam[7].addr = R92C_CAM_CTL0(RTWN_KEY_ENTRY);
	cam[7].data = SM(R92C_CAM_ALGO, R92C_CAM_ALGO_AES) |
	    SM(R92C_CAM_KEYID, 0) |
	    SM(R92C_CAM_MACLO, (uint32_t)le16dec(&mac[0])) |
	    R92C_CAM_VALID;

	sc->hwkey = RTWN_HWKEY_LEAVING;	/* till all of it is in */
	sc->hwkey_out_ms = t;
	for (i = 0; error == 0 && i < 8; i++) {
		error = rtwn_cam_write(sc, cam[i].addr, cam[i].data);
		if (error == 0 && rtwn_now_ms() - t > RTWN_KEY_SET_MS)
			error = ETIMEDOUT;
	}
	if (error == 0)
		error = rtwn_seccfg_pair(sc, 1);
	if (error != 0)
		return (error);
	sc->hwkey = RTWN_HWKEY_READY;
	return (0);
}

/* r12a_fill_tx_desc(): the cipher bits of a frame whose key is in the chip; pktlen stays the length handed over
 * (without the MIC, which the chip adds), as FreeBSD and Linux have it */
int
rtwn_r21au_tx_desc_ccmp(struct rtwn_softc *sc, uint8_t *desc)
{
	struct r12a_tx_desc *txd = (struct r12a_tx_desc *)desc;
	struct rtwn_tx_desc_common *common = (struct rtwn_tx_desc_common *)desc;
	uint16_t sum = 0;
	int i;

	if (sc->hwkey != RTWN_HWKEY_READY)
		return (-1);
	txd->txdw1 |= htole32(SM(R12A_TXDW1_CIPHER, R12A_TXDW1_CIPHER_AES));
	common->txdw7.usb_checksum = 0;
	for (i = 0; i < 32 / 2; i++)
		sum ^= le16dec(desc + 2 * i);
	common->txdw7.usb_checksum = htole16(sum);
	sc->hwkey_tx_ms = rtwn_now_ms();
	return (0);
}

/* FreeBSD takes a protected frame with a cipher in its descriptor for decrypted, Linux also wants "software decryption"
 * (SWDEC) clear; here both, and the cipher has to be CCMP's */
int
rtwn_r21au_rx_decrypted(const uint8_t *desc)
{
	const uint32_t rxdw0 = le32dec(desc);

	return ((rxdw0 & (RTWN_RXDW0_SWDEC | RTWN_RXDW0_ICVERR |
	    RTWN_RXDW0_CRCERR)) == 0 &&
	    MS(rxdw0, RTWN_RXDW0_CIPHER) == R92C_CAM_ALGO_AES);
}
