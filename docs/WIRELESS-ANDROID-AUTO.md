# Native Wireless Android Auto (No Bridge Board)

What to buy and how to set it up: [WIRELESS.md](WIRELESS.md). This page is how it works.

> **Status:** the session over `nbt_wifi` and the Bluetooth trigger ran in cars (F11 with a stick, F34 with the head
> unit's own Wi-Fi module). Choosing Android Auto or CarPlay by the phone that comes (2026-12-22) is host-tested only.

Native **Wireless Android Auto** over `nbt_wifi`'s access point and `lwIP` (`oneplus_native --wireless-local`), along with a critical QNX 6.5 `rtw88` fix and Wi-Fi throughput improvements.

> Developed with the help of AI and car-tested on a **BMW F11 (NBT)** with a **Mercusys MA30N AC1300 Nano** (`2c4e:010a`, Realtek `RTL8812BU`).

---

## 1. Critical `rtw88` Fix on QNX 6.5 (`RTL8812BU`)

- QNX 6.5 defines `__LITTLEENDIAN__` (without the underscore), not `__LITTLE_ENDIAN` or `__LITTLE_ENDIAN_BITFIELD`.
- Without those macros, every `#ifdef __LITTLE_ENDIAN` bitfield struct in `rtw88/main.h` (including `struct rtw_phy_cond`) compiled the big-endian branch on x86. During MAC init, `rtw_parse_tbl_phy_cond()` wrote `0x00000000` to `REG_SYS_ISO_CTRL` (`0x0000`), shutting down the MAC domain (`CR=0xeaea`, `HMETFR=0xea`, `failed to send h2c command`).
- Defining `__LITTLE_ENDIAN` and `__LITTLE_ENDIAN_BITFIELD` in [`src/wifi/rtw88/kcompat.h`](../src/wifi/rtw88/kcompat.h) fixes `RTL8812BU` sticks (TP-Link Archer T3U and Mercusys MA30N) completely: `MCUFW=0xc078`, `HMETFR=0x00`, `CR=0x06ff`, zero H2C/USB errors.

---

## 2. Wi-Fi AP & Throughput Improvements

- **Mercusys MA30N AC1300 Nano (`2c4e:010a`, `RTL8812BU`)** added to `WUSB_IDS` ([`src/wifi/nbt_wifi.c`](../src/wifi/nbt_wifi.c)) and [`src/android_auto/nbt_native_service.c`](../src/android_auto/nbt_native_service.c).
- **HT40 (40 MHz ch 36+40) + 2×2 MIMO (`MCS 0..15`)** enabled on `RTL8812BU` when running on 5 GHz channel 36 (`300 Mbps` PHY vs `72 Mbps` on 20 MHz 1×1).
- **AES-CCMP key context caching** in [`src/wifi/wifi_crypto.c`](../src/wifi/wifi_crypto.c): reuses the active `mbedtls_ccm_context` instead of calling `mbedtls_ccm_init` / `mbedtls_ccm_setkey` / `mbedtls_ccm_free` on every 802.11 frame.
- **Reconnect state replay** in [`src/wifi/nbt_wifi.c`](../src/wifi/nbt_wifi.c): replays `WL_STA_JOINED` and `WL_LEASE` when a client reconnects on `wifi.sock` while a phone is already associated, and sets 256 KB Unix socket buffers.

---

## 3. How Wireless Android Auto Works

- [`src/android_auto/aa_wifi.c`](../src/android_auto/aa_wifi.c) and [`src/android_auto/aa_wifi_tcp.c`](../src/android_auto/aa_wifi_tcp.c) connect `oneplus_native --wireless-local` to `nbt_wifi`'s Ethernet frame socket (`/fs/ram3/nbt-aa-native/wifi.sock`) and bring up an `lwIP` IPv4 interface (`192.168.105.1/24`).
- **Bluetooth:** while a phone is ticked in Settings > Connections > Wireless (uses Bluetooth and Wi-Fi), `nbt_btlink`
  ([`aa_bt.c`](../src/android_auto/aa_bt.c)) offers the wireless Android Auto service
  (`4de17a00-52cb-11e6-bdf4-0800200c9a66`) on the car's Bluetooth, from the car's start and also while a phone is on the
  cable: a phone looks for it when it connects, and may not look again. A ticked phone that asks for it gets the network's
  name and password and our address, joins the Wi-Fi and connects.
- **Which program:** `nbt_carplay` waits for a phone. When an Android phone asks, native_service ends it and starts
  `oneplus_native --wireless-local`; the phone has 90 s to come. After the session both kinds of phone are waited for
  again. While a session runs, another phone is ignored.
- `oneplus_native` listens on TCP port `5277` (standard Wireless AA) **and** probes `<leased_phone_ip>:5277` (Android Auto's built-in Developer Settings -> *Start head unit server*).
- Once connected, it runs `nbt_video_capture_run()` over TCP with full NBT integration: hardware-decoded 1280×720 H.264 video (`nbt_decoder`), 48 kHz F3 audio, car microphone, iDrive controller (`nbt_knob`), car GPS, and cluster/HUD navigation (`nbt_cluster`).

---

## 4. Using it

1. Pair the phone with the car's Bluetooth, as usual.
2. Tick it in Settings > Connections > Wireless (uses Bluetooth and Wi-Fi).

The head unit's own Wi-Fi module is used, or a supported USB stick when one is plugged in
([WIRELESS-LOCAL-WIFI.md](WIRELESS-LOCAL-WIFI.md)). The password of the car's network is what keeps others out (the car
takes any phone's certificate), so do not set a simple one.

What happened over Bluetooth is in `btlink.log`, the session in `capture-N.log`.

---

## 5. Car-Tested Results (BMW F11 NBT + Mercusys MA30N)

- 5 GHz AP up in ~6 s (`channel 36`, `HT40, 2x2, WMM`, WPA2-PSK CCMP, DHCP `192.168.105.10`).
- Live 1280×720 H.264 projection on iDrive (`decode 0.8 ms`, `0 errors`), 48 kHz F3 audio, iDrive controller, and HUD turn-by-turn navigation with zero disconnects.
