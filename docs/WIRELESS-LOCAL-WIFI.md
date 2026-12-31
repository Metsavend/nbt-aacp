# Wireless CarPlay with the head unit's own Wi-Fi or a USB Wi-Fi stick (local wireless mode)

<!-- SPDX-License-Identifier: GPL-3.0-only -->
<!-- Copyright (C) 2026 Valentin Radu -->

What to buy and how to set it up: [WIRELESS.md](WIRELESS.md). This page is how it works.

Status (2026-12-22): **works in the car**, wireless CarPlay with both chips below and with the head unit's own Wi-Fi module
([below](#without-a-stick-the-head-units-own-wi-fi-module)), the car's own Bluetooth, no board: the stick's access point
(WPA2, DHCP), iAP2 over the car's Bluetooth (identification, authentication with the car's chip, the Wi-Fi configuration),
the iPhone joining the access point, then CarPlay. Not tested in the car yet: the mode changes with a phone on the cable
or the board, and the setup over the cable.

No board: a USB Wi-Fi stick plugged into the NBT's USB port makes the 5 GHz access point; the car's own Bluetooth (the
iPhone is paired with the car as usual) carries iAP2. Everything else is the same `nbt_carplay` as with the cable and
the bridge board ([WIRELESS-BRIDGE.md](WIRELESS-BRIDGE.md)): iAP2 with the car's Apple authentication chip, the
AirPlay receiver, picture, sound, controller.

```
iPhone --car's Bluetooth (iAP2, /dev/IAP1)--> nbt_carplay --wireless-local
iPhone --Wi-Fi 5 GHz (WPA2)--> stick --USB--> nbt_wifi --socket (Ethernet frames)--> nbt_carplay's lwIP
```

## What it needs

**The Wi-Fi stick.** QNX 6.5 has no driver for any, so `nbt_wifi` brings its own. It takes these six USB IDs and no
other (`WUSB_IDS` in `nbt_wifi.c`):

| USB ID | Stick | Chip | Driver | In a car |
| --- | --- | --- | --- | --- |
| 2357:011e | TP-Link Archer T2U Nano AC600 | RTL8821AU | the RTL8821AU part of FreeBSD's rtwn(4), ported (`src/wifi/rtwn/`), 20 MHz | CarPlay, F30 |
| 2357:011f | TP-Link Archer T2U v3 | RTL8821AU | the same as the T2U Nano | CarPlay, F32 |
| 2357:0120 | TP-Link Archer T2U Plus | RTL8821AU | the same (FreeBSD and Linux list it beside the T2U Nano) | CarPlay, F32 (channel 36) |
| 2357:012d | TP-Link Archer T3U AC1300 | RTL8812BU | Linux's rtw88 (GPL-2.0 OR BSD-3-Clause), 40 MHz, two streams | CarPlay, F10 (2026-12-18, 2026-12-22) |
| 2357:012e | TP-Link Archer T3U Nano | RTL8812BU | the same | CarPlay, X5 F15 |
| 2c4e:010a | Mercusys MA30N AC1300 Nano | RTL8812BU | the same | Android Auto, F11 |
| 0bda:b812 | No-name sticks (Realtek's own ID) | RTL8812BU | the same | CarPlay, a 528 (discussion 260) |

rtw88 is compiled unchanged; the build downloads its files from the kernel, as rtwn's headers from FreeBSD, at a pinned
commit (`scripts/wifi_deps.py`). `src/wifi/rtw88/` gives it what it takes from the kernel and mac80211 (`kcompat.h`) and
drives it the way mac80211 does for an access point (`rtw88_glue.c`). Its register writes match Linux's for the same stick
([Tests](#tests)). Protected frames come up from the chip with no keys in it and are decrypted in software, as with the
T2U. Both need Realtek's firmware ([Firmware](#firmware)).

The T3U on an F10 (2026-12-22, channel 36, iPhone): started 0.5 s after `nbt_wifi`, access point up 6 s after the phone was
ticked, CarPlay's picture 20 s later. In 16 minutes about 246,000 frames came in, 1 in 1000 never did, and none failed its
check; the picture took up to 4.9 Mbit/s. Two packets of voice prompts were lost and none of the music, until the phone was
carried away from the car.

**No coding of the head unit (since 2026-12-22).** `nbt_btlink` opens the iPhone's iAP channel over the
car's Bluetooth by itself: it registers Apple's iAP UUID with the car's Bluetooth stack and connects to the ticked iPhone
once that is connected to the car, which makes `/dev/IAP1`. Before, only BMW's own software did that, and only with the
head unit coded `BTAS_IAP` = `aktiv`. A car that is coded so keeps working: the channel is then left to BMW's software
(btlink.log: `the iPhone's iAP: there already`). `python scripts\nbt_read_coding.py` reads the coding (read only).

## The programs

| Program | What it does |
| --- | --- |
| `nbt_wifi` (`src/wifi/`) | The stick: finds it (also plugged in later), loads Realtek's firmware, programs the chip (power, MAC / BB / RF tables, channel and Tx power, beacons; `src/wifi/rtwn/`, ported from FreeBSD's rtwn(4) driver), and runs the access point (`wifi_ap.c`: beacons, probe answers, open authentication, association with HT 20 MHz and WMM, WPA2-PSK with CCMP, power save, one station), DHCP (`wifi_dhcp.c`) and the socket to nbt_carplay (`wifi_link.c`). When the stick goes, it takes the access point down and waits for it again |
| `nbt_carplay --wireless-local` (`src/carplay/`) | The lwIP interface over nbt_wifi's socket (`cp_wifi.c`, 192.168.105.1/24), iAP2 over `/dev/IAP1` (`cp_bt.c`), mDNS and the connect request (`cp_mdns.c`), then the wireless session as with the board |
| `nbt_iapgate` (`src/carplay/nbt_iapgate.c`) | Registered in front of `/dev/IAP1`: lets only nbt_carplay open it (the open goes on to BMW's device), refuses BMW's iPod driver (`io-fs-media -dipod` with the serial transport, EACCES), so the iPhone's iAP channel is ours |
| `nbt_btlink` (`src/android_auto/nbt_btlink.c`, `aa_bt.c`) | The phones over the car's Bluetooth stack (`/dev/scp_pss`): opens the iAP channel to a ticked, connected iPhone while nbt_carplay waits, and offers Android phones the wireless Android Auto service ([WIRELESS-ANDROID-AUTO.md](WIRELESS-ANDROID-AUTO.md)). Which phone comes decides which program runs |
| `native_service` | Starts and stops them (below) |

## How a session goes

1. While a phone is ticked for wireless, native_service runs `nbt_btlink` from the car's start on. It is passive at first:
   only the Android Auto service (`AAW`) is registered, and no phone is asked or answered.
   native_service sees the stick (the `usb` tool's list, every second) and no phone and no board: it starts
   `nbt_iapgate`, makes `nbt_btlink` active (the iPhone's service too), then starts `nbt_wifi` and
   `nbt_carplay --wireless-local`.
2. nbt_wifi: firmware checked (size, SHA-256) and loaded, radio on channel 36, beacons; WL_LINK_UP to nbt_carplay
   (SSID, passphrase, channel, BSSID, our address).
3. nbt_carplay: its network interface up (MAC = the BSSID), mDNS announces `"BMW 56985"._airplay._tcp` (the car's name, as its Wi-Fi and Bluetooth) (the TXT keys the
   board publishes), then it waits for `/dev/IAP1`.
4. The iPhone connects to the car's Bluetooth (paired as usual) and opens its iAP channel: nbt_carplay runs iAP2 over
   it as over the board's relay (identification with the Bluetooth and wireless CarPlay transports, authentication with
   the car's chip, 5702 -> 5703 with the access point, 4301 with 192.168.105.1 and port 7000).
5. The iPhone joins the access point: open authentication, association, the WPA2 4-way handshake, DHCP
   (192.168.105.10..99, no router and no DNS: the iPhone keeps its mobile data for the internet).
6. mDNS finds the iPhone's `_carplay-ctrl._tcp`; nbt_carplay sends it `GET /ctrl-int/1/connect` with our device ID (as
   xcertplay / nbt-bridge.py); the iPhone connects to the AirPlay receiver on 7000 and may move iAP2 into the AirPlay
   tunnel (stream 130).
7. The session ends as with the board (the AirPlay session over, 10 s without the screen stream), or when the access
   point goes down (stick unplugged). native_service starts the next nbt_carplay; nbt_wifi keeps the access point up
   in between. Until the iPhone's session opens (`/fs/ram3/nbt-cp-session`, at pair-verify) the state is `connecting`, not
   `running`: the audio source and the forwarded buttons stay the car's while it waits.
8. While nbt_carplay waits for the iPhone on the car's Bluetooth it writes `/fs/ram3/nbt-cp-bt-wait`, and nbt_knob
   asks the car to connect the driver's phone (BTDConnectAs, as after every session): 10 s after it appeared at a
   start (the car connects the phone itself first), 15 s after it once a session has ended, then every 15 s, unless
   another phone is the car's telephone. A drive that ended during CarPlay leaves the phone's Bluetooth selection at 00
   (Maintain Bluetooth off), so iDrive does not connect it at the next start: nbt_knob sets the selection again and
   connects the phone as soon as nbt_carplay waits and the Bluetooth unit answers (about 40 s after the start; until
   2026-12-16 only after a minute, `src/android_auto/knob/bt_start.hpp`). knob.log: `[BT] nbt_carplay still waits for the iPhone on
   the car's Bluetooth: connect it again`. Car 2026-12-15, before this: the iPhone went out of range during a session
   (Maintain Bluetooth off, so it was disconnected from the car's Bluetooth); the one connect after the session went
   out while it was still away, and when it came back nothing connected it: the screen stayed at "Wireless: waiting
   for the iPhone over Bluetooth". With that build the repeated connect reached the iPhone, but as "telephone 2" and
   without audio, so no iAP: BTDConnectAs takes one profile value, not the selection's bits (3 audio, as iDrive's own
   reconnect in HmiMain3D sends; 2 telephone 2, seen in the car), and the iPhone's selection 02 (audio only) had been
   sent as 02. Now audio (3) first, then the telephone the selection has (1, or 2 for telephone 2).
   Then (selection 03) the iPhone came back and connected its telephone by itself, and each retry stopped at "a phone
   is the car's telephone": no audio, no iAP. While nbt_carplay waits, a connected telephone no longer stops it: the
   iPhone's audio (3) is connected, the telephone is left alone (the car's telephone status names no phone, so
   whether it is the iPhone is not known). knob.log: `[BT] a phone is the car's telephone, but nbt_carplay waits for
   ...: its audio connected (profile 3)`. A telephone that connects while nbt_carplay waits (the car's telephone status
   comes as a notification) brings that 5 s later instead of at the next round: `[BT] a telephone connected while
   nbt_carplay waits for the iPhone: its audio asked for in 5 s`. The other way round, the audio back first and the
   iPhone not starting CarPlay: when `/dev/IAP1` opens, the telephone of the selection is connected 30 s later if no
   phone is the car's telephone then and no CarPlay session holds the Bluetooth (`[BT] the iPhone's iAP channel
   opened (its audio is up): its telephone looked at in 30 s`).
   Car 2026-12-15 with all of this (selection 03): the requests while the iPhone was away were answered `05` / `ff`;
   when it came back the round's audio request connected it (161.8 s), `/dev/IAP1` opened 0.7 s later, the telephone
   request after it connected the telephone, and CarPlay ran again. Two more returns the same day: the telephone first
   (the audio request after its notification, `/dev/IAP1` 12 s after the telephone, with the build before the 5 s
   path skipped its status ask), and the audio first (`/dev/IAP1` 0.6 s after it); CarPlay ran again both times.
   Seen in the same logs, not proven: the byte before
   the last of the phone's entry in the car's device list (54/00 fkt C10, knob.log `[BT] device list`) follows what is
   connected: `99` nothing, `f9` audio, `9f` telephone, `ff` both (selection 03; `11` with the selection 00, `91` with
   02 and nothing connected).
   Also seen, not proven: the last byte of the answer to a connect request (`[BT] handle ... (fkt C11): done ...`)
   may say whether the car goes on looking for the phone. In three returns the profile that came back first was the
   one whose request had last been answered `ff`, while the requests answered `05` in between did not connect: audio
   `ff` at 150.3 and 160.2 s, audio connected at 169.7 s; telephone `ff` at 146.3 and 156.4 s, telephone at 174.5 s;
   telephone `ff` at 111.6 s, telephone at 146.8 s. So `ff` may be "accepted, still looking" and `05` "refused" (maybe
   busy with the earlier request); `00` came when the phone was there and it connected at once. Nothing relies on it.

## Without a stick: the head unit's own Wi-Fi module

Status (2026-12-17): **wireless CarPlay works in the car**. The `uaputl` commands that bring the module's access point up are
from [Nunovaz9117](https://github.com/Nunovaz9117) ([PR #72](https://github.com/valinet/nbt-aacp/pull/72#issuecomment-7786948043)).

**It needs the car's Wi-Fi antenna.** Three cars so far: with the antenna a phone on
the dashboard is heard at -43 dBm and CarPlay runs well; without it one car has -80 to -87 dBm with the phone held at the
head unit (it connects, larger transfers are unstable), and on another no phone ever joined (a laptop at the head unit did
not see the network at the module's 6 dBm, and in half its scans at 13 dBm). Without the antenna a USB Wi-Fi stick is the
way. To see what a car has, with a phone connected: `uaputl -i uap0 sta_list` prints its `Rssi` (after
`export PATH=/bin:/sbin:/usr/bin:/usr/sbin:/opt/conn/bin` and the `LD_LIBRARY_PATH` of `wifi_onboard.c`).

There is no switch for it (until 2026-12-21 a row in Settings, `wifi-onboard.on`): with a phone ticked in Settings >
Connections > Wireless and nothing usable on USB (no phone, no bridge board, no stick), at once at the start and 10 s after
one was unplugged, native_service starts `nbt_wifi --onboard`: BMW's `uaputl` (`/opt/conn/bin`) sets up the module's access
point on `uap0` (WPA2 with CCMP, 2.4 GHz rates), with the same name and passphrase as with a stick. WPA2 is the module's
work here.

The Ethernet frames go through the network stack's `/dev/bpf` (built into the car's `io-pkt-v6-hc`), `src/wifi/wifi_onboard.c`.
So DHCP, nbt_carplay's own TCP/IP stack and 192.168.105.1 stay as with the stick, and the car's packet filter is not
touched. `uap0` itself gets 172.16.222.1, which the phones do not use. Wireless Android Auto uses it the
same way (it ran over the module on an F34; picture and sound stuttered there, without the car's Wi-Fi antenna).

- Off again: no phone ticked for wireless; that switches the sticks off too.
- While it is on, the module is ours: an access point BMW's software had set up on `uap0` is stopped (`bss_stop`) and does
  not come back before the next restart. `nbt_iapgate` runs as with the stick: iDrive's iPod handler gets no iAP over
  Bluetooth.
- No network to be seen after a cold start: `echo 10 > /var/opt/hmi/data/rw/NbtAndroidAutoRT/wifi-onboard.wait` starts it
  10 s later (0 to 60; read when native_service starts).
- The iPhone is told the channel `uaputl sys_cfg_channel` prints, else 6.
- wifi.log: each command with its exit status and what it printed (not the passphrase's), then `wifi: access point "..." up
  on channel N`, `wifi: station ... on the network`. When `uaputl sta_list` (logged every 30 s as long as no frame came)
  shows the iPhone but `0 frames in` stays, the interface's driver gives BPF no frames (not so on the car it was tried on).
- `nbt_wifi --onboard-probe`: exit status 0 when `uap0` has an address and the module answers: `uaputl sys_cfg_channel`
  ends with 0 and names a channel. A driver that ends every command in `EIO` (slog) is not taken.

## Set up over the cable (no Bluetooth needed)

A second way in, written on 2026-12-14 while the car opened no iAP over Bluetooth (no `/dev/IAP1`, no `/fs/btipod`; the
cause turned out to be the missing `BTAS_IAP` coding, which is no longer needed, [What it needs](#what-it-needs)). Apple's other way: an iPhone
that does wired CarPlay with a car that offers wireless CarPlay keeps the car's network and later comes over Wi-Fi by
itself. So:

- The car has one USB port, so the stick and the iPhone's cable take turns: (1) the stick in once, its access point
  comes up and nbt_wifi keeps its network on flash (`NbtAndroidAutoRT/wifi.ap`, 0600, rewritten only when it changes or
  is missing);
  (2) the iPhone on the cable; (3) the stick back in. With a hub, both at once also work: native_service then keeps
  nbt_wifi running (not the gate) and its network is in `/fs/ram3/nbt-wifi-ap` (RAM).
- The wired nbt_carplay, with either file, also offers wireless
  CarPlay in its identification (the wireless CarPlay transport with the SSID, the car's Bluetooth from `bdaddr.txt`),
  answers the iPhone's 5702 with the stick's network (5703), and names the car by its Bluetooth address (AirPlay's device ID), as the
  wireless sessions do. carplay-N.log: `wired: wireless CarPlay offered too: Wi-Fi "..."`, `iap2: Wi-Fi "...",
  channel 36`. The iPhone may ask "use CarPlay wirelessly"; say yes. `NBT_WIFI_OFFER=0` turns the offer off.
- Afterwards, without the cable: the local session waits for the iPhone on Bluetooth **or** over Wi-Fi, whichever
  comes first. The iPhone joins the known network by itself, mDNS finds its `_carplay-ctrl._tcp`, the connect request
  brings it to AirPlay, and iAP2 runs in the AirPlay tunnel. carplay-N.log: `mdns: iPhone's ...`,
  `invite: connect request ... -> HTTP/1.1 200`, `wireless: the iPhone came over Wi-Fi (no Bluetooth link)`.

Not car-tested yet (with `BTAS_IAP` coded it was not needed). Whether iOS takes the wireless offer over the cable from
this car, and starts over Wi-Fi without a Bluetooth link, is not known.

## Modes and precedence

native_service decides every second from what is plugged in, without a reboot:

| Plugged in | Mode |
| --- | --- |
| an iPhone (CarPlay mode) or an Android phone | wired, as before; the local wireless programs are stopped |
| the bridge board 1d6b:0104 | board wireless, as before; the local wireless programs are stopped |
| a stick (one of the six above), nothing above | local wireless |
| none of these (10 s after one was unplugged), and the head unit has its own Wi-Fi module | local wireless over that module |
| none | waiting |

So a phone on the cable comes first, then the board, then the stick. During a local session native_service looks
every 2 s: a phone or the board plugged in, or the stick gone, ends the session and the next pass starts the new mode
(nbt_wifi and nbt_iapgate stopped; nbt_carplay also ends by itself when the access point goes down). The stick is never
taken for an Android phone (no accessory-mode switch is tried on it). nbt_wifi removes a stale socket file at its start,
native_service after stopping it, boot.sh at every service start, together with any nbt_wifi / nbt_iapgate left by a
killed service.

The car switched off (CDS `driving.keyPosition`, running 0 and accessory 0, for 4 s; `car_off`) ends a local wireless
session and the access point too; either of them back at 1 starts both again. The key has to have been on since the head
unit's start: a phone may connect after unlocking, before START. nbt_btlink runs on, passive. The session after it counts as
the first of a start for "Bring session to front". Not known: whether the volume knob, pressed with the car off, makes
accessory 1.

## Settings

`/var/opt/hmi/data/rw/NbtAndroidAutoRT/wifi.conf` (none: the defaults). The package installs the example
`wifi.conf.default` next to it; copy it to `wifi.conf` and edit the copy (the installer never overwrites `wifi.conf`).

| Key | Values | Default |
| --- | --- | --- |
| `ssid` | 1..32 bytes; empty: `BMW ` and the last 5 characters of the VIN, as the car's Bluetooth name | empty |
| `passphrase` | 8..63 printable characters; empty: nbt_wifi makes a random one once and keeps it in `wifi.psk` (the iPhone gets it over Bluetooth) | empty |
| `country` | two capital letters (beacon's country element; with the T3U also rtw88's regulatory domain, as Linux's: the Tx power limits) | `DE` |
| `channel` | `auto` (= 36), `36` (5 GHz), `1`..`13` (2.4 GHz; 12, 13 not with US / CA) | `36` |

The VIN comes from iDrive's car data (CDS `vehicle.VIN`, the plugin): only its last 7 characters are passed on
(`/fs/ram3/nbt-aa-vin7`) and kept (`NbtAndroidAutoRT/wifi.vin7`, written once). Not there within 20 s at the very first
start: `BMW NBT` until the next one. Until 2026-12-17 the name was `NBT-CarPlay`; the iPhone gets the new one over Bluetooth
by itself. A `wifi.conf` with `ssid=NBT-CarPlay` in it keeps that name.

A wrong value: nbt_wifi logs the line and the reason and ends (native_service tries again every 10 s). Off: no phone
ticked in Settings > Connections > Wireless (`bt/<address>.on` in the package's folder); native_service looks at it every
second or two and stops nbt_wifi and nbt_iapgate, and a running wireless session ends. Or `NBT_WIFI=0` in nbt_wifi's
environment.

While a phone is ticked for wireless, the iPhone's iAP channel over Bluetooth belongs to nbt_carplay and BMW's iPod driver
does not get it (nbt_iapgate), also when no iPhone comes. That is meant: wireless off gives it back.

The head unit's own Bluetooth address (iAP2's Bluetooth transport component) comes from BMW's
`/fs/sda1/opt/conn/bdaddr.txt` (the first run of 12 hex digits in it; its exact format is not known here) or
`NBT_BT_ADDRESS=aa:bb:cc:dd:ee:ff` in nbt_carplay's environment.

## Firmware

Realtek's firmware binaries and their licence texts are **not in the repository**. `scripts/local_setup.py`
(`fetch_wifi_firmware()`, called automatically by `scripts/build_all.py` and `installer/make_payload.py`) downloads
both into `local\wifi\` once from pinned upstream commits and checks their size and SHA-256:

- **RTL8821AU (Archer T2U Nano):** `rtl8821aufw.bin` (27804 bytes, SHA-256
  `3655d83ca6c56ed934f86402c9e3452e4b329ec970b1b07be8c52281a4f55df3`, header version 0x16) decoded from FreeBSD's
  `sys/contrib/dev/rtwn/rtwn-rtl8821aufw.fw.uu` at commit `c87fbaa73f68`, with `sys/contrib/dev/rtwn/LICENSE` as
  `rtl8821aufw.bin.licence.txt`.
- **RTL8812BU / RTL8822BU (Archer T3U):** `rtw8822b_fw.bin` (161240 bytes, SHA-256
  `a72da690597bfa99d8eb6fc2ab090d18d8ad92ac2befd35db1c9e3662d8d8418`, "30.20.0") from `linux-firmware`
  (`rtw88/rtw8822b_fw.bin` at commit `6d3be873e5c1`), with `LICENSES/LICENCE.rtlwifi-firmware.txt` as
  `rtw8822b_fw.bin.licence.txt`.

`installer\make_payload.py` puts them, unmodified, into the package: `NbtAndroidAutoRT/wifi-firmware/`; if offline on a
fresh clone without `local\wifi\`, `make_payload.py` leaves `nbt_wifi` and `nbt_iapgate` out instead of failing.
`nbt_wifi` checks size and SHA-256 again before loading them. Nothing needs to be placed in `local\wifi\` or `local.7z`
by hand (files already present there are kept and verified).

## The link socket

`/fs/ram3/nbt-aa-native/wifi.sock` (AF_UNIX stream, 0600), nbt_wifi listening, one nbt_carplay at a time. Records:
type (1 byte), length (2 bytes, big endian), payload (`src/wifi/wifi_link.h`). Both sides start with `WL_HELLO`
("nbt-wifi-link 1"). nbt_wifi -> nbt_carplay: `WL_LINK_UP` (channel, BSSID, security, SSID, passphrase, address,
netmask), `WL_LINK_DOWN` (reason), `WL_FRAME_TO_STACK` (an Ethernet frame from the iPhone, decrypted),
`WL_STA_JOINED` (MAC, after WPA2), `WL_STA_LEFT` (MAC, reason), `WL_LEASE` (MAC, IPv4). nbt_carplay -> nbt_wifi:
`WL_FRAME_TO_AIR` (an Ethernet frame for the iPhone), `WL_BEACONS` (seconds without beacons; 0 = on), `WL_SESSION`
(also from Android Auto; 1 = the phone's session runs, until the socket closes; 0 = the phone is not ticked).

The access point has one station. While its session runs no other one gets on, and for 15 s after it connected or its
session ended (`ap_keep`); then one that asks takes its place. Without a tick its place is free at once.

## The radio

Channel 36 (5180 MHz) by default, 20 MHz, 802.11a + HT (MCS 0..7, short GI), WMM. Beacons every 100 TU, DTIM 1.
With the T3U, rtw88 and its firmware do what Linux does with the same stick: Tx power from the stick's calibration
within the country's limits, the firmware's rate adaptation for frames to the iPhone, the access point's own EDCA as
hostapd's defaults. Its chip encrypts and decrypts (CCMP), and takes bundles of up to 32 frames from the phone (A-MPDU, put
back in order by `wifi_ap.c`; no A-MSDU inside them: `data_in` takes frames of 2400 bytes at most). Two empty files in
`/var/opt/hmi/data/rw/NbtAndroidAutoRT/` turn that off again, for comparing: `wifi-no-hwcrypto` and `wifi-no-ampdu`. Log:
`wifi: station ... joined, handshake done (ccmp=hw, ampdu-rx=on)`, and every 30 s `hw-ccmp` with the frames the chip did in /
out and `ba` with those put in order / given up waiting for / that came twice. The rest of this section is the T2U's.
Frames to the iPhone go at MCS 7 (OFDM 54 to a station without HT); management and EAPOL frames at 6 Mbit/s; the chip
falls back to lower rates after failed tries. Aggregation is declined (ADDBA answered with status 37), so the iPhone
sends single frames; A-MSDU is taken. The chip encrypts and decrypts the phone's own frames (next section); group frames and
the handshake are nbt_wifi's (CCMP in software, Mbed TLS).
The firmware's IQ calibration runs once after the start. Power save: frames for a dozing iPhone are kept (up to 64),
the beacon's TIM tells it, a PS-Poll or its waking up releases them. Whether it dozes says the power management bit of its
frames to us, also of those that came at the second try only (the stick has acknowledged them, so the iPhone takes it that
we know), and not of its probe requests.

### Encryption in the T2U's chip

An RTL8821AU stick does the CCMP of the phone's own frames, and the head unit's processor is spared that work. Driven in
an F10 with a T2U Nano: no frame decrypted wrong. The ways back below ran only on a PC so far, against a pretend stick.

- The phone's key goes into the chip's key memory after the WPA2 handshake, and out of it when the phone leaves, before the
  next handshake and when nbt_wifi stops. Packet numbers are checked by nbt_wifi as before.
- Nothing goes out unencrypted: nbt_wifi leaves a frame to the chip only while the last frame from the phone was decrypted by
  it, so that the key is known to be there and right. Any other frame it encrypts itself, also those kept for a dozing phone.
  The key stays in the chip until the frames given to it are sent (10 s at most).
- A frame the chip did not decrypt is decrypted by nbt_wifi.
- The way back is automatic: no frame decrypted by the chip in the first 8 s after the handshake, or more than 50 in a row
  that it did not decrypt, and nbt_wifi does it in software from then on, for this connection and all later ones until it
  starts again. The phone stays connected. A phone that sends nothing at all in those 8 s has the same effect.
- What nbt_wifi cannot see: frames the chip encrypts wrongly. The phone would throw them away.
- Off: the empty file `wifi-no-hwcrypto` (above). All of it is as before then, from the next start of nbt_wifi; made while a
  phone is connected, from the next connection.

Log:
- `wifi: the stick encrypts and decrypts the phone's frames` once as the access point starts,
- `handshake done (ccmp=hw, ampdu-rx=off)` for a connection with its key in the chip, `ccmp=sw` for one without,
- every 30 s, after the station's frames: `by the stick 105 in / 102 out, in software 0 / 3, not decrypted by it 0`. The first
  few frames out are always in software,
- `wifi: encryption in the stick does not work: ...; in software from now on, until nbt_wifi starts again` with the reason and
  the numbers: the way back; the 30 s line then ends with `(given up)`,
- `wifi: encryption in the stick: the key could not be written (N): this connection in software`: a register write failed.

### Buffers and threads

Nothing on the way waits for anything slower (every stick). A stick keeps what it receives only for a moment; what does not
fit is lost although the iPhone sent it well.
- `wifi_usb.c` gives the next read to the USB stack as soon as one is over, before anybody looks at what came.
- What goes to nbt_carplay waits in a ring of 512 KB for a thread of its own: its socket holds some 8 KB, and with
  nbt_carplay busy the thread that reads the stick stood still with it.
- The threads run before the head unit's pages and the picture's decoding (10 and 11): the USB library's 21, reading the
  stick 20, to and from nbt_carplay 19.

## Logs

In `/fs/ram3/nbt-aa-native/`. With persistent logging on (System > Developer Options > Logging), `carplay-N.log` is in
`/var/opt/hmi/data/rw/NbtAndroidAutoRT/logs/` instead (the session logs only; wifi.log and iapgate.log stay in RAM):

- `wifi.log` (nbt_wifi): `wifi: firmware ... (27804 bytes, SHA-256 ok)`, `wifi 2357:011e RTL8821AU, MAC ...`,
  `wifi: firmware V22 downloaded and ready`, `wifi: radio on, channel 36 (5180 MHz) set; receiving`,
  `wifi: access point "BMW ..." up on channel 36, BSSID ..., WPA2-PSK (CCMP)`,
  `wifi: <MAC> associated (AID 1, HT, WMM), starting the WPA2 handshake`, `wifi: <MAC> handshake message 2 ok, sending 3`,
  `wifi: <MAC> connected (WPA2, AID 1)`, `wifi: DHCP ACK 192.168.105.10 to <MAC>`, `wifi: station <MAC> joined, handshake done`;
  every 30 s the transfers / frames counts (`never came` = numbers missing in what the iPhone sent; `to nbt_carplay in
  these 30 s: 14 KB waited at most, 0 dropped` = how full the ring was); `rtwn: ...` lines are the ported driver's own
  errors. With the T3U:
  `wifi: RTL8812BU found, started in 5 s (after BMW's media launcher has reset it)`, `rtw88: chip 0c493d35 (cut 3),
  2 RF paths, RFE 3, crystal 27: starting it` (what rtw88 read from the chip; these values are the owner's stick on a
  PC), `rtw88: the firmware takes no commands (mailbox .., MCU ...., functions ....): not started` (the stick is
  started again 3 s later), `usb: event N for device N` (the USB stack's other notices for the stick); `rtw88: ...`
  lines are rtw88's own messages.
- `iapgate.log` (nbt_iapgate): `in front of /dev/IAP1: passing it to nbt_carplay only`, then one line per open
  (`passed on` / `refused`, the process and pid).
- `btlink.log` (nbt_btlink): `AA_BT_REGISTERED service=AAW: yes; the iPhone's iAP: not yet (passive)`, then
  `IAP_BT_REGISTERED active: ours` once wireless starts (the two services with the car's Bluetooth), `IAP_BT_DEVICES` (how many phones are connected and ticked), `IAP_BT_CONNECTED` / `IAP_BT_NOT_CONNECTED`
  (with the stack's error), `AA_BT_SERVICE_REQUEST` / `AA_BT_CONNECTED` (an Android phone). No names, no addresses.
- `carplay-N.log` (nbt_carplay): `wifi-link:` (the socket, the access point, the iPhone on our Wi-Fi, its DHCP
  address), `mdns:` / `invite:`, `bt:` (`/dev/IAP1`), `iap2-bt:`, `airplay:` as in board mode.
- `native.log`: `[native] local wireless: ...` (programs started / stopped and why, sessions ended by a mode change).

Which stage failed: no `access point ... up` in wifi.log = the stick / driver; no `wifi-link: access point` in the
carplay log = the socket; no `bt: /dev/IAP1 open` = the car's Bluetooth (btlink.log) or the gate; `iap2-bt` without `authentication succeeded` = iAP2 / the chip;
`authentication succeeded` and the Wi-Fi sent (`-> 5703`), but no `CarPlayStartSession` and no `mdns: iPhone's ...` =
the iPhone does not take the car for CarPlay (on the test car: redo the Bluetooth connection from iDrive); no
`associated` in wifi.log = the iPhone does not see or join the network; no `connected (WPA2` = the passphrase; no
`DHCP ACK` = DHCP; no `invite: ... -> HTTP/1.1 200` = mDNS / the connect request; then `airplay:` lines as usual.

Commands (`%CAR%` from [WORKFLOW.md](WORKFLOW.md#ssh-shortcut); the head unit has no `xargs` and no `head`):

```
%CAR% "tail -60 /fs/ram3/nbt-aa-native/wifi.log; echo ====; cat /fs/ram3/nbt-aa-native/iapgate.log; echo ====; grep local /fs/ram3/nbt-aa-native/native.log | tail -20"
```
```
%CAR% "f=$(ls -t /var/opt/hmi/data/rw/NbtAndroidAutoRT/logs/carplay-*.log /fs/ram3/nbt-aa-native/carplay-*.log 2>/dev/null | sed 1q); echo LOG=$f; test -n \"$f\" && tail -150 $f"
```

## Tests

On a PC (WSL / Linux, gcc; the build lines are in the files' headers):

- `src/wifi/test_wifi_host.c` (107 checks): WPA2 / CCMP against the IEEE 802.11i passphrase and PRF vectors, RFC 3394
  key wrap and the IEEE 802.11 CCMP vector; the link records in random pieces; `wifi.conf` parsing and validation;
  DHCP (offer, ack with its options and checksums, a second station, NAK); the access point with a scripted iPhone:
  beacon contents, probe answers, authentication, association, the whole 4-way handshake against a supplicant written
  in the test (its own PTK and MIC, GTK unwrapped), CCMP data both ways, replay counters per TID, multicast under the
  GTK, power save (TIM, PS-Poll, More Data), ADDBA declined and accepted, the frames put in order, the silence and handshake timeouts, an association without
  RSN refused.
- `src/wifi/test_wifi_usb_host.c` (12 checks): `wifi_usb.c` against a pretend USB stack: 20000 transfers, each once and in
  order, the next read always with the stack before one is looked at; errors, refusals, the end with a read under way.
- `src/wifi/test_wifi_hwcrypto_host.c` (82 checks): the RTL8821AU's CCMP with the whole nbt_wifi and its driver on a pretend
  stick (registers, key memory, transmit queue, descriptors) and a phone that checks each frame: the key's words and their
  order, the descriptors' bits, the key taken out only after the last frame for it, the way back, failing and slow register
  writes, 40 sessions in any order with nothing in the clear. Built a second time with the sources from before, it shows that
  with `wifi-no-hwcrypto` every control transfer, frame and log line is the same.
- `src/android_auto/test_usb_sticks_host.c`: native_service knows every stick of `WUSB_IDS` (the access point never
  starts for one it does not know).
- `src/wifi/rtw88/test_kcompat_host.c`: `kcompat.h` against the kernel's definitions where rtw88 depends on their
  exact result: `bcd2bin` of the low byte (its Tx power by rate table), `bool` as `_Bool`, and
  `read_poll_timeout_atomic` making as many reads as the kernel's (it counts the delays, not the time a USB read
  takes: the firmware mailbox wait).
- The T3U on a PC: the real nbt_wifi with rtw88 in WSL on the stick (usbipd), `src/wifi/wifi_usb_libusb.c` instead of
  `wifi_usb.c`; its register writes against a usbmon trace of Linux's rtw88 with hostapd on the same stick (channel 36,
  country LT): the Tx power of every OFDM / HT / VHT rate and the EDCA registers equal.
- `src/carplay/test_mdns_host.c` (23 checks): mDNS answers (PTR with SRV / TXT / A, legacy answers, other questions),
  the iPhone's compressed response, the connect request, the bdaddr parser.
- `src/carplay/test_wifi_link_host.c`: nbt_carplay's lwIP behind `cp_wifi.c` and a fake nbt_wifi with its own lwIP
  iPhone: ARP, 1 MB TCP echo over IPv4 (the peer as an IPv4-mapped address), UDP, an mDNS question over multicast.
- `src/carplay/test_ncm_host.c` still passes with IPv4 on in lwIP.

Built with the QNX 6.5 toolchain (`scripts\build_all.py`): nbt_wifi, nbt_iapgate, nbt_carplay, native_service.

## Seen in the car, and not known yet

Car 2026-12-16 (the owner's F10, T3U, three plug-ins): the access point was reported up, but no phone saw it.
- wifi.log: the firmware booted, then took no command: `rtw88: failed to send h2c command` from the end of the
  start on, every 2 s; 0 transfers in; the start of the access point took 10 s (rtw8822b's calibration waits up to
  300 x 20 ms for the firmware) instead of 0.25 s on a PC.
- The system log, each time: BMW's media launcher (`vdev-medialaunch`) took the stick for an Android phone 2 to 3 s
  after it appeared (`is_OAP_capable: found = 1`), reset it (`usbd_reset_device`) and then called it `Unsupported
  device`; the reset came in rtw88's first second of starting the chip. Its `aoap-switch` did not start (`Permission
  denied`), so nothing was written to the stick.
- The cause was not the reset: with the start moved after it (5 s), the chip still powered down, `rtw88: the
  firmware takes no commands (mailbox ea, MCU c078, functions 501f): not started`. QNX's headers have no
  `__LITTLE_ENDIAN` (glibc has), so rtw88's `main.h` laid out `struct rtw_phy_cond` and the efuse's power differences
  in big-endian order on the head unit: the PHY tables' conditions were taken as register writes, 0x40000000 was cut to
  register 0 and switched the chip's core power off. A PC build with that layout gives the car's three numbers on the
  same stick; with `__LITTLE_ENDIAN` defined (`kcompat.h`, dcd766a7) the access point comes up. Not car-tested since.
- Kept: an rtw88 stick is left alone for 5 s after it appears (so the launcher's reset does not fall into the start
  that loads its firmware; whether that reset alone would break a start is not known), and a start whose firmware
  takes no commands is not reported as up but started again (tested on a PC with the chip's CPU stopped after boot).
- The 5 s count from when `native_service` first saw the stick (`NBT_STICK_SINCE`): an F10's start of 2026-12-22 had none
  of them left. When `nbt_wifi` is started again it waits the whole 5 s (host-tested only).
- At the head unit's start `nbt_wifi` runs while iDrive still boots (`iDrive ready` in native.log), `nbt_iapgate`,
  `nbt_btlink` and `nbt_carplay` after it. On that F10 iDrive was ready at 38.3 s and the stick, started only then, had its
  access point up at 47.1 s, the first picture came at 59.6 s. An iPhone that joins before `nbt_carplay` runs has its
  address from `nbt_wifi` already. Host-tested only.

Car 2026-12-15 (iPhone, `BTAS_IAP` coded):
- The ported FreeBSD driver brings the stick up on QNX's USB stack: firmware, radio on channel 36, the access point,
  the iPhone's association, WPA2 and DHCP.
- `/dev/IAP1` carries the iPhone's raw iAP2 stream: the iPhone's marker and link, identification (with the address
  from `bdaddr.txt`) accepted, authentication with the car's chip succeeded, the Wi-Fi configuration taken.
- nbt_iapgate: BMW's iPod driver (`io-fs-media`) opened `/dev/IAP1` every few seconds and was refused each time;
  nbt_carplay was passed on.
- Wireless CarPlay ran after the iPhone's Bluetooth connection was redone from iDrive.
- The first build: on the iPhone's `disableBluetooth` nbt_knob turned the car's Bluetooth off for the
  iPhone (as with the board), which ended the iAP2 link over it 0.4 s later, and the iPhone never moved iAP2 into the
  AirPlay session: no NowPlaying, so no switch to the CarPlay source when music started, no pause on a source change,
  no sound until "Listen to audio" was chosen.

**iAP2 over Wi-Fi.** On `disableBluetooth` the car's Bluetooth goes off for the iPhone at once, as in board and wired
mode ("Maintain Bluetooth", CarPlay-only calls); that also ends iAP2 over it (`/dev/IAP1`), so NowPlaying, calls,
route guidance and the lists have to come over AirPlay. Two carriers (`cp_airplay.c`):

- **Stream 130.** Our answer to the iPhone's first SETUP enables `iAPChannel` (as ChairPlay, GPL-3.0, read as the
  reference, does); an iPhone that offers `iAPChannel` in its own SETUP features (OpenXPlay-DiPlay PR #8) may then
  set up AirPlay stream 130 and carry iAP2 in it. carplay-N.log: `the iPhone offers iAPChannel`, `airplay: iAP2
  tunnel on port ...`.
- **`iAPSendMessage` both ways**, as factory head units with an older AirPlay do (Honda Display Audio 320.17.4,
  harbour-sailplay PR #1: "it drops Bluetooth and restarts iAP2 inside the AirPlay session"; Audi MH2p 320.17.1,
  MHI2-wirelessCarPlay issue #2). When the iPhone did not offer `iAPChannel`, nbt_carplay starts iAP2 itself on
  `disableBluetooth`: our packets as `iAPSendMessage` on the event connection, the marker once a second until the
  iPhone's comes, the iPhone's as `POST /command iAPSendMessage`. An `iAPSendMessage` from the iPhone also starts it.
  carplay-N.log: `the iPhone does not offer iAPChannel`, `iAP2 over iAPSendMessage commands (no stream 130)`,
  `iAPSendMessage from the iPhone (... bytes)`, then `iap2-tunnel:` lines.

Either way the link is `iap2-tunnel` (identification and authentication again, with the car's chip); when it is
authenticated the log says `airplay: iAP2 runs over AirPlay (iAPSendMessage commands)` or `(stream 130)`. Board mode is
unchanged.

Car 2026-12-15 (iPhone 15 Pro Max, build 21H221, AirPlay 775.3.1, `iAPChannel` not in its SETUP features): no stream
130, neither with the car's Bluetooth kept nor after it was turned off; with Bluetooth kept, NowPlaying over it made
nbt_knob switch to F3 when music started. Then the `iAPSendMessage` carrier: the iPhone answered our marker 16 ms
after `disableBluetooth`, identification and authentication went through over it with the car's Bluetooth off, and
NowPlaying, calls, recent calls and favourites came over it; nbt_knob switched to F3 each time music started and the
iPhone paused when another source was chosen, as with the cable.

Car 2026-12-16 (RTL8821AU, same iPhone): three recovery bugs were seen, fixed, and car-tested:
- When `DHCP OFFER + ACK` finished *after* `CarPlayStartSession` (`4301`), the iPhone sometimes stayed on Wi-Fi without
  opening port 7000 while `/dev/IAP1` stayed open indefinitely. `cp_mdns.c` now actually re-announces `_airplay._tcp`
  on station join and DHCP lease, and `cp_iap2.c` re-sends `CarPlayStartSession` 3 s after a post-start DHCP lease (and
  every 10 s up to 3 retries), timing out cleanly after 45 s.
- Unplugging and replugging the stick within the same `nbt_wifi` process wedged the RTL8821AU beacon queue (`error 260`
  on every TIM update) and caused bulk-out aborts (`transfer did not end after its abort`), which left `p->pending = 1`
  dropping outgoing frames and broke `GET /info` until `nbt_wifi` was restarted. `wifi_usb.c` now marks a wedged
  bulk-out abort immediately, and `nbt_wifi` resets on initial beacon failure or 5 consecutive beacon failures and exits
  after unplug/wedge/leaked transfers so QNX `io-usb` releases all handles and `native_service` spawns a fresh process.
- If the iPhone's Bluetooth connected while `nbt_iapgate` was not running (stick unplugged until Bluetooth reconnected,
  or plugged in after boot), BMW's `io-fs-media` already held `/dev/IAP1` open (`EBUSY` for `nbt_carplay` even after
  `nbt_iapgate` started). `nbt_carplay` now writes `"busy"` into `/fs/ram3/nbt-cp-bt-wait`, and `nbt_knob` cycles
  Bluetooth audio (profile 3: `BTDDisconnectAs` then `BTDConnectAs` 2 s later) so `io-fs-media` drops `/dev/IAP1` and
  `nbt_iapgate` hands the reopened channel to `nbt_carplay`.

Not known yet:
- Whether an iPhone that offers `iAPChannel` (newer iOS) sets up stream 130 here, and whether route guidance and
  calls work over either carrier in the car (not tried yet).
- Whether a read of `/dev/IAP1` gives 0 when the iPhone's Bluetooth connection goes.
- The repeated connect (step 8 of "How a session goes"): what the car does with a connect for a phone that is
  connected already, how long it keeps looking for the phone after one request, what the answers `05` / `ff` mean
  (the reading above),
  whether searching every 15 s disturbs another phone's Bluetooth in the car, and the audio-first return without
  CarPlay (the telephone 30 s later): not seen yet.
- Whether refusing `/dev/IAP1` to BMW's iPod driver affects anything else of the car's Bluetooth (phone, audio): not
  checked.
- Throughput (T2U): single frames at MCS 7 without aggregation (about 30 Mbit/s of air time; the screen stream needs up to
  15 Mbit/s); not measured.

Still to test in the car: (2) boot without the stick, plug it in: the same without a reboot; unplug: the session ends
(`[native] local wireless: the Wi-Fi stick was unplugged`); plug back: it comes again. (3) Board running: unplug it,
plug the stick: local wireless; and the reverse. (4) The setup over the cable.
