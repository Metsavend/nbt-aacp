# Native Wireless Android Auto (USB Wi-Fi Stick, No Bridge Board)

> **Status: Experimental / Test Phase (Work in Progress)**
> This is an early car-tested prototype proving end-to-end Wireless Android Auto over `nbt_wifi` + `lwIP` without a bridge board. In this test phase it is opt-in (Settings > Wireless > **Android Auto instead of CarPlay**, the flag `wifi-aa`).
> A phone paired with the car over Bluetooth starts it by itself: it gets the Wi-Fi network over Bluetooth RFCOMM (`4de17a00-52cb-11e6-bdf4-0800200c9a66`, section 3; BainHAMMER's, PR 181, car-tested on his 2014 F34 with a Pixel 8). Android Auto's *Start head unit server* option still works too.

This branch adds native **Wireless Android Auto** over `nbt_wifi`'s 5 GHz access point and `lwIP` (`oneplus_native --wireless-local`), along with a critical QNX 6.5 `rtw88` fix and Wi-Fi throughput improvements.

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
- `oneplus_native` listens on TCP port `5277` (standard Wireless AA) **and** probes `<leased_phone_ip>:5277` (Android Auto's built-in Developer Settings -> *Start head unit server*).
- Bluetooth ([`src/android_auto/aa_bt.c`](../src/android_auto/aa_bt.c)): once it listens, it registers the Wireless Android Auto service with the car's own Bluetooth stack (WICOME, `/dev/scp_pss`: `BSS_GAP_SppUuidRegister` `type=DevB`). When the phone asks for it, it accepts the RFCOMM channel as `/dev/AA1` and sends the phone `192.168.105.1:5277` and the network's name, password and BSSID; the phone joins and connects to port `5277`. On its stop it deregisters the service. In `capture-<n>.log`: `AA_BT_REGISTERED`, then per phone `AA_BT_SERVICE_REQUEST` ... `AA_BT_CONNECT_STATUS status=0`; `AA_BT_UNAVAILABLE` where there is no `/dev/scp_pss`. Phone names, Bluetooth addresses and the password are not logged.
- Once connected, it runs `nbt_video_capture_run()` over TCP with full NBT integration: hardware-decoded 1280×720 H.264 video (`nbt_decoder`), 48 kHz F3 audio, car microphone, iDrive controller (`nbt_knob`), car GPS, and cluster/HUD navigation (`nbt_cluster`).

---

## 4. Enabling on the Car

Wireless Android Auto is **opt-in** so existing Wireless CarPlay behaviour is untouched when the flag is absent.

1. Plug a supported USB Wi-Fi stick (`2357:011e`, `2357:012d`, or `2c4e:010a`) into the NBT USB port.
2. Tick Settings > Wireless > **Android Auto instead of CarPlay** in iDrive (it writes the flag file
   `/var/opt/hmi/data/rw/NbtAndroidAutoRT/wifi-aa`; by hand: `echo 1 >` that file), then write the Wi-Fi config on the head unit:
   ```sh
   printf "ssid=NBT-AA\nchannel=36\ncountry=EE\n" > /var/opt/hmi/data/rw/NbtAndroidAutoRT/wifi.conf
   cat /var/opt/hmi/data/rw/NbtAndroidAutoRT/wifi.psk   # the password nbt_wifi made; there once its network was up
   ```
   *(To switch back to Wireless CarPlay, untick it, or remove `wifi-aa`.)*
3. On your Android phone:
   - Pair it with the car over Bluetooth. Android Auto then joins **`NBT-AA`** and connects by itself (section 3).
   - Or by hand: **Android Auto → Settings → Developer settings → Start head unit server**, and connect the phone's Wi-Fi to **`NBT-AA`** (the password in `wifi.psk`).
   - Do not set a simple password: the car takes any phone's certificate, so over Wi-Fi the password is what keeps others out. Over Bluetooth
     the password goes to the phone that asks for the service; whether WICOME passes that request only from paired phones is not checked yet.
4. Open the Android Auto page in iDrive.

---

## 5. Car-Tested Results (BMW F11 NBT + Mercusys MA30N)

- 5 GHz AP up in ~6 s (`channel 36`, `HT40, 2x2, WMM`, WPA2-PSK CCMP, DHCP `192.168.105.10`).
- Live 1280×720 H.264 projection on iDrive (`decode 0.8 ms`, `0 errors`), 48 kHz F3 audio, iDrive controller, and HUD turn-by-turn navigation with zero disconnects.
