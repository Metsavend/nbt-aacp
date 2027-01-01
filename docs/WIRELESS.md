# Wireless CarPlay and Android Auto

<!-- SPDX-License-Identifier: GPL-3.0-only -->

CarPlay and Android Auto without a cable, over Wi-Fi made in the car. This page is the guide: what to buy, how to set it
up, what to do when it doesn't connect. How it works inside is in [WIRELESS-LOCAL-WIFI.md](WIRELESS-LOCAL-WIFI.md).

**In short:** buy one of the [seven adapters that work](#what-to-buy), plug it into the car's USB port, pair the phone over
Bluetooth, tick it in Settings > Connections > Wireless.

- [What to buy](#what-to-buy): the adapters that work, and those that don't
- [Setting it up](#setting-it-up)
- [If it doesn't connect](#if-it-doesnt-connect)
- [Without an adapter: the head unit's own Wi-Fi](#without-an-adapter-the-head-units-own-wi-fi)
- [Wired-to-wireless adapters](#wired-to-wireless-adapters) (Carlinkit, Ottocast, E-Boda, …)

## What to buy

### ✅ These seven work

The plug-in brings its own driver for them and knows them by their USB ID, not by their name.

| Adapter | USB ID | Chip | Wi-Fi speed here | Used in cars for |
|---|---|---|---|---|
| **TP-Link Archer T3U** (AC1300) | `2357:012d` | RTL8812BU | up to 300 Mbit/s | CarPlay: F10, F11, F22. Android Auto: F10, F11, F25 |
| **TP-Link Archer T3U Nano** (AC1300) | `2357:012e` | RTL8812BU | up to 300 Mbit/s | CarPlay: F15, F25, F30, F31. Android Auto: F34 |
| **Mercusys MA30N** (AC1300 Nano) | `2c4e:010a` | RTL8812BU | up to 300 Mbit/s | CarPlay: F10, F33. Android Auto: F06, F10, F11, F34 |
| **No-name sticks with an RTL8812BU** | `0bda:b812` | RTL8812BU | up to 300 Mbit/s | CarPlay: a 528 |
| **TP-Link Archer T2U Nano** (AC600) | `2357:011e` | RTL8821AU | up to 72 Mbit/s | CarPlay: F10, F11, F15, F16, F30, F31. Android Auto: F10, F11, F56 |
| **TP-Link Archer T2U v3** (AC600) | `2357:011f` | RTL8821AU | up to 72 Mbit/s | CarPlay: F32. Android Auto: F25 |
| **TP-Link Archer T2U Plus** (AC600) | `2357:0120` | RTL8821AU | up to 72 Mbit/s | CarPlay: F10, F32 |

- **Which one?** Buying new, take one of the first three: more speed in reserve. The picture and sound need about 5 Mbit/s, so
  the T2U Nano is enough too, and most people here use it. A Nano hardly sticks out of the port.
- All seven are for CarPlay and Android Auto alike, on 5 GHz.

### ❌ These don't

| Adapter | USB ID | Why |
|---|---|---|
| TP-Link Archer **T2U**, **T3U Plus** and others with a similar name | others | Not recognised, even when the chip is the same |
| TP-Link **TX10UB Nano** | | RTL8851BU: no driver |
| TP-Link **Archer T600UB Nano** | | RTL8821CU: no driver |
| TP-Link **TL-WN823N** v2 / v3 | `2357:0109` | RTL8192EU, 2.4 GHz: being tried in [#237](https://github.com/valinet/nbt-aacp/pull/237), in no release |
| TP-Link **TX1U**, cheap 2.4 GHz "b/g/n" sticks | | No driver |

A wrong adapter does no harm, it just isn't used.

### Check yours first

Plug it into a Windows PC: Device Manager → the adapter → Properties → Details → **Hardware Ids**. It has to show one of the seven
IDs, written like `USB\VID_2357&PID_012D`. The name on the box isn't enough: makers change the chip inside a model without
changing its name.

You have another one with an RTL8812BU or RTL8821AU? Post its USB ID in
[Discussions](https://github.com/valinet/nbt-aacp/discussions): it may only need its ID added.

## Setting it up

You need the plug-in installed ([README](../README.md#install)), version `2026.12.24.150` or newer: the releases before don't know
any adapter. The T2U v3 and the T2U Plus need `2026.12.26.166` or newer. **Settings** → **System** → **About**
shows which one you have. The head unit needs no coding for this (`BTAS_IAP` is no longer needed).

1. **Plug the adapter into the car's USB port**, the one you'd use for the phone, and leave it there.
2. **Pair the phone** with the car's Bluetooth in iDrive, as for calls. Leave Bluetooth and Wi-Fi on in the phone.
3. **Tick the phone.** Hold <kbd>BACK</kbd>, press <kbd>OPTION</kbd>, then **Settings** → **Connections** → **Wireless (uses
   Bluetooth and Wi-Fi)**. A phone that isn't ticked is left alone.
4. **Wait** about half a minute. The phone gets the network's name and password over Bluetooth and joins by itself; you don't choose
   the network by hand. If it asks whether to use CarPlay or Android Auto with the car, say yes.

From then on it connects by itself when you start the car. Several phones can be ticked, iPhones and Android phones
together: the one that comes first is used.

Good to know:
- A phone on a cable always goes first: with a USB hub you can plug one in and it takes over.
- The network is called `BMW` and five characters, like the car's Bluetooth name. It has no internet: the phone keeps
  using its mobile data.
- To stop using wireless, untick the phone in the same place.

## If it doesn't connect

Hold <kbd>BACK</kbd> without a session running: the page says what it's waiting for.

| It says | Do this |
|---|---|
| Wireless: waiting for the Wi-Fi stick | The adapter isn't recognised, or is still starting (a few seconds). Check its USB ID ([What to buy](#what-to-buy)), then unplug it and plug it in again. |
| Wireless: waiting for a phone over Bluetooth | The Wi-Fi is up. Check that the phone is connected to the car's Bluetooth and ticked in Connections → Wireless. If it is and nothing happens, delete the pairing on both sides, the car in the phone and the phone in iDrive's Bluetooth list, and pair them again. |
| Nothing about wireless | No phone is ticked in Connections → Wireless, a phone is on the cable, or the version is [too old](#setting-it-up). |

- **Your phone isn't in the Wireless list:** pair it with the car in iDrive first, then open the list again.
- **It connects but stutters, and there is no adapter:** the car probably has no Wi-Fi antenna. Use an adapter.
- **It drops when you walk away:** that's normal. The session ends about 14 seconds after the phone is out of range and
  starts again when you're back.
- **Still stuck?** Click **Save diagnostic logs** in the installer before you switch the car off, and attach the zip to a
  [bug report](https://github.com/valinet/nbt-aacp/discussions/new?category=bug-reports). `wifi.log` in it names the adapter
  (`RTL8812BU found, started in ... s`), `btlink.log` has the Bluetooth part.

## Without an adapter: the head unit's own Wi-Fi

With no adapter plugged in, the NBT's own Wi-Fi module is used by itself. It is slower (2.4 GHz) and needs a Wi-Fi antenna on the
head unit: without one the signal at the seat is too weak. Not every NBT has the socket for it. With an antenna, wireless
CarPlay and wireless Android Auto have both worked this way (the last one: a Z Flip7 in a 2014 F32, pajerm,
[#249](https://github.com/valinet/nbt-aacp/issues/249#issuecomment-8216025828)).

A third way, for CarPlay only, is a bridge board with some Linux on it, a Radxa ZERO 3W or a Raspberry Pi 3 A+:
[WIRELESS-BRIDGE.md](WIRELESS-BRIDGE.md).

## Wired-to-wireless adapters

Boxes such as Carlinkit "wired to wireless", Ottocast, Keetec or E-Boda plug into the car's USB port and pretend to be a phone on
the cable.

| | On the NBT | Reported |
|---|---|---|
| **CarPlay** | ❌ None of them | They need a USB role switch the NBT can't do ([why](#carplay-does-not-work)) |
| **Android Auto** | 🟡 Some | ✅ AAWireless Nano (an F06), E-Boda AA30, Zouhoe, Spedal 2-in-1 CL322M (two weeks in an F82). Motorola MA2: ✅ with one Android 13 phone, ❌ with one Android 17 phone. ❌ Keetec Mini Cube (stays in CarPlay mode) |

**Spedal 2-in-1** (sold as "Spedal 2026 2-in-1 Wireless CarPlay & Android Auto Adapter", model CL322M): two weeks without
problems in an F82 (@Deadlesszombie). It isn't one of the Wi-Fi sticks: it connects to the phone over Wi-Fi by itself, and the
car sees a phone on the cable, so use the wired setting. On USB it is `18d1:4ee1` (revision 1001), the same ID as the E-Boda AA30.

The rest of this section is for the curious. Tried on 2026-11-24 in the developer's car (F30). Towards the phone these boxes are a
wireless head unit (Bluetooth, own 5 GHz Wi-Fi access point). They do not pass the session through unchanged: each side
has its own encryption.

### Android Auto: works

Tested with the **E-Boda AA30** (2-in-1, about 18 euro). On USB it appears as `18d1:4ee1` "CarPlayBox"; our switch to
accessory mode works and it comes back as `18d1:2d00`, like a phone. Points found on the way:

- **Expired certificate.** The adapter uses two Android Auto certificates, both signed by Google Automotive Link:
  `O=CarService, OU=53`, expired 2022-08-24, for its own screen, and `O=CarService`, valid until 2027-02-17, for the
  phone behind it. Our TLS check refused the expired one ("Certificate verification failed", flags 0x1), the session
  ended and the adapter dropped back. Now the car accepts any phone certificate: the certificate is still logged
  (`[TLS] depth ...` in `capture-N.log`), a failed check only adds "not verified (flags ...), accepted"
  (`src/android_auto/aa_cryptor_mbedtls.cpp`).
- **Its own screen.** Without a phone connected the adapter runs an Android Auto session of its own: a pink screen
  with instructions on how to connect. When the phone connects (or the wireless link to it drops), the adapter leaves
  USB and comes back, then shows the phone (or its own screen again).
- **No USB resets for it.** After a failed session the service resets the phone's USB port (three times, then
  "Reconnect the phone"). That only got in the adapter's way while it connected the phone. Now the reset is skipped
  when the session's device left by itself: gone, back in normal mode or at another address
  (`[native] the device reconnected by itself after session N: no USB reset` in `native.log`). A phone that still
  sits in accessory mode after a failed session is reset as before.
- **Link drops.** Sometimes all data from the adapter stops after a few seconds, the phone's ping messages included
  ("No data from phone for 15 s"): the wireless link between phone and adapter dropped, the adapter shows its own
  screen and reconnects. That is on the phone / adapter side; usual remedies: no battery optimisation for Android
  Auto on the phone, the phone not hopping to another Wi-Fi, the adapter on 5 GHz and up to date.
- From replugging to the picture it is almost as fast as with a cable when the phone connects at once.

The adapter was only borrowed for these tests: it is not used daily and no longer in the developer's possession, so
no further testing with it is possible here. Patches that make its operation smoother are welcome.

### CarPlay: does not work

The same adapter presents itself to the car as an iPhone (`05ac:12a8`, the four USB configurations of a real iPhone).
It accepts our CarPlay request (vendor request 0x52) and reconnects, but with the same four configurations: no
multiplexor + NCM configuration, so `nbt_carplay` stops at "no CarPlay configuration after the request".

Such adapters are built for factory head units, which use the USB role switch: the car asks the iPhone (or the
adapter) to become the USB host and turns its own port into a USB device. The NBT cannot do that (as far as could be
found out):

- `io-usb` runs only the EHCI and OHCI host controllers of the ST ConneXt companion chip (STA2X11, `104a:cc00` and
  `104a:cc01`); the front USB port is root port 1 of the EHCI controller, next to the internal telematics box.
- The chip also has a USB OTG controller (`104a:cc02`, `pci -v` bus 3 function 3), but nothing uses it (its interrupts
  are off), its port most likely has pins of its own, and there is no public documentation and no QNX driver for it.

So a role switch would mean board rework plus a device-mode driver written blind. Our wired CarPlay instead uses the
route where the iPhone stays the USB device ([CARPLAY.md](CARPLAY.md)); these adapters do not offer it.

The adapters contain an Apple authentication chip of their own: towards the iPhone they are the accessory that is
checked. Towards the car they are the "iPhone", which checks nothing.

## CarPlay receiver dongles for Android head units

Dongles such as the Carlinkit / Autokit **CPC200-CCPA** are complete CarPlay and Android Auto receivers (own Apple
chip, Bluetooth, 5 GHz Wi-Fi, wired and wireless) for head units whose USB port is host only, as the NBT's. To the
head unit they are a USB device with their own simple protocol for the picture (H.264), the sound and the input; LIVI
used them in its earlier versions, its code implements the protocol. On the NBT a program for that protocol would feed
`nbt_decoder` and the existing sound, microphone and controller paths. Not started, and hardly needed now that a Wi-Fi
stick does it.

## Logs

- `/fs/ram3/nbt-aa-native/native.log`: the service (sessions, USB resets, "reconnected by itself"), since 2026-11-24;
  also in the installer's diagnostic zip.
- `/fs/ram3/nbt-aa-native/wifi.log`: the stick or the own Wi-Fi module; `btlink.log`: the phones over Bluetooth.
- `/fs/ram3/nbt-aa-native/capture-N.log`: each Android Auto session, with the phone's certificate (`[TLS] depth 0`).
- `/fs/ram3/nbt-aa-native/switch.log`: the last switch to accessory mode (`AOA_PROTOCOL_OK identity=...`).
- `/fs/ram3/nbt-aa-native/carplay-N.log`: each CarPlay attempt, with the USB configurations seen.
