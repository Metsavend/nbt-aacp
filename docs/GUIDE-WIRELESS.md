# Wireless Android Auto & Wireless CarPlay Setup

This build supports **native wireless projection** directly on the BMW NBT without any external CarPlay/AA box or bridge board.

## 1. Supported Wi-Fi Hardware

Choose **one** of these options:

| Option | USB ID / Hardware | Notes |
| --- | --- | --- |
| **TP-Link Archer T2U Nano (AC600)** *(Recommended)* | `2357:011e` | Compact 5 GHz USB stick. Plug into the car's USB port. Car-tested with both Wireless AA & Wireless CarPlay. |
| **TP-Link Archer T3U (AC1300)** | `2357:012d` | 5 GHz USB stick (RTL8812BU). Plug into the car's USB port. |
| **TP-Link Archer T3U Nano (AC1300)** | `2357:012e` | Compact 5 GHz USB stick (RTL8812BU, same driver/firmware as T3U). Car-tested on F15 NBT. |
| **Mercusys MA30N (AC1300 Nano)** | `2c4e:010a` | Compact 5 GHz USB stick (RTL8812BU). |
| **NBT Onboard Wi-Fi (No Stick)** | Head unit's own Marvell 8688 module | Off by default. Enable in **Settings → Features → Wireless: use the head unit's own Wi-Fi**. **Requires an external Wi-Fi antenna** connected to the NBT (without the antenna, 2.4 GHz signal is weak and laggy). |

> **Important:** Other USB Wi-Fi sticks (including **TP-Link Archer T2U Plus** or random RTL/Mediatek dongles) are **not supported**. Only USB IDs `2357:011e`, `2357:012d`, `2357:012e`, and `2c4e:010a` are recognized.

---

## 2. Wireless Android Auto (Zero-Config Auto-Connect)

This build includes automatic Bluetooth RFCOMM triggering (`4de17a00-52cb-11e6-bdf4-0800200c9a66`), so you do **not** need Android Auto's developer "Head Unit Server" mode.

### Setup Steps
1. Pair your Android phone with your BMW's Bluetooth normally via iDrive (**Telephone / Media**).
2. Plug in your **TP-Link Archer T2U Nano / T3U** (or enable onboard Wi-Fi if you have the antenna).
3. On iDrive, hold **BACK**, press **OPTION → Settings → Features**:
   - Tick **Wireless: Android Auto instead of CarPlay**.
   - Reboot the head unit if you just changed this setting.
4. On your Android phone, make sure **Wireless Android Auto** is enabled in Android Auto settings.
5. Wait ~10–15 seconds after entering the car — the phone automatically receives the Wi-Fi credentials over Bluetooth, joins the car's 5 GHz Wi-Fi AP, and launches **Android Auto** hands-free!

---

## 3. Wireless Apple CarPlay

### Required Coding (One-Time)
Wireless CarPlay requires **one** coding parameter on `HU_NBT` (use BimmerCode Expert Mode or E-Sys):
- **`BTAS_IAP = aktiv`**

> **Quick check:** Play music from your iPhone over BMW Bluetooth. If iDrive shows **no album art**, `BTAS_IAP` is probably off.

### Setup Steps
1. Code **`BTAS_IAP = aktiv`** on `HU_NBT` and let the head unit reboot.
2. On your iPhone: **Settings → Bluetooth → Forget This Device** for your BMW.
3. Re-pair the iPhone **from iDrive** (this step is critical after coding `BTAS_IAP`).
4. Plug in your **T2U Nano / T3U** (or tick **Wireless: use the head unit's own Wi-Fi** in **Settings → Features**).
5. Make sure **Wireless: Android Auto instead of CarPlay** is **unticked**.
6. Your iPhone will pop up a prompt asking whether to **Use CarPlay** wirelessly — tap **Yes**. After that, it connects automatically every drive.

> **iPhone 17 / latest iOS tip:** If a brand-new iPhone refuses to start CarPlay over USB or wireless, also make sure your BMW NBT Media firmware (`UPD`) is up to date and check that no iOS beta / accessory-security lock is blocking the connection.

---

## 4. Sharing a Car Between Android & iPhone

Wireless mode runs **either** CarPlay **or** Android Auto at a time (toggled in **Settings → Features → Wireless: Android Auto instead of CarPlay**).

- **Wired always takes priority over wireless:** If you plug a phone into the USB port with a data cable, the wired phone connects immediately.
- **Simple two-phone setup:** Leave wireless enabled for whichever phone drives the car most, and use a USB cable for the second phone (or use the NBT's onboard Wi-Fi with an antenna so the USB port stays free).
