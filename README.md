# NBT CarPlay / Android Auto (Metsavend 3D HUD Fork)

[![Website](https://img.shields.io/badge/Website-nbt.metsavend.ee-1c69d4?style=for-the-badge&logo=googlechrome&logoColor=white)](https://nbt.metsavend.ee)
[![Buy Me a Coffee](https://img.shields.io/badge/Support-Buy%20Me%20a%20Coffee-ff7a18?style=for-the-badge&logo=paypal&logoColor=white)](https://paypal.me/RainerTok)

> **Community Hub, Downloads, BMW NBT Manager (Android APK) & Live Gallery:** **[https://nbt.metsavend.ee](https://nbt.metsavend.ee)**
> All software is 100% free & open-source (fork of [valinet/nbt-aacp](https://github.com/valinet/nbt-aacp)).

[![Latest release](https://img.shields.io/github/v/release/Metsavend/nbt-aacp?label=fork%20release)](https://github.com/Metsavend/nbt-aacp/releases/latest)
[![Upstream release](https://img.shields.io/github/v/release/valinet/nbt-aacp?label=upstream)](https://github.com/valinet/nbt-aacp/releases/latest)

### 5-Style 3D Windscreen HUD & 6WB/6WA Cluster (Live Switchable)

<img src="docs/images/hud-6wb-5styles.jpg" width="900" alt="Real BMW 6WB Cluster & Colour HUD Firmware — Classic BMW, Modern 3D, Street 3D, Sport Hollow, Minimal Bold">

*Real BMW 6WB cluster & colour HUD firmware running all 5 navigation styles live (with rounded BMW/DIN speed & camera badges).*

---

<div align="center">

<h1><img src="docs/images/hero.jpg" width="100%" alt="NBT CarPlay / Android Auto: CarPlay and Android Auto on the original BMW NBT head unit, wireless or on the cable, with the instrument cluster and the head-up display"></h1>

[![Release](https://img.shields.io/github/v/release/valinet/nbt-aacp?label=release&color=0a84ff)](https://github.com/valinet/nbt-aacp/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/valinet/nbt-aacp/total?label=downloads&color=2ea44f)](https://github.com/valinet/nbt-aacp/releases)
[![Head unit](https://img.shields.io/badge/head%20unit-NBT%20(iDrive%204)-8e5cf7)](#compatibility)
[![Licence](https://img.shields.io/badge/licence-PolyForm%20NC%20%7C%20GPL--3.0-5b7083)](#credits-and-license)

[![Does it work in my car?](https://img.shields.io/badge/Does%20it%20work%20in%20my%20car%3F-0a84ff?style=for-the-badge)](#compatibility)
[![Install](https://img.shields.io/badge/Install-2ea44f?style=for-the-badge)](#install)
[![Wi-Fi adapters](https://img.shields.io/badge/Wi--Fi%20adapters-0b7f96?style=for-the-badge)](#wi-fi-adapters)
[![Troubleshooting](https://img.shields.io/badge/Troubleshooting-d07f00?style=for-the-badge)](#troubleshooting)
[![Report a problem](https://img.shields.io/badge/Report%20a%20problem-cf222e?style=for-the-badge)](../../discussions/new?category=bug-reports)
[![Wall of fame](https://img.shields.io/badge/Wall%20of%20fame-c98500?style=for-the-badge)](#wall-of-fame)

**CarPlay and Android Auto on the original BMW NBT head unit (iDrive 4).**<br>
Plug the phone in, or leave it in your pocket. Nothing is added to the dashboard, and iDrive stays as it was.

</div>

> [!IMPORTANT]
> An unofficial hobby project, free, with all of its code here. Installing it changes your head unit and can leave it
> unusable. You do so **at your own risk**: read the [disclaimer](#disclaimer-and-limitation-of-liability) first.

<a name="features"></a>
## <img src="docs/images/icons/phone.svg" width="28" align="top" alt=""> What you get

<table>
<tr>
<td width="50%" valign="top"><img src="docs/images/icons/phone.svg" width="30" align="middle" alt="">&nbsp;&nbsp;<b>iPhone and Android</b><br>CarPlay and Android Auto, full screen, split screen or for the round MINI display, up to 60 fps. Maps go dark with the headlights.</td>
<td width="50%" valign="top"><img src="docs/images/icons/wifi.svg" width="30" align="middle" alt="">&nbsp;&nbsp;<b>Wireless or cable</b><br>Wireless needs a small Wi-Fi stick in the car's USB port. <a href="#wi-fi-adapters">Which one to buy</a></td>
</tr>
<tr>
<td valign="top"><img src="docs/images/icons/controller.svg" width="30" align="middle" alt="">&nbsp;&nbsp;<b>Worked with iDrive</b><br>The controller moves around the phone's screen. On iDrive Touch you can also swipe on the pad. Hold the voice button for Siri or Google.</td>
<td valign="top"><img src="docs/images/icons/sound.svg" width="30" align="middle" alt="">&nbsp;&nbsp;<b>The car's own sound</b><br>Music, navigation voice and CarPlay calls through the car's speakers and microphone, with the steering wheel's buttons.</td>
</tr>
<tr>
<td valign="top"><img src="docs/images/icons/cluster.svg" width="30" align="middle" alt="">&nbsp;&nbsp;<b>Instrument cluster</b><br>Turn arrow, distance, street and lanes, on the 6WA-extended, the 6WA-full and the 6WB. Calls, favourites and, on CarPlay, the songs coming up as a list. <a href="#clusters">Which one do I have?</a></td>
<td valign="top"><img src="docs/images/icons/hud.svg" width="30" align="middle" alt="">&nbsp;&nbsp;<b>Head-up display</b><br>The same in the HUD, on most 6WA cars and on a 6WB by itself. <a href="docs/CLUSTER-GUIDANCE.md">What each one shows</a></td>
</tr>
<tr>
<td valign="top"><img src="docs/images/icons/camera.svg" width="30" align="middle" alt="">&nbsp;&nbsp;<b>Makes room for reversing</b><br>Steps aside for the camera and the parking view, and comes back after.</td>
<td valign="top"><img src="docs/images/icons/slots.svg" width="30" align="middle" alt="">&nbsp;&nbsp;<b>A way back</b><br>An update goes next to the old version. If it doesn't start properly, the head unit goes back to the old one.</td>
</tr>
</table>

<table>
<tr>
<td width="50%"><img src="docs/images/cluster-night.jpg" width="100%" alt="Instrument cluster at night: turn arrow, distance and lanes in red"></td>
<td width="50%"><img src="docs/images/hud-night.jpg" width="100%" alt="Head-up display at night: a roundabout with its exit and the distance"></td>
</tr>
<tr>
<td align="center">Turn, distance and lanes behind the wheel</td>
<td align="center">A roundabout in the head-up display</td>
</tr>
</table>

Turn arrows come from **Apple Maps, Google Maps, Waze, Yandex and Amap** on CarPlay, and from **Google Maps and Waze** on Android Auto.

<a name="compatibility"></a>
## <img src="docs/images/icons/check.svg" width="28" align="top" alt=""> Does it work in my car?

<table>
<tr>
<td width="56%" valign="top">

**Look it up in one minute, in the car:**

1. Press <kbd>MENU</kbd> → **Navigation**.
2. Press <kbd>OPTION</kbd>, scroll down, open **Navigation system version**.
3. The map's name contains **NEXT** and the last line starts with **NBT\_**? Then you have the right head unit.
4. The two digits after the letter are the year. `NBT_O16255A` is from **2016**: look it up below.

</td>
<td width="44%"><img src="docs/images/nbt-version.jpg" width="100%" alt="The version page in iDrive: Road Map EUROPE EAST Next 2022-1, NBT_O16255A"></td>
</tr>
</table>

| Your NBT is from | Works? | Good to know | Versions seen |
|:---:|:---:|---|---|
| **2016** | ![works](https://img.shields.io/badge/works-2ea44f?style=flat-square) | | M16044A, N16094A, O16255A |
| **2015** | ![works](https://img.shields.io/badge/works-2ea44f?style=flat-square) | | K15072A, L15181A, L15184A, L15325B, M15392A |
| **2014** | ![works](https://img.shields.io/badge/works-2ea44f?style=flat-square) | One X5 F15 (I14275A) has no music so far | G14024I, H14163B, H14174A, H14202A, I14275A, I14375A, I14472A, L14275A, L14472A |
| **2013** | ![works](https://img.shields.io/badge/works-2ea44f?style=flat-square) | 2026.12.25.154 and older need [one setting](#troubleshooting) for music, newer builds nothing | B13185A, B13222A, B13322A |
| **2012** | ![update it](https://img.shields.io/badge/update%20it-d29922?style=flat-square) | **No music** until the NBT gets newer BMW software: [which one, and how](#nbt-2012) | A12201I, C12341I, D12473I, D12505I |
| Alpine units | ![works](https://img.shields.io/badge/works-2ea44f?style=flat-square) | Two owners so far | ALB095, ALB1166, N135675 |
| Another iDrive | ![no](https://img.shields.io/badge/no-cf222e?style=flat-square) | CIC (iDrive 3), NBT Evo (iDrive 5 and 6), EntryNav and everything newer | |

**Seen working in:** F01, F02, F06, F07, F10, F11, F12, F13, F15, F16, F18, F20, F22, F25, F26, F30, F31, F32, F33, F34, F35,
F36, F45, F80, F82, F85, the i3 (I01), the i8 (I12), the MINI F56, and an E92 that got an NBT later. Yours isn't in the list? With the original NBT it most likely works too.

**Australian and Hong Kong cars** black out apps outside Park. The plug-in has itself left out of that since 2026.12.27.174, there is nothing to set.
Owners in Australia and Hong Kong confirm it ([discussion 15](../../discussions/15), [discussion 320](../../discussions/320)).

[![All 230 owner reports](https://img.shields.io/badge/All%20230%20owner%20reports-0a84ff?style=for-the-badge)](docs/COMPATIBILITY.md)
[![Add yours](https://img.shields.io/badge/Add%20yours-2ea44f?style=for-the-badge)](../../discussions/new?category=compatibility-reports)

<a name="nbt-2012"></a>
### Your NBT software is from 2012? Update it first

That's `NBT_A12…`, `NBT_C12…` and `NBT_D12…`. Picture, calls, Siri and the navigation voice work on it, **music doesn't**, and no setting
changes that. The source the plug-in plays music through only came with BMW's software of 2013.

Your NBT itself is fine. BMW has newer software for the same unit, and [cars built in 2012 that run it](docs/COMPATIBILITY.md#nbt-software-of-2012)
play music like any other.

| Your car | Update to |
|---|---|
| 5, 6 and 7 Series (F01, F02, F06, F07, F10, F11, F12, F13, F18) | **NBT_O16255A** |
| 1 and 3 Series (F20, F21, F30, F31, F35) | **NBT_L15184A** |

These are the newest BMW lists for them. Music starts with `NBT_B13185A` from 2013, but if you update anyway, take the newest.

- **Who does it:** a BMW dealer, or a coder who flashes head units with E-Sys. Plan about two hours, the flash itself
  took two owners 20 to 36 minutes. [What they did](docs/COMPATIBILITY.md#nbt-software-of-2012).
- **It's a real flash, not a USB update.** The car needs a strong power supply the whole time. If it breaks off halfway, the NBT can be dead. Don't
  make it the first thing you ever flash.
- **Afterwards** plan on the coding and the plug-in again, and maybe SSH access. One owner still had the old maps and had to set the coding again.
  Nobody has told us about the map code yet, so ask.

<a name="clusters"></a>
### Which cluster do I have?

The same model can have different ones, so go by the picture, not by the car. These are the names we use everywhere here:

<table>
<tr>
<td width="50%"><img src="docs/images/cluster-type-basic.jpg" width="100%" alt="Basic cluster of a BMW: a small screen low between the dials"></td>
<td width="50%"><img src="docs/images/cluster-type-6wa-extended.jpg" width="100%" alt="6WA-extended: the screen is in the right half, under the rev counter, with a turn arrow and 200 m"></td>
</tr>
<tr>
<td valign="top"><b>Basic</b><br>A small screen low between the dials. In a MINI it sits <a href="docs/images/cluster-type-basic-mini.jpg">in the speedometer</a>. Calls, contacts and the song on its one line, no turn arrows from the phone yet.</td>
<td valign="top"><b>6WA-extended</b><br>The screen is in the right half, under the rev counter. Seen in the F30, F31, F32, F33, F34, F36 and F82.</td>
</tr>
<tr>
<td><img src="docs/images/cluster-type-6wa-full.jpg" width="100%" alt="6WA-full: the screen goes all the way across under both dials, with a turn arrow in the middle"></td>
<td><img src="docs/images/cluster-type-6wb.jpg" width="100%" alt="6WB: the whole cluster is one screen, with the turn arrow between the dials"></td>
</tr>
<tr>
<td valign="top"><b>6WA-full</b><br>The screen goes all the way across, under both dials. Seen in the F07, F10, F11, F15 and F25.</td>
<td valign="top"><b>6WB</b><br>The whole cluster is one screen, the dials and needles too. Seen in the F02, F06, F07, F10, F11, F12, F13 and F16.</td>
</tr>
</table>

6WA and 6WB are BMW's option codes. A head-up display is extra and doesn't change the name. Still not sure?
[What the log says](docs/CLUSTER-GUIDANCE.md#what-it-finds-out-by-itself).

<sub>Photos: [stanislavnastasiu-dev](https://github.com/stanislavnastasiu-dev) (basic), [kaiserdj](https://github.com/kaiserdj) (basic, MINI), [logisk](https://github.com/logisk) (6WA-extended), [tofandao-stack](https://github.com/tofandao-stack) (6WA-full), [BH5HDJ](https://github.com/BH5HDJ) (6WB).</sub>

<a name="wi-fi-adapters"></a>
## <img src="docs/images/icons/wifi.svg" width="28" align="top" alt=""> Wi-Fi adapters

Only for wireless. With a cable, skip this.

### Buy one of these seven

| Works? | Adapter | USB ID | |
|:---:|---|:---:|---|
| ![works](https://img.shields.io/badge/works-2ea44f?style=flat-square) | **TP-Link Archer T3U** | `2357:012d` | Fast |
| ![works](https://img.shields.io/badge/works-2ea44f?style=flat-square) | **TP-Link Archer T3U Nano** | `2357:012e` | Fast and tiny |
| ![works](https://img.shields.io/badge/works-2ea44f?style=flat-square) | **Mercusys MA30N** | `2c4e:010a` | Fast and tiny |
| ![works](https://img.shields.io/badge/works-2ea44f?style=flat-square) | **No-name sticks with an RTL8812BU** | `0bda:b812` | Fast, check the USB ID: they come with other chips too |
| ![works](https://img.shields.io/badge/works-2ea44f?style=flat-square) | **TP-Link Archer T2U Nano** | `2357:011e` | Slower but enough, tiny, the one most people here use |
| ![works](https://img.shields.io/badge/works-2ea44f?style=flat-square) | **TP-Link Archer T2U v3** | `2357:011f` | The same chip as the T2U Nano |
| ![works](https://img.shields.io/badge/works-2ea44f?style=flat-square) | **TP-Link Archer T2U Plus** | `2357:0120` | The same chip as the T2U Nano, with an antenna |

All seven do CarPlay and Android Auto. Plug it into the car's USB port and leave it there. No driver to install.

### Don't buy these

| Works? | Adapter | Why |
|:---:|---|---|
| ![no](https://img.shields.io/badge/no-cf222e?style=flat-square) | TP-Link Archer **T2U**, **T3U Plus** | They only look alike: another USB ID, not recognised |
| ![no](https://img.shields.io/badge/no-cf222e?style=flat-square) | TP-Link **TX10UB Nano**, **T600UB Nano**, **TL-WN823N**, **TX1U** | Another chip, no driver. The TL-WN823N is [being tried](../../pull/237) |
| ![no](https://img.shields.io/badge/no-cf222e?style=flat-square) | Cheap 2.4 GHz "b/g/n" sticks | Another chip, no driver |
| ![no](https://img.shields.io/badge/no-cf222e?style=flat-square) | Carlinkit, Ottocast, Keetec and other **"wireless CarPlay" boxes** | CarPlay can't work through them on an NBT. [Some work for Android Auto](docs/WIRELESS.md#wired-to-wireless-adapters) |

> [!TIP]
> **Not sure which one you have?** Makers change the chip without changing the name. Plug it into a Windows PC: Device Manager →
> the adapter → Properties → Details → **Hardware Ids**. It has to show one of the seven IDs, for example `USB\VID_2357&PID_012D`.

**No adapter at all?** Then the NBT's own Wi-Fi is used. It needs the car's Wi-Fi antenna, which many cars don't have, and is
slower. Setting it up, and what to do when it doesn't connect: **[docs/WIRELESS.md](docs/WIRELESS.md)**.

<a name="install"></a>
## <img src="docs/images/icons/install.svg" width="28" align="top" alt=""> Install

> [!WARNING]
> Experimental software that modifies the vehicle's head unit. It may cause an inoperable head unit, unexpected
> restarts, or loss of camera, parking assistance and other functions. Read the
> [disclaimer](#disclaimer-and-limitation-of-liability) and the [known limitations](#known-limitations) first.

> [!NOTE]
> **Your antivirus may call the Windows installer a trojan and delete it.** We take it for a false alarm: older releases that used to
> be fine are hit now too. Leave your antivirus on and use the [Python version](installer/README.md#without-the-app-windows-macos-linux),
> the same installer as plain text. [What we know, and how to check your download](docs/TROUBLESHOOTING.md#your-antivirus-says-the-installer-is-a-trojan).

**Pick your way.** Both end up the same. The newest builds are marked **Pre-release** on the
[Releases](../../releases) page: more fixes, tried in fewer cars.

| | [USB stick](#with-a-usb-stick) | [Network cable (SSH)](#over-the-network-cable-ssh) |
|---|:---:|:---:|
| **Laptop in the car** | No | Yes, with an ENET cable |
| **Any other tool or code** | None | None: the installer opens and closes SSH itself |
| **Shows errors as it installs** | No | Yes |
| **How tried it is** | New in 2026.12.24, over 20 owners so far | The usual way since the first release |

### Requirements (before you start)

- **The original NBT**: [check yours](#compatibility).
- **A Windows PC** for the installer. On a Mac or Linux use the
  [Python version](installer/README.md#without-the-app-windows-macos-linux).
- **Nothing else to buy or download.** Both ways need only our installer: no FeatureInstaller, no feature code, no HU Tool, no E-Sys.
- **REMOTE_HMI active in the HU_NBT coding**: many cars have it already. Not coded? Tick
  **Install with SRM (without REMOTE_HMI coding)** in the installer, then nothing has to be coded ([new too](docs/SRM.md)).
- **Leave TERMINAL_UI as it is.** It isn't needed, and switching it on turned the iDrive screen black in several cars until the old
  coding was put back.
- **A good, short USB data cable** for the phone, or [one of the seven adapters](#wi-fi-adapters).
- **For the USB stick way:** a stick you can erase (FAT32).
- **For the network way:** an ENET cable to the OBD port, and the installer from **2026.12.29.203 or newer**, for now under
  **Pre-release**: its **Open SSH** button unlocks the head unit. The one marked Latest (2026.12.25.154) doesn't have it yet.

### With a USB stick

1. **Download the installer** from [Releases](../../releases/latest) (the `-windows.zip`, up to 2026.12.29.199 the `.exe`), unpack it
   and start `NBT-AndroidAuto-Installer.exe` in it. [Your antivirus says it's a trojan?](docs/TROUBLESHOOTING.md#your-antivirus-says-the-installer-is-a-trojan)
2. Plug in the stick: the installer finds it by itself. Tick **Install with SRM** only if REMOTE_HMI isn't coded.
3. Click **Write USB update**. If the stick isn't FAT32 the installer asks first, and formatting erases everything on it. The stick
   now holds `UPD12345.BIN`.
4. In the car, plug it in and open <kbd>MENU</kbd> → **Settings** → **Software update**. iDrive then reports an error, such as
   "Operation currently not available": that's expected, the files are already on the head unit by then. If
   nothing is installed after the restart, do it the other way round: open that page first, then plug the stick in.
5. **Take the stick out and restart the head unit.** Lock the car, keep the key away from it and wait until the Start/Stop button
   and the light switch are dark, 10 to 30 minutes to be sure. Then turn the ignition on. With an ENET cable it's quicker: click
   **Reboot head unit** in the installer, that needs no SSH ([all ways to restart it](docs/TROUBLESHOOTING.md#restarting-the-head-unit)).
6. Go on with [After installing](#after-installing).

### Over the network cable (SSH)

1. **Download the installer** from [Releases](../../releases): the `-windows.zip` of 2026.12.29.203 or newer, and unpack it. With SSH
   open already, the one marked Latest is fine too.
2. **Connect the laptop** with the ENET cable and turn the ignition on. The car's battery should be well charged: if it's
   low, don't start.
3. **Start the installer** and choose **Network cable (SSH)**. After a few seconds it shows whether the car is connected and whether
   SSH is open.
4. **SSH closed? Click Open SSH.** The installer first saves on your PC how the head unit was, and says "SSH is open" only once
   the head unit really answers. The button is new (29 December):
   [write to us](../../discussions/new?category=bug-reports) if it stops with an error.
5. **Enter the root password.** It's the same on every NBT unless somebody changed it, and it's
   [on this page](docs/SSH-ACCESS-SERIAL.md#enabling-ssh), at the end of that part.

   The address and the port are found by themselves. **Advanced** has them, the user and the slot, if you ever need them.

6. **Click Install / Update** and wait a few minutes, until it asks whether to restart the head unit now: **Yes**. If it stops with
   an error, click it again: it carries on where it stopped ([all messages](docs/TROUBLESHOOTING.md#installer-messages)).
7. **Close SSH again** once CarPlay / Android Auto runs, if you like: the same button says **Close SSH** now and puts the head
   unit back as it was. For the next update over the cable you open it again.

### After installing

1. **Leave the ignition on for 2 minutes after the first start.** The new version checks itself, and a box at the bottom of
   the screen counts down: wait until it turns green. If it's cut short, that version isn't started again until you install it once more.
2. **Connect the phone**: on the cable, or paired with the car's Bluetooth for wireless.
3. **Tick it once.** Hold <kbd>BACK</kbd> to open the CarPlay / Android Auto screen, press <kbd>OPTION</kbd>, then
   **Settings** → **Connections** → **Wired** or **Wireless**, and tick your phone. A phone without the tick stays with
   iDrive, as before.
4. **Wait.** The first connection can take up to 3 minutes. On an iPhone tap **Trust** and enter your code. Later it takes 10
   to 30 seconds.

| | |
|---|---|
| **Updating** | The same way. Your settings stay. From a version before 2026.12.24 use the network cable, [the USB stick doesn't update those](../../discussions/426). Coming from 2026.12.14.48 or older, tick your phone once (step 3) |
| **Removing** | **Uninstall** in the installer, or **Settings** → **System** → **Uninstall** in the car. Then restart the head unit |
| **iDrive doesn't start properly?** | Let it restart. A new version that crashes in its first 2 minutes isn't started again, the one in the other slot is. Still stuck? **Uninstall** with the installer over the network cable, **Open SSH** first if it's closed. The stick with `disable_aacp.txt` from older guides **doesn't work**: the car hasn't mounted it yet when we look for it |

<a name="usage"></a>
## <img src="docs/images/icons/controller.svg" width="28" align="top" alt=""> Usage

**Hold <kbd>BACK</kbd>** on any iDrive screen, or open <kbd>MENU</kbd> → **Multimedia** → **CarPlay / Android Auto** (it takes
the place of BMW's Online Entertainment row). It also opens by itself the first time a phone connects after the car starts.

| While CarPlay / Android Auto is open | |
|---|---|
| <kbd>BACK</kbd>, hold | Goes back to the iDrive screen you came from |
| <kbd>BACK</kbd>, short press | Back inside the phone |
| <kbd>MENU</kbd> | iDrive's main menu (the phone keeps running), or the phone's home screen if you set it so |
| <kbd>MEDIA</kbd>, <kbd>TEL</kbd>, <kbd>NAV</kbd> | That iDrive screen, or the phone's app if you set it so |
| <kbd>OPTION</kbd> | The option panel with **Settings** |
| Controller: turn, tilt, push | Moves around the phone's screen |

On iDrive's own screens every button works as before. Without a phone, holding <kbd>BACK</kbd> shows the connection status.

### Settings

Hold <kbd>BACK</kbd> → press <kbd>OPTION</kbd> → **Settings**. The ones most people need:

| I want to … | Set this |
|---|---|
| choose which phones may connect | **Connections** → Wired or Wireless → tick them |
| stop an iPhone on the cable from dropping out | **Connections** → Wired → Limit supplied power for connected device |
| get music on NBT software of 2013 with 2026.12.25.154 or older | **Sound** → Playback method → Legacy (F6), then restart |
| swipe on the iDrive Touch controller | **Interaction** → Use controller touchpad in CarPlay / Android Auto |
| open the phone's apps with <kbd>MEDIA</kbd>, <kbd>TEL</kbd>, <kbd>NAV</kbd>, or its home screen with <kbd>MENU</kbd> | **Interaction** → Controller and steering wheel buttons |
| switch the arrows in the cluster and the HUD on or off | **Navigation** → Show directions in cluster / HUD |

[![Every setting explained](https://img.shields.io/badge/Every%20setting%20explained-5b7083?style=for-the-badge)](docs/SETTINGS.md)

<a name="troubleshooting"></a>
## <img src="docs/images/icons/help.svg" width="28" align="top" alt=""> Troubleshooting

| What happens | What to try |
|---|---|
| **The phone is plugged in or paired, but nothing starts** | Tick it in [Settings](#settings) → Connections. Wireless: [if it doesn't connect](docs/WIRELESS.md#if-it-doesnt-connect) |
| **CarPlay keeps dropping, or the Trust prompt disappears** | Nearly always the cable: a short, good one, straight into the car's USB port. Then tick **Limit supplied power** |
| **No music, but calls and navigation voice work** | Is your NBT software from 2012? [Update it](#nbt-2012). From 2013: install 2026.12.27.174 or newer. On older builds Sound → **Playback method** → **Legacy (F6)**, then restart |
| **The controller does nothing in CarPlay (NBT of 2012)** | [Install a newer build](docs/TROUBLESHOOTING.md#the-controller-does-nothing-nbt-of-2012), it works by itself there |
| **Nothing in Multimedia, and holding <kbd>BACK</kbd> does nothing** | It isn't running: [coding, restart, install again](docs/TROUBLESHOOTING.md#it-isnt-there-at-all) |
| **The head unit restarts when a side or parking camera opens** | Pre-releases before 2027.01.02.230 can do that. Install 2027.01.02.230 or newer, it should be fixed there |
| **No arrows in the cluster or the HUD** | Tick **Show directions in cluster / HUD** and start a route. Some 6WA cars [need one more file](docs/CLUSTER-GUIDANCE.md#options) |
| **No arrows, and the 6WB is a retrofit** | It's the coding of the retrofit, not the plug-in. [Set these two values](docs/TROUBLESHOOTING.md#retrofitted-6wb-no-arrows) before you report it |

<a name="installer-messages"></a>
[![All problems and installer messages](https://img.shields.io/badge/All%20problems%20and%20installer%20messages-d07f00?style=for-the-badge)](docs/TROUBLESHOOTING.md)

### Known limitations

- **NBT software of 2012:** no music from the phone. [Update it](#nbt-2012).
- **"Wireless CarPlay" boxes don't work:** they need a USB role switch the NBT can't do.
- **Rear-seat entertainment:** leave Playback method on Automatic. On Legacy (F6) the rear gets no sound from the phone, and one F02
  had no music in front either.
- **Calls** go through CarPlay itself, not the car's Bluetooth. If they don't work for you, set Connections →
  **Keep phone connected** to Always and restart.

<a name="reporting-problems"></a>
## <img src="docs/images/icons/report.svg" width="28" align="top" alt=""> Reporting problems

**Retrofitted 6WB without arrows?** Get the retrofit coded properly first: [two values, one in the head unit and one in the
cluster](docs/TROUBLESHOOTING.md#retrofitted-6wb-no-arrows). Until then the big arrows can't show, whatever the plug-in sends.

1. Click **Save diagnostic logs** in the installer, best before you switch the car off. After the head unit restarted by itself
   this matters most: the zip then also has what it kept of the restart.
2. Attach the zip to a [bug report](../../discussions/new?category=bug-reports). The form asks for the car, the NBT version and
   the phone.

Installed with a USB stick, without SSH? Tick System → Developer Options → **Enable SSH and SFTP on port 8000** in the car, then
choose **Network cable (SSH)** in the installer. The password is `admin`, and since 2027.01.01.227 the installer puts in the user `admin`
by itself. With an older one type it in under **Advanced**. It works in an F15.

<a name="documentation"></a>
## <img src="docs/images/icons/docs.svg" width="28" align="top" alt=""> Documentation

| Using it | |
|---|---|
| [Compatibility](docs/COMPATIBILITY.md) | Every owner's report, by car and NBT version |
| [Wireless](docs/WIRELESS.md) | Which adapter to buy, setting it up, when it doesn't connect |
| [Settings](docs/SETTINGS.md) | Every option in the car |
| [Troubleshooting](docs/TROUBLESHOOTING.md) | Problems and what fixes them, all messages of the installer |
| [Cluster and head-up display](docs/CLUSTER-GUIDANCE.md) | What each one shows, options |
| [Cluster lists](docs/CLUSTER-LISTS.md) | Calls, track and the overlay menu behind the wheel |
| [Installer](installer/README.md) | Both ways, the slots, the command line |
| [Installing without coding](docs/SRM.md) | SRM, and how the USB update works |
| [Port 8000](docs/REMOTE.md) | iDrive in a laptop's browser, SSH and SFTP |
| [Changelog](CHANGELOG.md) | What changed in each release |

<details>
<summary><b>How it works inside</b></summary>
<br>

| | |
|---|---|
| [docs/CARPLAY.md](docs/CARPLAY.md) | Wired CarPlay on the NBT: USB, the Apple chip, iAP2, AirPlay |
| [docs/WIRELESS-LOCAL-WIFI.md](docs/WIRELESS-LOCAL-WIFI.md) | The Wi-Fi adapters' drivers, the own Wi-Fi module, Bluetooth, `wifi.conf` |
| [docs/WIRELESS-ANDROID-AUTO.md](docs/WIRELESS-ANDROID-AUTO.md) | Wireless Android Auto |
| [docs/WIRELESS-BRIDGE.md](docs/WIRELESS-BRIDGE.md) | Wireless CarPlay through a Radxa ZERO 3W bridge board |
| [docs/DECODER.md](docs/DECODER.md) | Picture, settings files, hardware decoding, trip computer box |
| [docs/FORK-CHANGES.md](docs/FORK-CHANGES.md) | Controller, steering wheel, audio sources, microphone, iDrive page |
| [docs/ANDROID-AUTO.md](docs/ANDROID-AUTO.md) | Development log of the Android Auto USB and TLS bring-up |

</details>

<details>
<summary><b>Working on it</b></summary>
<br>

| | |
|---|---|
| [CONTRIBUTING.md](CONTRIBUTING.md) | How to contribute |
| [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md) | QNX 6.5 toolchain, building, working on the car |
| [docs/WORKFLOW.md](docs/WORKFLOW.md) | Everyday build, install and debug commands |
| [src/README.md](src/README.md) | Which program on the head unit comes from which source files |
| [docs/CAR_INPUTS.md](docs/CAR_INPUTS.md) | Values the code still needs from the car, and how to collect them |

Everything builds with one command and the QNX SDP 6.5.0 toolchain: `python scripts/build_all.py` (add `--install` to
put it on the car and reboot the head unit).

</details>

<a name="wall-of-fame"></a>
## <img src="docs/images/icons/trophy.svg" width="28" align="top" alt=""> Wall of fame

BMW owners who should have been asleep built this. **Thank you, all of you.** Everyone gets two halves: the real work,
taken from the commit history and the discussions, and the achievements, which are to be taken less seriously.

### 🏁 The main crew

<table>
<tr><td colspan="2"><a href="https://github.com/valinet"><img align="left" hspace="12" src="https://avatars.githubusercontent.com/u/6503598?v=4&amp;s=144" width="72" alt="valinet"></a>
<b><a href="https://github.com/valinet">valinet</a></b>&nbsp;&nbsp;<img src="https://img.shields.io/badge/The%20final%20boss-0a84ff?style=for-the-badge" alt="The final boss"><br><br>Runs the project, and built most of it.</td></tr>
<tr>
<td width="56%" valign="top"><b>🔧 The real work</b>
<ul>
<li><b>CarPlay</b>: on the head unit itself, from the car's authentication chip to the picture. No extra box</li>
<li><b>Android Auto</b>: sound over the cable, 60 fps through the car's own video hardware, Google Assistant on the car's microphone</li>
<li><b>Calls and Siri</b>: with BMW's own echo cancelling, also with the car's Bluetooth off</li>
<li><b>Sound</b>: the music source in the Multimedia menu, a limiter, no crackling between songs, lost wireless packets asked for again</li>
<li><b>Wireless</b>: CarPlay over a USB stick or the car's own Wi-Fi module</li>
<li><b>GPS</b>: the car's position for CarPlay, and dead reckoning where there is no signal</li>
<li><b>Cluster</b>: calls, favourites and the track behind the wheel, the 6WA-full layout, Waze's speed sign</li>
<li><b>iDrive</b>: the settings menus, the trip computer and volume overlays, the way back after the parking view</li>
<li><b>Browser</b>: iDrive on a laptop, with the cluster and a route simulation</li>
<li><b>Safety</b>: two slots, an installer that checks every command, an install without coding</li>
<li><b>Workshop</b>: the Windows build, the releases, the emulator</li>
<li><b>The direction</b>: fix the cause and leave nothing to set. That is why the picture stays on outside Park in Australian and Hong Kong cars without a checkbox, and why every build is a pre-release first</li>
</ul></td>
<td valign="top"><b>🏅 Achievements unlocked</b><br><br>
🏆 <b>Built the damn thing</b><br><i>no further questions</i><br><br>
✂️ <b>Cable cutter</b><br><i>your cable is a phone charger now</i><br><br>
📞 <b>Can you hear me now?</b><br><i>yes. Finally.</i><br><br>
🚇 <b>Tunnel vision</b><br><i>no signal, still knows where the car is</i><br><br>
🩹 <b>Belt and braces</b><br><i>two slots, because things happen</i><br><br>
☑️ <b>Unchecked</b><br><i>if it works, why would it need a checkbox?</i><br><br>
📐 <b>One more pixel</b><br><i>the trip box goes 30 px to the left. Not 28.</i><br><br>
🌙 <b>Sleep is optional</b><br><i>over 600 commits in six weeks</i><br><br>
📦 <b>Out of the box</b><br><i>there is no box</i><br><br>
🖥️ <b>Home office</b><br><i>iDrive on a laptop, no car needed</i></td>
</tr>
<tr><td colspan="2"><a href="https://github.com/ghreyy59"><img align="left" hspace="12" src="https://avatars.githubusercontent.com/u/41547798?v=4&amp;s=144" width="72" alt="ghreyy59"></a>
<b><a href="https://github.com/ghreyy59">ghreyy59</a></b>&nbsp;&nbsp;<img src="https://img.shields.io/badge/The%20perfectionist-ff7a00?style=for-the-badge" alt="The perfectionist"><br><br>Makes it look like BMW did it, then makes it faster.</td></tr>
<tr>
<td width="56%" valign="top"><b>🔧 The real work</b>
<ul>
<li><b>Cluster and head-up display</b>: BMW's own arrows, lanes, roundabouts, close-up views and distance steps, sent the way BMW's navigation sends them. A retrofitted 6WB is recognised by its coding</li>
<li><b>Waze</b>: turn, distance and street read off its picture, down to closed roundabouts, accented letters and Cyrillic units</li>
<li><b>Older NBTs</b>: music on software of 2013 with nothing to set (<a href="https://github.com/valinet/nbt-aacp/issues/348">#348</a>). On 2012 software the controller, the entry in Multimedia and the way back after parking</li>
<li><b>Less load</b>: CarPlay's music at about half the processor time, an idle sound path that wakes 50 times a second instead of 1000, 10 file reads a second instead of 130 to 180, BMW's map asleep while nobody sees it</li>
<li><b>Less memory</b>: 192 KB back from iDrive, 7 to 11 MB of video memory, menu lists that no longer pile up, logs that cannot fill the RAM disk</li>
<li><b>Faster start</b>: the Wi-Fi stick and the iPhone's USB part come up while iDrive boots; waits of 5, 3 and 2 seconds gone, and about 8 seconds less before wireless CarPlay comes back</li>
<li><b>Wi-Fi</b>: the Archer T3U's driver, sessions that survive a few bad seconds and end when you switch the car off, a silent stick that is read again, and a friend's iPhone no longer takes over</li>
<li><b>Sound and calls</b>: a resampler that keeps CarPlay's music bit-perfect at 0 dB, callers you can hear, WhatsApp and FaceTime calls, Reject from the steering wheel, the radio's skip buttons</li>
<li><b>Smooth screens</b>: no empty pages, an even 59 pictures a second behind iDrive's popups, MEDIA, TEL and NAV straight to the phone, out of the way at once for every camera, the front side views too, and back when it closes</li>
<li><b>Security and privacy</b>: two memory holes closed that a phone could reach before pairing, callers' names and numbers kept out of the logs</li>
<li><b>Installer</b>: finds the car by itself, opens and closes SSH over the network cable, and carries on with a first install that was cut off</li>
<li><b>And</b>: the touchpad, routes longer than 64 turns, every alphabet, dozens of smaller fixes, over 50 pull requests merged, these docs</li>
</ul></td>
<td valign="top"><b>🏅 Achievements unlocked</b><br><br>
🏆 <b>Looks factory</b><br><i>BMW called, they want their arrows back</i><br><br>
👀 <b>Mind reader</b><br><i>knows Waze's next move before Waze says it</i><br><br>
🥗 <b>On a diet</b><br><i>took 192 KB away from iDrive. It never noticed.</i><br><br>
⏱️ <b>No patience</b><br><i>five seconds is five seconds too many</i><br><br>
🧈 <b>Like butter</b><br><i>blank pages are a personal insult</i><br><br>
🪲 <b>Pest control</b><br><i>dozens of bugs, no known survivors</i><br><br>
🔄 <b>Third exit</b><br><i>has very strong opinions about roundabouts</i><br><br>
🎧 <b>Channel surfing</b><br><i>2013 had music all along, two channels further</i><br><br>
🗺️ <b>Good night</b><br><i>put BMW's own map to bed</i><br><br>
📅 <b>What weekend?</b><br><i>over 400 commits in under four weeks</i><br><br>
🎨 <b>Colour coordinated</b><br><i>Eco Pro, Sport or back, the arrow matches</i><br><br>
📬 <b>Inbox zero</b><br><i>answered in over 250 threads. It filled up again.</i></td>
</tr>
<tr><td colspan="2"><a href="https://github.com/logisk"><img align="left" hspace="12" src="https://avatars.githubusercontent.com/u/85842185?v=4&amp;s=144" width="72" alt="logisk"></a>
<b><a href="https://github.com/logisk">logisk</a></b>&nbsp;&nbsp;<img src="https://img.shields.io/badge/The%20cluster%20whisperer-8e5cf7?style=for-the-badge" alt="The cluster whisperer"><br><br>Asks the cluster what it is. It answers.</td></tr>
<tr>
<td width="56%" valign="top"><b>🔧 The real work</b>
<ul>
<li><b>Clusters</b>: a 6WA says by itself which one it is, where it sits and whether the guidance is on the HUD. No option files (<a href="https://github.com/valinet/nbt-aacp/pull/304">#304</a>)</li>
<li><b>Clusters that said no</b>: three X3s and an F10 refused every arrow, until they came the way BMW sends them (<a href="https://github.com/valinet/nbt-aacp/discussions/383">discussion 383</a>)</li>
<li><b>Head-up display</b>: the whole arrow from the start (<a href="https://github.com/valinet/nbt-aacp/pull/396">#396</a>), BMW's distance bar at the right size, and a line that says when MODE is back on CarPlay</li>
<li><b>6WA-full</b>: no black box, whole roundabouts, and a speed sign that stays clear of the arrow (<a href="https://github.com/valinet/nbt-aacp/pull/406">#406</a>)</li>
<li><b>Waze</b>: miles, feet and yards, roundabouts when you drive on the left (<a href="https://github.com/valinet/nbt-aacp/pull/397">#397</a>), the iPhone's Bold Text, and Yandex's arrows no longer taken for Waze's (<a href="https://github.com/valinet/nbt-aacp/discussions/445">discussion 445</a>)</li>
<li><b>Sound and cameras</b>: a navigation voice without the stutter (<a href="https://github.com/valinet/nbt-aacp/pull/405">#405</a>), and a picture that comes back after NAV or MENU on a camera (<a href="https://github.com/valinet/nbt-aacp/discussions/230">discussion 230</a>)</li>
<li><b>Controller</b>: the first turn after MENU goes the way you turned it (<a href="https://github.com/valinet/nbt-aacp/discussions/495">discussion 495</a>), no black blink at the phone button (<a href="https://github.com/valinet/nbt-aacp/discussions/268">discussion 268</a>), and an overlay menu that leaves the radio alone (<a href="https://github.com/valinet/nbt-aacp/discussions/319">discussion 319</a>)</li>
<li><b>Names</b>: basic, 6WA-extended, 6WA-full and 6WB, each with a photo (<a href="https://github.com/valinet/nbt-aacp/pull/337">#337</a>)</li>
<li><b>Start-up</b>: iDrive's main menu after switching off in CarPlay, and CarPlay that waits for the key (<a href="https://github.com/valinet/nbt-aacp/pull/113">#113</a>)</li>
<li><b>Installer</b>: head units with SSH on another port</li>
<li><b>Wi-Fi</b>: the no-name sticks with an RTL8812BU (<a href="https://github.com/valinet/nbt-aacp/discussions/260">discussion 260</a>)</li>
<li><b>Guides</b>: wireless, the two codings a retrofitted 6WB needs, and TERMINAL_UI, which nobody needs (<a href="https://github.com/valinet/nbt-aacp/discussions/453">discussion 453</a>)</li>
<li><b>Group project with ghreyy59</b>, and for once both did the work:
<ul>
<li>Arrows that ended after 64 turns, with BugTan (<a href="https://github.com/valinet/nbt-aacp/issues/249">#249</a>)</li>
<li>The first digit Waze's distance lost (<a href="https://github.com/valinet/nbt-aacp/discussions/102">discussion 102</a>)</li>
<li>A Reject the iPhone ignored (<a href="https://github.com/valinet/nbt-aacp/discussions/40">discussion 40</a>)</li>
<li>Side cameras that still went grey after another camera (<a href="https://github.com/valinet/nbt-aacp/discussions/120">discussion 120</a>)</li>
<li>An iPhone that took the sound from the radio (<a href="https://github.com/valinet/nbt-aacp/discussions/424">discussion 424</a>)</li>
</ul></li>
<li><b>Your logs</b>: read and answered in over 100 discussions, with test builds for the cars that needed one</li>
</ul></td>
<td valign="top"><b>🏅 Achievements unlocked</b><br><br>
🪪 <b>Papers, please</b><br><i>no cluster gets in without saying what it is</i><br><br>
🚪 <b>Port 31</b><br><i>knocked on 22, nobody home</i><br><br>
🚧 <b>Keep left</b><br><i>the speed sign was parked in the arrow's lane</i><br><br>
🎄 <b>Silent night</b><br><i>11 commits on Christmas Day, over 60 by New Year's Eve</i><br><br>
🦌 <b>Deer season</b><br><i>never goes hunting without a log</i><br><br>
🙅 <b>No means maybe</b><br><i>four clusters refused every arrow. They came round.</i><br><br>
↩️ <b>Right the first time</b><br><i>the first turn after MENU used to be a surprise</i><br><br>
📚 <b>Required reading</b><br><i>over 100 discussions, and the logs that came with them</i><br><br>
🤝 <b>Assist</b><br><i>plays the pass, ghreyy59 scores</i><br><br>
🚫 <b>Leave it alone</b><br><i>TERMINAL_UI, the best fix was not touching it</i><br><br>
🗣️ <b>No, no, no stutter</b><br><i>the navigation voice gets it out in one go</i><br><br>
🔨 <b>Made to measure</b><br><i>your car has a problem? Here's a build.</i></td>
</tr>
<tr><td colspan="2"><a href="https://github.com/JayJay3071"><img align="left" hspace="12" src="https://avatars.githubusercontent.com/u/32216967?v=4&amp;s=144" width="72" alt="JayJay3071"></a>
<b><a href="https://github.com/JayJay3071">JayJay3071</a></b>&nbsp;&nbsp;<img src="https://img.shields.io/badge/The%20founder-2ea44f?style=for-the-badge" alt="The founder"><br><br>Started the project this one is built on.</td></tr>
<tr>
<td width="56%" valign="top"><b>🔧 The real work</b>
<ul>
<li>The first public release, on 9 November 2026: Android Auto on the NBT's own screen</li>
<li>Google Maps' directions in the cluster</li>
<li>The installer, and the build in one command</li>
<li>Fewer drop-outs, and a session that ends cleanly</li>
<li>For CarPlay: the USB link for iOS 27, pairing that lasts, route and lane guidance</li>
</ul></td>
<td valign="top"><b>🏅 Achievements unlocked</b><br><br>
🥇 <b>First!</b><br><i>and nobody can take that away</i><br><br>
📦 <b>Next, next, done</b><br><i>made root access look like a printer driver</i><br><br>
🕳️ <b>Look what you started</b><br><i>opened the rabbit hole, everybody fell in</i><br><br>
🌳 <b>Family tree</b><br><i>every build in here is related to theirs</i></td>
</tr>
<tr><td colspan="2"><a href="https://github.com/nanaisu"><img align="left" hspace="12" src="https://avatars.githubusercontent.com/u/159700800?v=4&amp;s=144" width="72" alt="nanaisu"></a>
<b><a href="https://github.com/nanaisu">nanaisu</a></b>&nbsp;&nbsp;<img src="https://img.shields.io/badge/The%20engine%20builder-8e5cf7?style=for-the-badge" alt="The engine builder"><br><br>The Android Auto protocol.</td></tr>
<tr>
<td width="56%" valign="top"><b>🔧 The real work</b>
<ul>
<li><a href="https://github.com/Sq00ky/Supra-iDrive6-Android-Auto">NBT-AAD</a>, the core that talks to the Android phone</li>
<li>Parts of the controller code</li>
</ul></td>
<td valign="top"><b>🏅 Achievements unlocked</b><br><br>
🧠 <b>Fluent in Android</b><br><i>no subtitles needed</i><br><br>
🧱 <b>Load-bearing wall</b><br><i>do not remove</i><br><br>
🤝 <b>Firm handshake</b><br><i>the phone and the car have been talking ever since</i></td>
</tr>
<tr><td colspan="2"><a href="https://github.com/Kammelleon"><img align="left" hspace="12" src="https://avatars.githubusercontent.com/u/47313950?v=4&amp;s=144" width="72" alt="Kammelleon"></a>
<b><a href="https://github.com/Kammelleon">Kammelleon</a></b>&nbsp;&nbsp;<img src="https://img.shields.io/badge/The%20mechanic-cf222e?style=for-the-badge" alt="The mechanic"><br><br>Stability, sound, and explaining it all.</td></tr>
<tr>
<td width="56%" valign="top"><b>🔧 The real work</b>
<ul>
<li>The fix for the head unit restarting when you shift into reverse</li>
<li>CarPlay's sound mixed at the car's own 44.1 kHz, instead of converted twice</li>
<li>Controller tilts that move CarPlay's focus, and plain words on the page while it connects</li>
<li>Bounds checks in the video decoder, and real times in the log</li>
<li>The first proper guide, and the forms for bugs and compatibility</li>
<li>Opening and closing SSH over the network cable, carried over from their own apps manager, and the idea of keeping personal data out of the saved logs</li>
</ul></td>
<td valign="top"><b>🏅 Achievements unlocked</b><br><br>
🛟 <b>R is not for reboot</b><br><i>parking with the radio on since December</i><br><br>
📖 <b>RTFM</b><br><i>wrote the manual, so now there is no excuse</i><br><br>
🎚️ <b>Golden ears</b><br><i>one conversion was already one too many</i><br><br>
🔐 <b>Open sesame</b><br><i>opens SSH, and closes the door behind you</i></td>
</tr>
<tr><td colspan="2"><a href="https://github.com/Metsavend"><img align="left" hspace="12" src="https://avatars.githubusercontent.com/u/99185487?v=4&amp;s=144" width="72" alt="Metsavend"></a>
<b><a href="https://github.com/Metsavend">Metsavend</a></b>&nbsp;&nbsp;<img src="https://img.shields.io/badge/The%20explorer-0b7f96?style=for-the-badge" alt="The explorer"><br><br>6WA head-up displays, speed limits, Wi-Fi.</td></tr>
<tr>
<td width="56%" valign="top"><b>🔧 The real work</b>
<ul>
<li>The colour head-up display of the 6WA: how it works, its layouts and its top line (<a href="https://github.com/valinet/nbt-aacp/discussions/56">discussion 56</a>)</li>
<li>Lane arrows on the 6WA</li>
<li>The speed limit read off the phone's map, with its sign in the cluster and the HUD</li>
<li>The car's GPS for Android Auto, and wireless Android Auto</li>
<li>The repaired and faster Wi-Fi driver for the fast sticks, which now encrypt for themselves (<a href="https://github.com/valinet/nbt-aacp/pull/308">#308</a>), and street names before road numbers</li>
<li>A way round the speed lock of Australian and Hong Kong cars, the forerunner of the one in there today (<a href="https://github.com/valinet/nbt-aacp/pull/321">#321</a>)</li>
<li>USB sticks over 32 GB, and a web page that asks an iPhone for its password once (<a href="https://github.com/valinet/nbt-aacp/pull/246">#246</a>, <a href="https://github.com/valinet/nbt-aacp/pull/247">#247</a>)</li>
</ul></td>
<td valign="top"><b>🏅 Achievements unlocked</b><br><br>
🚦 <b>But officer</b><br><i>can never again say the sign was not there</i><br><br>
🌈 <b>In full colour</b><br><i>orange was getting old</i><br><br>
🚀 <b>Warp speed</b><br><i>twice the antennas, twice the fun</i><br><br>
🦘 <b>Down under</b><br><i>the picture leaves Park too now</i><br><br>
🧭 <b>You are here</b><br><i>lent Android Auto the car's own GPS</i><br><br>
💾 <b>Supersize</b><br><i>32 GB was never going to be enough</i></td>
</tr>
</table>

### 🛠️ The specialists

Their code is in the plug-in.

<table>
<tr>
<td width="33%" align="center" valign="top"><a href="https://github.com/BainHAMMER"><img src="https://avatars.githubusercontent.com/u/67861967?v=4&amp;s=128" width="64" alt="BainHAMMER"></a><br><b><a href="https://github.com/BainHAMMER">BainHAMMER</a></b><br><img src="https://img.shields.io/badge/The%20cord%20cutter-2ea44f?style=for-the-badge" alt="The cord cutter"><br><br>Wireless Android Auto connects by itself, worked out from the car's own Bluetooth software, and TEL opens its dialer. A phone that was on the cable before the start needs no replugging, and Android Auto's sound takes less of the processor. Also found the message that puts BMW's map to sleep.<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/181">#181</a> · <a href="https://github.com/valinet/nbt-aacp/pull/254">#254</a> · <a href="https://github.com/valinet/nbt-aacp/pull/490">#490</a> · <a href="https://github.com/valinet/nbt-aacp/pull/508">#508</a> · <a href="https://github.com/valinet/nbt-aacp/issues/408">#408</a></sub><br><br>🙌 <b>Look, no hands</b><br><i>phone stays in the pocket, where it belongs</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/zikson"><img src="https://avatars.githubusercontent.com/u/4619096?v=4&amp;s=128" width="64" alt="zikson"></a><br><b><a href="https://github.com/zikson">zikson</a></b><br><img src="https://img.shields.io/badge/The%20drummer-5b7083?style=for-the-badge" alt="The drummer"><br><br>Music that no longer cuts out on a burst of sound, or stutters after it. Android Auto with cheaper encryption, sound that is copied instead of mixed, its own volume bar and the car's heading. A T2U that encrypts for itself, and a whole ć in the street name.<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/152">#152</a> · <a href="https://github.com/valinet/nbt-aacp/pull/239">#239</a> · <a href="https://github.com/valinet/nbt-aacp/pull/291">#291</a> · <a href="https://github.com/valinet/nbt-aacp/pull/374">#374</a> · <a href="https://github.com/valinet/nbt-aacp/pull/493">#493</a> · <a href="https://github.com/valinet/nbt-aacp/pull/503">#503</a> · <a href="https://github.com/valinet/nbt-aacp/pull/516">#516</a> · <a href="https://github.com/valinet/nbt-aacp/pull/517">#517</a></sub><br><br>🥁 <b>Never skips a beat</b><br><i>and now the car does not either</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/kaiserdj"><img src="https://avatars.githubusercontent.com/u/5487950?v=4&amp;s=128" width="64" alt="kaiserdj"></a><br><b><a href="https://github.com/kaiserdj">kaiserdj</a></b><br><img src="https://img.shields.io/badge/The%20stopwatch-d07f00?style=for-the-badge" alt="The stopwatch"><br><br>Wireless Android Auto that is found from the car's start on, a hint for the phone nobody ticked, and a roller that stays out of the car's own calls. All of it driven in a MINI.<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/411">#411</a> · <a href="https://github.com/valinet/nbt-aacp/pull/414">#414</a> · <a href="https://github.com/valinet/nbt-aacp/pull/415">#415</a></sub><br><br>⚡ <b>Blink</b><br><i>and still caught it</i></td>
</tr>
<tr>
<td width="33%" align="center" valign="top"><a href="https://github.com/S1rWellingt0n"><img src="https://avatars.githubusercontent.com/u/165317854?v=4&amp;s=128" width="64" alt="S1rWellingt0n"></a><br><b><a href="https://github.com/S1rWellingt0n">S1rWellingt0n</a></b><br><img src="https://img.shields.io/badge/The%20DJ-8e5cf7?style=for-the-badge" alt="The DJ"><br><br>The songs coming up, as a list in the cluster: up to 500 of the iPhone's queue, picked with the roller. The Archer T2U Plus. And MEDIA that leaves nothing of our page on the screen.<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/313">#313</a> · <a href="https://github.com/valinet/nbt-aacp/pull/312">#312</a> · <a href="https://github.com/valinet/nbt-aacp/pull/580">#580</a></sub><br><br>🎶 <b>What is next?</b><br><i>always 500 songs ahead</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/stanislavnastasiu-dev"><img src="https://avatars.githubusercontent.com/u/77984129?v=4&amp;s=128" width="64" alt="stanislavnastasiu-dev"></a><br><b><a href="https://github.com/stanislavnastasiu-dev">stanislavnastasiu-dev</a></b><br><img src="https://img.shields.io/badge/The%20small%20print-0a84ff?style=for-the-badge" alt="The small print"><br><br>Calls, contacts and the song on the basic cluster, all of it on its one line. Also its photo up here.<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/251">#251</a></sub><br><br>📟 <b>One-liner</b><br><i>25 characters, none of them wasted</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/EdoKrajcir"><img src="https://avatars.githubusercontent.com/u/32248768?v=4&amp;s=128" width="64" alt="EdoKrajcir"></a><br><b><a href="https://github.com/EdoKrajcir">EdoKrajcir</a></b><br><img src="https://img.shields.io/badge/The%20bouncer-cf222e?style=for-the-badge" alt="The bouncer"><br><br>Android Auto stays on the screen when a call comes in or when nothing moves. The new song's title at once, and no big arrow while the turn is still far.<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/257">#257</a> · <a href="https://github.com/valinet/nbt-aacp/pull/318">#318</a> · <a href="https://github.com/valinet/nbt-aacp/pull/356">#356</a> · <a href="https://github.com/valinet/nbt-aacp/pull/360">#360</a></sub><br><br>🚪 <b>Not on the list</b><br><i>iDrive's call page waits outside</i></td>
</tr>
<tr>
<td width="33%" align="center" valign="top"><a href="https://github.com/SFGtoha"><img src="https://avatars.githubusercontent.com/u/147664190?v=4&amp;s=128" width="64" alt="SFGtoha"></a><br><b><a href="https://github.com/SFGtoha">SFGtoha</a></b><br><img src="https://img.shields.io/badge/The%20all--rounder-8e5cf7?style=for-the-badge" alt="The all-rounder"><br><br>Yandex's street names and roundabout exits, the F15 HUD layout, the T3U Nano, and a Wi-Fi that keeps its phone.<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/10">#10</a> · <a href="https://github.com/valinet/nbt-aacp/pull/133">#133</a> · <a href="https://github.com/valinet/nbt-aacp/pull/198">#198</a> · <a href="https://github.com/valinet/nbt-aacp/pull/199">#199</a></sub><br><br>🗺️ <b>Four for four</b><br><i>came for the HUD, stayed for everything else</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/simex31"><img src="https://avatars.githubusercontent.com/u/5994160?v=4&amp;s=128" width="64" alt="simex31"></a><br><b><a href="https://github.com/simex31">simex31</a></b><br><img src="https://img.shields.io/badge/The%20cable%20guy-d07f00?style=for-the-badge" alt="The cable guy"><br><br>Wired CarPlay that starts reliably, and tries again when it does not. The idea of limiting the logs. Measured which part of CarPlay keeps the processor busy, and again once the sound was fixed: 8.4 % down to about 4.1 %.<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/144">#144</a> · <a href="https://github.com/valinet/nbt-aacp/pull/205">#205</a> · <a href="https://github.com/valinet/nbt-aacp/issues/408">#408</a></sub><br><br>🔗 <b>Gets back up</b><br><i>have you tried turning it off and on again?</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/cosminr86"><img src="https://avatars.githubusercontent.com/u/43313905?v=4&amp;s=128" width="64" alt="cosminr86"></a><br><b><a href="https://github.com/cosminr86">cosminr86</a></b><br><img src="https://img.shields.io/badge/The%20mixer-ff7a00?style=for-the-badge" alt="The mixer"><br><br>The setting for how loud the music stays while the navigation talks.<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/464">#464</a></sub><br><br>🎛️ <b>In steps of five</b><br><i>37 % would just be showing off</i></td>
</tr>
<tr>
<td width="33%" align="center" valign="top"><a href="https://github.com/f31labs"><img src="https://avatars.githubusercontent.com/u/78971203?v=4&amp;s=128" width="64" alt="f31labs"></a><br><b><a href="https://github.com/f31labs">f31labs</a></b><br><img src="https://img.shields.io/badge/The%20goalkeeper-2ea44f?style=for-the-badge" alt="The goalkeeper"><br><br>Wi-Fi sticks are read without gaps, and CarPlay never holds them up.<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/306">#306</a></sub><br><br>🧤 <b>Clean sheet</b><br><i>nothing slips through</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/lorent8"><img src="https://avatars.githubusercontent.com/u/217510134?v=4&amp;s=128" width="64" alt="lorent8"></a><br><b><a href="https://github.com/lorent8">lorent8</a></b><br><img src="https://img.shields.io/badge/The%20archaeologist-5b7083?style=for-the-badge" alt="The archaeologist"><br><br>The install without coding starts on an NBT of 2012 too. Found it in the program of their own head unit.<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/379">#379</a> · <a href="https://github.com/valinet/nbt-aacp/discussions/278">discussion 278</a></sub><br><br>🔑 <b>One key is enough</b><br><i>newer cars have two, this one never got the memo</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/fskop123-lab"><img src="https://avatars.githubusercontent.com/u/245091967?v=4&amp;s=128" width="64" alt="fskop123-lab"></a><br><b><a href="https://github.com/fskop123-lab">fskop123-lab</a></b><br><img src="https://img.shields.io/badge/The%20navigator-0b7f96?style=for-the-badge" alt="The navigator"><br><br>The distance and the street next to the arrow in the 6WA head-up display. Also found out why versions before 2026.12.24 don't update from a USB stick.<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/53">#53</a> · <a href="https://github.com/valinet/nbt-aacp/discussions/426">discussion 426</a></sub><br><br>📏 <b>Are we there yet?</b><br><i>in 300 m, stop asking</i></td>
</tr>
<tr>
<td width="33%" align="center" valign="top"><a href="https://github.com/superfun2k26"><img src="https://avatars.githubusercontent.com/u/356539296?v=4&amp;s=128" width="64" alt="superfun2k26"></a><br><b><a href="https://github.com/superfun2k26">superfun2k26</a></b><br><img src="https://img.shields.io/badge/The%20projectionist-ff7a00?style=for-the-badge" alt="The projectionist"><br><br>The phone's directions in the 6WB head-up display.<br><br>🎬 <b>Now showing</b><br><i>on a windscreen near you</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/Snaggly"><img src="https://avatars.githubusercontent.com/u/1353354?v=4&amp;s=128" width="64" alt="Snaggly"></a><br><b><a href="https://github.com/Snaggly">Snaggly</a></b><br><img src="https://img.shields.io/badge/The%20sound%20engineer-0a84ff?style=for-the-badge" alt="The sound engineer"><br><br>The second playback method, for cars where the first one stays silent.<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/14">discussion 14</a></sub><br><br>🔊 <b>Plan B</b><br><i>silence was never an option</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/RobertStaceyCodes"><img src="https://avatars.githubusercontent.com/u/181408043?v=4&amp;s=128" width="64" alt="RobertStaceyCodes"></a><br><b><a href="https://github.com/RobertStaceyCodes">RobertStaceyCodes</a></b><br><img src="https://img.shields.io/badge/The%20minimalist-2ea44f?style=for-the-badge" alt="The minimalist"><br><br>The small volume bar at the top of the picture.<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/148">#148</a></sub><br><br>🤏 <b>Less is more</b><br><i>blink and you miss it</i></td>
</tr>
<tr>
<td width="33%" align="center" valign="top"><a href="https://github.com/Nagaraaa"><img src="https://avatars.githubusercontent.com/u/106997831?v=4&amp;s=128" width="64" alt="Nagaraaa"></a><br><b><a href="https://github.com/Nagaraaa">Nagaraaa</a></b><br><img src="https://img.shields.io/badge/The%20censor-cf222e?style=for-the-badge" alt="The censor"><br><br>Personal data comes out of the saved logs, and the installer says what to do when the connection is lost.<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/226">#226</a> · <a href="https://github.com/valinet/nbt-aacp/pull/227">#227</a></sub><br><br>🕶️ <b>Redacted</b><br><i>█████ was here</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/willytheazn"><img src="https://avatars.githubusercontent.com/u/345075249?v=4&amp;s=128" width="64" alt="willytheazn"></a><br><b><a href="https://github.com/willytheazn">willytheazn</a></b><br><img src="https://img.shields.io/badge/The%20window%20cleaner-0a84ff?style=for-the-badge" alt="The window cleaner"><br><br>No hole in the trip box when the volume bar goes away, and a log that keeps the start of an Android Auto session longer.<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/183">#183</a> · <a href="https://github.com/valinet/nbt-aacp/pull/185">#185</a></sub><br><br>🪟 <b>Spotless</b><br><i>the bar leaves, the smudge leaves too</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/Westuuu"><img src="https://avatars.githubusercontent.com/u/105017958?v=4&amp;s=128" width="64" alt="Westuuu"></a><br><b><a href="https://github.com/Westuuu">Westuuu</a></b><br><img src="https://img.shields.io/badge/The%20shortcut-2ea44f?style=for-the-badge" alt="The shortcut"><br><br>CarPlay's picture is decrypted right where it lies, with less to do for each one.<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/215">#215</a></sub><br><br>🖼️ <b>10,595 pictures</b><br><i>and not one with a fault</i></td>
</tr>
<tr>
<td width="33%" align="center" valign="top"><a href="https://github.com/Dess1e"><img src="https://avatars.githubusercontent.com/u/12430037?v=4&amp;s=128" width="64" alt="Dess1e"></a><br><b><a href="https://github.com/Dess1e">Dess1e</a></b><br><img src="https://img.shields.io/badge/The%20shopper-0b7f96?style=for-the-badge" alt="The shopper"><br><br>The Archer T2U v3, driven in an F32 before it was on the list.<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/242">#242</a></sub><br><br>🛒 <b>Wrong box, right chip</b><br><i>one number later it worked</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/EricSongXinLe"><img src="https://avatars.githubusercontent.com/u/33282538?v=4&amp;s=128" width="64" alt="EricSongXinLe"></a><br><b><a href="https://github.com/EricSongXinLe">EricSongXinLe</a></b><br><img src="https://img.shields.io/badge/The%20locksmith's%20apprentice-8e5cf7?style=for-the-badge" alt="The locksmith's apprentice"><br><br>The installer puts in the right user for SSH by itself. Tried port 8000 in a car first, and found that theirs wants iDrive's update page open before the stick goes in.<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/581">#581</a> · <a href="https://github.com/valinet/nbt-aacp/discussions/547">discussion 547</a></sub><br><br>🚪 <b>Page first, stick second</b><br><i>the order matters</i></td>
</tr>
</table>

### 🔬 The research lab

No commits of their own in here, but they found out how the car works, and the code is built on that.

<table>
<tr>
<td width="33%" align="center" valign="top"><a href="https://github.com/Nunovaz9117"><img src="https://avatars.githubusercontent.com/u/102053416?v=4&amp;s=128" width="64" alt="Nunovaz9117"></a><br><b><a href="https://github.com/Nunovaz9117">Nunovaz9117</a></b><br><img src="https://img.shields.io/badge/The%20locksmith-0b7f96?style=for-the-badge" alt="The locksmith"><br><br>The NBT's built-in Wi-Fi: got its access point running, measured it, and wrote down the commands the plug-in uses today. Lately on the trail of the amplifier's Logic7 switch.<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/72">#72</a> · <a href="https://github.com/valinet/nbt-aacp/discussions/361">discussion 361</a></sub><br><br>🗝️ <b>In there all along</b><br><i>saved everybody a USB port</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/OrpheeGT"><img src="https://avatars.githubusercontent.com/u/8038551?v=4&amp;s=128" width="64" alt="OrpheeGT"></a><br><b><a href="https://github.com/OrpheeGT">OrpheeGT</a></b><br><img src="https://img.shields.io/badge/The%20detective-5b7083?style=for-the-badge" alt="The detective"><br><br>Found how the car's own music source plays. A fork full of CarPlay hardening, much of it carried over. The idea behind a navigation voice without the stutter, music that waits for the traffic news, and the numbers that made Android Auto's encryption cheaper.<br><sub><a href="https://github.com/valinet/nbt-aacp/issues/348">#348</a> · <a href="https://github.com/valinet/nbt-aacp/pull/405">#405</a> · <a href="https://github.com/valinet/nbt-aacp/issues/408">#408</a></sub><br><br>🔍 <b>The hidden channel</b><br><i>had a quiet word with every audio input in the car</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/PCichowczyc"><img src="https://avatars.githubusercontent.com/u/34313125?v=4&amp;s=128" width="64" alt="PCichowczyc"></a><br><b><a href="https://github.com/PCichowczyc">PCichowczyc</a></b><br><img src="https://img.shields.io/badge/The%20ghostbuster-0a84ff?style=for-the-badge" alt="The ghostbuster"><br><br>The 6WB head-up display worked out: no lag, longer street names, no ghost arrow. And how to make room for the front side cameras.<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/47">discussion 47</a> · <a href="https://github.com/valinet/nbt-aacp/discussions/120">discussion 120</a></sub><br><br>👻 <b>Who you gonna call?</b><br><i>ain't afraid of no arrow</i></td>
</tr>
<tr>
<td width="33%" align="center" valign="top"><a href="https://github.com/Tobias-vdp-mlm"><img src="https://avatars.githubusercontent.com/u/259571001?v=4&amp;s=128" width="64" alt="Tobias-vdp-mlm"></a><br><b><a href="https://github.com/Tobias-vdp-mlm">Tobias-vdp-mlm</a></b><br><img src="https://img.shields.io/badge/The%20cartographer-2ea44f?style=for-the-badge" alt="The cartographer"><br><br>Mapped the 6WA head-up display, which is how the turn arrows got into it. Now collecting how BMW's sound systems are coded.<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/38">discussion 38</a> · <a href="https://github.com/valinet/nbt-aacp/discussions/361">discussion 361</a></sub><br><br>🪟 <b>Arrow on the glass</b><br><i>eyes up, everyone</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/aurimelisltu"><img src="https://avatars.githubusercontent.com/u/264590229?v=4&amp;s=128" width="64" alt="aurimelisltu"></a><br><b><a href="https://github.com/aurimelisltu">aurimelisltu</a></b><br><img src="https://img.shields.io/badge/The%20first%20finger-ff7a00?style=for-the-badge" alt="The first finger"><br><br>The touchpad of the iDrive Touch controller: how it talks, and a program that uses it.<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/16">discussion 16</a></sub><br><br>👆 <b>Touched it first</b><br><i>and it worked</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/mmsa-tech"><img src="https://avatars.githubusercontent.com/u/191627648?v=4&amp;s=128" width="64" alt="mmsa-tech"></a><br><b><a href="https://github.com/mmsa-tech">mmsa-tech</a></b><br><img src="https://img.shields.io/badge/The%20correspondent-8e5cf7?style=for-the-badge" alt="The correspondent"><br><br>More on the touchpad, and the X3 log behind "Restore audio source". Waze's Cyrillic units, and the method the installer opens SSH with.<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/207">discussion 207</a> · <a href="https://github.com/valinet/nbt-aacp/discussions/64">discussion 64</a> · <a href="https://github.com/valinet/nbt-aacp/discussions/231">discussion 231</a></sub><br><br>📮 <b>Live from the X3</b><br><i>more at eleven</i></td>
</tr>
<tr>
<td width="33%" align="center" valign="top"><a href="https://github.com/bralex3399"><img src="https://avatars.githubusercontent.com/u/260231536?v=4&amp;s=128" width="64" alt="bralex3399"></a><br><b><a href="https://github.com/bralex3399">bralex3399</a></b><br><img src="https://img.shields.io/badge/The%20slow--motion%20camera-d07f00?style=for-the-badge" alt="The slow-motion camera"><br><br>Recorded why double taps got lost: the pad often reports a lifted finger only at the next touch.<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/207">discussion 207</a></sub><br><br>🐌 <b>Frame by frame</b><br><i>tap. Wait for it. Tap.</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/BugTan"><img src="https://avatars.githubusercontent.com/u/12221410?v=4&amp;s=128" width="64" alt="BugTan"></a><br><b><a href="https://github.com/BugTan">BugTan</a></b><br><img src="https://img.shields.io/badge/The%20bug%20hunter-cf222e?style=for-the-badge" alt="The bug hunter"><br><br>Found the arrows ending after 64 turns, old arrows between two routes, broken Chinese phone names, and MEDIA going to a CarPlay that wasn't there yet.<br><sub><a href="https://github.com/valinet/nbt-aacp/issues/249">#249</a></sub><br><br>🐛 <b>Turn 65</b><br><i>drove further than the code did</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/Shadow-Ulli"><img src="https://avatars.githubusercontent.com/u/364906233?v=4&amp;s=128" width="64" alt="Shadow-Ulli"></a><br><b><a href="https://github.com/Shadow-Ulli">Shadow-Ulli</a></b><br><img src="https://img.shields.io/badge/The%20skipper-2ea44f?style=for-the-badge" alt="The skipper"><br><br>The logs that made the radio panel's skip buttons work.<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/48">discussion 48</a></sub><br><br>⏭️ <b>Next!</b><br><i>also: previous</i></td>
</tr>
<tr>
<td width="33%" align="center" valign="top"><a href="https://github.com/alexwafer"><img src="https://avatars.githubusercontent.com/u/108192843?v=4&amp;s=128" width="64" alt="alexwafer"></a><br><b><a href="https://github.com/alexwafer">alexwafer</a></b><br><img src="https://img.shields.io/badge/The%20time%20traveller-0a84ff?style=for-the-badge" alt="The time traveller"><br><br>Wireless CarPlay on a 2012 NBT: found the one Bluetooth message the early software refuses. Also sent the file that got its entry into Multimedia.<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/238">discussion 238</a> · <a href="https://github.com/valinet/nbt-aacp/issues/348">#348</a></sub><br><br>🕰️ <b>Older than the feature</b><br><i>works anyway</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/bartekbilin"><img src="https://avatars.githubusercontent.com/u/364149976?v=4&amp;s=128" width="64" alt="bartekbilin"></a><br><b><a href="https://github.com/bartekbilin">bartekbilin</a></b><br><img src="https://img.shields.io/badge/The%20field%20recorder-5b7083?style=for-the-badge" alt="The field recorder"><br><br>Recordings of BMW's own head-up display messages, the pattern for the 6WA-full layout. And the log that made Reject work from the steering wheel.<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/40">discussion 40</a></sub><br><br>🎙️ <b>Caught on tape</b><br><i>BMW, in its own words</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/MrMobbss"><img src="https://avatars.githubusercontent.com/u/130090837?v=4&amp;s=128" width="64" alt="MrMobbss"></a><br><b><a href="https://github.com/MrMobbss">MrMobbss</a></b><br><img src="https://img.shields.io/badge/The%20crash%20investigator-cf222e?style=for-the-badge" alt="The crash investigator"><br><br>Eight core dumps from an F10 with software of 2012, and working fixes of their own for the way back after parking and the main menu.<br><sub><a href="https://github.com/valinet/nbt-aacp/issues/348">#348</a></sub><br><br>💥 <b>Eight out of eight</b><br><i>every crash neatly labelled</i></td>
</tr>
<tr>
<td width="33%" align="center" valign="top"><a href="https://github.com/Djanlu90"><img src="https://avatars.githubusercontent.com/u/349945598?v=4&amp;s=128" width="64" alt="Djanlu90"></a><br><b><a href="https://github.com/Djanlu90">Djanlu90</a></b><br><img src="https://img.shields.io/badge/The%20interpreter-0a84ff?style=for-the-badge" alt="The interpreter"><br><br>Measured that the early NBTs speak version 4.3 of the car's network service, not 4.4. That is why the controller works there now.<br><sub><a href="https://github.com/JayJay3071/nbt-android-auto/issues/203">JayJay #203</a></sub><br><br>🗣️ <b>One tenth off</b><br><i>4.4? Never heard of it</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/Deadlesszombie"><img src="https://avatars.githubusercontent.com/u/24554780?v=4&amp;s=128" width="64" alt="Deadlesszombie"></a><br><b><a href="https://github.com/Deadlesszombie">Deadlesszombie</a></b><br><img src="https://img.shields.io/badge/The%20wiretapper-5b7083?style=for-the-badge" alt="The wiretapper"><br><br>Recorded an F82's cluster and found the message that says how big the arrow in the head-up display has to be.<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/304">#304</a> · <a href="https://github.com/valinet/nbt-aacp/discussions/268">discussion 268</a></sub><br><br>📡 <b>Size matters</b><br><i>and the cluster said so all along</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/T3GGS"><img src="https://avatars.githubusercontent.com/u/354380962?v=4&amp;s=128" width="64" alt="T3GGS"></a><br><b><a href="https://github.com/T3GGS">T3GGS</a></b><br><img src="https://img.shields.io/badge/The%20postman-2ea44f?style=for-the-badge" alt="The postman"><br><br>Found that the cluster has another address in some cars. The arrows had been going next door.<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/287">discussion 287</a></sub><br><br>📬 <b>Return address: 0102</b><br><i>and the arrows finally arrived</i></td>
</tr>
<tr>
<td width="33%" align="center" valign="top"><a href="https://github.com/mecombat"><img src="https://avatars.githubusercontent.com/u/250833902?v=4&amp;s=128" width="64" alt="mecombat"></a><br><b><a href="https://github.com/mecombat">mecombat</a></b><br><img src="https://img.shields.io/badge/The%20flight%20recorder-0b7f96?style=for-the-badge" alt="The flight recorder"><br><br>Logs from an F33: the arrow cut off in the head-up display, the black blink at the phone button, and a Wi-Fi stick that suddenly went silent.<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/268">discussion 268</a> · <a href="https://github.com/valinet/nbt-aacp/discussions/386">discussion 386</a></sub><br><br>✈️ <b>Black box found</b><br><i>everything on record</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/KontraCity"><img src="https://avatars.githubusercontent.com/u/123098866?v=4&amp;s=128" width="64" alt="KontraCity"></a><br><b><a href="https://github.com/KontraCity">KontraCity</a></b><br><img src="https://img.shields.io/badge/The%20inspector-8e5cf7?style=for-the-badge" alt="The inspector"><br><br>The black box behind the 6WA-full's arrow, Yandex's distance that came before its turn, and a tool of ours that stopped the music.<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/102">discussion 102</a> · <a href="https://github.com/valinet/nbt-aacp/discussions/445">discussion 445</a></sub><br><br>🤫 <b>Just listening</b><br><i>our own tool was not</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/AlexGrm203"><img src="https://avatars.githubusercontent.com/u/371057363?v=4&amp;s=128" width="64" alt="AlexGrm203"></a><br><b><a href="https://github.com/AlexGrm203">AlexGrm203</a></b><br><img src="https://img.shields.io/badge/The%20left%20lane-d07f00?style=for-the-badge" alt="The left lane"><br><br>Waze in miles, and roundabouts when you drive on the left. Found both, then drove the fix.<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/327">discussion 327</a></sub><br><br>🔃 <b>The other way round</b><br><i>0.3 miles is not 0 metres</i></td>
</tr>
<tr>
<td width="33%" align="center" valign="top"><a href="https://github.com/Selberg666"><img src="https://avatars.githubusercontent.com/u/95102136?v=4&amp;s=128" width="64" alt="Selberg666"></a><br><b><a href="https://github.com/Selberg666">Selberg666</a></b><br><img src="https://img.shields.io/badge/The%20cameraman-ff7a00?style=for-the-badge" alt="The cameraman"><br><br>The front side cameras that went grey under the phone's picture, timed and logged. And the log behind a head unit that restarted when a camera opened.<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/120">discussion 120</a> · <a href="https://github.com/valinet/nbt-aacp/issues/408">#408</a></sub><br><br>🎥 <b>One second of fame</b><br><i>then the camera left</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/Fabix21"><img src="https://avatars.githubusercontent.com/u/22590108?v=4&amp;s=128" width="64" alt="Fabix21"></a><br><b><a href="https://github.com/Fabix21">Fabix21</a></b><br><img src="https://img.shields.io/badge/The%20surround%20hunter-0a84ff?style=for-the-badge" alt="The surround hunter"><br><br>Real 5.1 over CarPlay in an F32 with Harman Kardon, and the question the amplifier asks before it plays it. An experiment so far, not in the plug-in.<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/361">discussion 361</a></sub><br><br>🎬 <b>Six channels</b><br><i>and countless trips down to the car</i></td>
<td width="33%" align="center" valign="top"><a href="https://github.com/liloi64"><img src="https://avatars.githubusercontent.com/u/336131745?v=4&amp;s=128" width="64" alt="liloi64"></a><br><b><a href="https://github.com/liloi64">liloi64</a></b><br><img src="https://img.shields.io/badge/The%20measuring%20lab-2ea44f?style=for-the-badge" alt="The measuring lab"><br><br>Recorded an F10's sound digitally: CarPlay on the cable distorts less than BMW's own USB player.<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/137">discussion 137</a> · <a href="https://github.com/valinet/nbt-aacp/discussions/361">discussion 361</a></sub><br><br>🎼 <b>0.00156 %</b><br><i>heard the other 0.00569</i></td>
</tr>
</table>

### 🎯 Side quests completed

| | Player | The real work | Achievement unlocked |
|---|---|---|---|
| <a href="https://github.com/peppearci"><img src="https://avatars.githubusercontent.com/u/32198710?v=4&amp;s=64" width="32" alt="peppearci"></a> | **[peppearci](https://github.com/peppearci)**<br><sub>The MINI driver</sub> | A picture that fits the MINI's round display<br><sub><a href="https://github.com/JayJay3071/nbt-android-auto/pull/149">JayJay #149</a></sub> | ⭕ **Round peg, square hole**<br><i>made it fit</i> |
| <a href="https://github.com/lasttry"><img src="https://avatars.githubusercontent.com/u/9249530?v=4&amp;s=64" width="32" alt="lasttry"></a> | **[lasttry](https://github.com/lasttry)**<br><sub>The penguin</sub> | The build on Linux<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/171">#171</a></sub> | 🐧 **Works on my machine**<br><i>and now on yours</i> |
| <a href="https://github.com/lastcodeb"><img src="https://avatars.githubusercontent.com/u/38551649?v=4&amp;s=64" width="32" alt="lastcodeb"></a> | **[lastcodeb](https://github.com/lastcodeb)**<br><sub>The examiner</sub> | The test for wireless CarPlay, corrected<br><sub><a href="https://github.com/JayJay3071/nbt-android-auto/pull/119">JayJay #119</a></sub> | ✅ **Who tests the tests?**<br><i>this one does</i> |
| <a href="https://github.com/pawel20let-jpg"><img src="https://avatars.githubusercontent.com/u/369020619?v=4&amp;s=64" width="32" alt="pawel20let-jpg"></a> | **[pawel20let-jpg](https://github.com/pawel20let-jpg)**<br><sub>The parking attendant</sub> | The patch that brings the picture back after parking in an F06<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/151">discussion 151</a></sub> | 🅿️ **Valet service**<br><i>returns it where you left it</i> |
| <a href="https://github.com/lukkrudog"><img src="https://avatars.githubusercontent.com/u/368126288?v=4&amp;s=64" width="32" alt="lukkrudog"></a> | **[lukkrudog](https://github.com/lukkrudog)**<br><sub>The good listener</sub> | The logs that explained why callers on CarPlay could not be heard, and why Waze had no arrows with the iPhone's Bold Text on<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/45">discussion 45</a> · <a href="https://github.com/valinet/nbt-aacp/discussions/443">discussion 443</a></sub> | 👂 **Hello? Hello?**<br><i>stayed on the line until it worked</i> |
| <a href="https://github.com/harryberlin"><img src="https://avatars.githubusercontent.com/u/13656586?v=4&amp;s=64" width="32" alt="harryberlin"></a> | **[harryberlin](https://github.com/harryberlin)**<br><sub>The night watch</sub> | Night vision and side view that did not give the picture back, a radio that changed station under our menu, and a HUD with another street than the cluster<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/230">discussion 230</a> · <a href="https://github.com/valinet/nbt-aacp/discussions/319">discussion 319</a> · <a href="https://github.com/valinet/nbt-aacp/discussions/221">discussion 221</a></sub> | 🌃 **Spot the difference**<br><i>found it at speed</i> |
| <a href="https://github.com/K2xan"><img src="https://avatars.githubusercontent.com/u/362464969?v=4&amp;s=64" width="32" alt="K2xan"></a> | **[K2xan](https://github.com/K2xan)**<br><sub>The optician</sub> | Lane arrows too small to read, which is how BMW's own lane row got in. Then NBTemu, an NBT with a 6WB and a HUD on a Windows PC<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/75">discussion 75</a> · <a href="https://github.com/valinet/nbt-aacp/discussions/273">discussion 273</a></sub> | 👓 **Better like this, or like this?**<br><i>like this</i> |
| <a href="https://github.com/jacksonattwood"><img src="https://avatars.githubusercontent.com/u/37696573?v=4&amp;s=64" width="32" alt="jacksonattwood"></a> | **[jacksonattwood](https://github.com/jacksonattwood)**<br><sub>The patient one</sub> | Noticed the arrows leaving when the phone goes quiet, and drove the speed lock fix in an Australian F15<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/38">discussion 38</a> · <a href="https://github.com/valinet/nbt-aacp/discussions/320">discussion 320</a></sub> | 🧘 **Awkward silence**<br><i>held it for 56 seconds</i> |
| <a href="https://github.com/tofandao-stack"><img src="https://avatars.githubusercontent.com/u/268567181?v=4&amp;s=64" width="32" alt="tofandao-stack"></a> | **[tofandao-stack](https://github.com/tofandao-stack)**<br><sub>The surveyor</sub> | Waze's distance losing its first digit, 490 m shown as 70, a navigation voice that stuttered, and a MODE button that left CarPlay<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/102">discussion 102</a> · <a href="https://github.com/valinet/nbt-aacp/issues/348">#348</a> · <a href="https://github.com/valinet/nbt-aacp/pull/313">#313</a></sub> | 🔢 **Mind the gap**<br><i>420 m of it</i> |
| <a href="https://github.com/dontpannic88"><img src="https://avatars.githubusercontent.com/u/280288009?v=4&amp;s=64" width="32" alt="dontpannic88"></a> | **[dontpannic88](https://github.com/dontpannic88)**<br><sub>The tape measure</sub> | The sizes of an F11's colour display, so it is recognised by itself, Siri's stutter, and the roller during a call<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/102">discussion 102</a> · <a href="https://github.com/valinet/nbt-aacp/discussions/235">discussion 235</a> · <a href="https://github.com/valinet/nbt-aacp/discussions/40">discussion 40</a></sub> | 📐 **Measure twice**<br><i>draw once</i> |
| <a href="https://github.com/vldbg"><img src="https://avatars.githubusercontent.com/u/354201305?v=4&amp;s=64" width="32" alt="vldbg"></a> | **[vldbg](https://github.com/vldbg)**<br><sub>The pen pal</sub> | What a 6WA cluster and its HUD answer, listened in on from an NBT Evo<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/30">discussion 30</a></sub> | ✉️ **Return to sender**<br><i>the cluster always writes back</i> |
| <a href="https://github.com/bola980"><img src="https://avatars.githubusercontent.com/u/82784605?v=4&amp;s=64" width="32" alt="bola980"></a> | **[bola980](https://github.com/bola980)**<br><sub>The stunt double</sub> | A simulator that runs the cluster code on a PC<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/98">discussion 98</a></sub> | 🕹️ **No car was harmed**<br><i>in the making of this arrow</i> |
| <a href="https://github.com/cFyt"><img src="https://avatars.githubusercontent.com/u/45104771?v=4&amp;s=64" width="32" alt="cFyt"></a> | **[cFyt](https://github.com/cFyt)**<br><sub>The power saver</sub> | Showed that an iPhone that keeps reconnecting can stay connected at 500 mA<br><sub><a href="https://github.com/JayJay3071/nbt-android-auto/issues/35">JayJay #35</a></sub> | 🔋 **Half the power**<br><i>all of the CarPlay</i> |
| <a href="https://github.com/wesleyredhat"><img src="https://avatars.githubusercontent.com/u/84930387?v=4&amp;s=64" width="32" alt="wesleyredhat"></a> | **[wesleyredhat](https://github.com/wesleyredhat)**<br><sub>The lab tech</sub> | Bench logs of iPhones that kept reconnecting<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/5">#5</a></sub> | 🔬 **Do not try this in the car**<br><i>try it on the bench</i> |
| <a href="https://github.com/Madq92"><img src="https://avatars.githubusercontent.com/u/7304296?v=4&amp;s=64" width="32" alt="Madq92"></a> | **[Madq92](https://github.com/Madq92)**<br><sub>The button pusher</sub> | The idea for the installer's Reboot button<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/7">#7</a></sub> | 🔘 **What does this button do?**<br><i>exactly what it says</i> |
| <a href="https://github.com/shilapi"><img src="https://avatars.githubusercontent.com/u/60840908?v=4&amp;s=64" width="32" alt="shilapi"></a> | **[shilapi](https://github.com/shilapi)**<br><sub>The pathfinder</sub> | The route CarPlay over USB follows<br><sub><a href="https://github.com/shilapi/xcertplay">xcertplay</a></sub> | 🥾 **Footprints**<br><i>we just walked in them</i> |
| <a href="https://github.com/pienaarkoot"><img src="https://avatars.githubusercontent.com/u/24937230?v=4&amp;s=64" width="32" alt="pienaarkoot"></a> | **[pienaarkoot](https://github.com/pienaarkoot)**<br><sub>The first yes</sub> | The first of the clusters that refused every arrow to show one, in an X3<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/336">discussion 336</a></sub> | 🙋 **I told you so**<br><i>it was a 6WA-extended the whole time</i> |
| <a href="https://github.com/r56jar"><img src="https://avatars.githubusercontent.com/u/38570032?v=4&amp;s=64" width="32" alt="r56jar"></a> | **[r56jar](https://github.com/r56jar)**<br><sub>The persistent one</sub> | The F10 with the same problem, and a log from every build until it worked<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/383">discussion 383</a></sub> | 🧗 **All in a day**<br><i>arrows by breakfast, street names by the afternoon</i> |
| <a href="https://github.com/bforecast"><img src="https://avatars.githubusercontent.com/u/104621270?v=4&amp;s=64" width="32" alt="bforecast"></a> | **[bforecast](https://github.com/bforecast)**<br><sub>The bar tender</sub> | The message BMW sends before the distance bar, so it fills up on those clusters too<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/428">discussion 428</a></sub> | 🍺 **Last orders**<br><i>the bar empties right at the turn</i> |
| <a href="https://github.com/JoelOnTheNet"><img src="https://avatars.githubusercontent.com/u/45357811?v=4&amp;s=64" width="32" alt="JoelOnTheNet"></a> | **[JoelOnTheNet](https://github.com/JoelOnTheNet)**<br><sub>The reverser</sub> | BACK and NAV did nothing over the rear camera, a first turn after MENU that went the wrong way, and a cluster that kept quiet when MODE was back on CarPlay<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/495">discussion 495</a></sub> | 🔙 **Way out**<br><i>pressed every button there is</i> |
| <a href="https://github.com/samcastello-png"><img src="https://avatars.githubusercontent.com/u/369176175?v=4&amp;s=64" width="32" alt="samcastello-png"></a> | **[samcastello-png](https://github.com/samcastello-png)**<br><sub>The roller coaster</sub> | A roller that stayed dead after a phone call, and a blank screen after iDrive's call page<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/480">discussion 480</a></sub> | 🎢 **Round and round**<br><i>until it turned again</i> |
| <a href="https://github.com/jordan-trahanov"><img src="https://avatars.githubusercontent.com/u/7109106?v=4&amp;s=64" width="32" alt="jordan-trahanov"></a> | **[jordan-trahanov](https://github.com/jordan-trahanov)**<br><sub>The night watchman</sub> | A wireless session that went on after the car was switched off<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/453">discussion 453</a></sub> | 🌒 **Lights out**<br><i>the car was off, the phone did not believe it</i> |
| <a href="https://github.com/CamelotActual"><img src="https://avatars.githubusercontent.com/u/373326355?v=4&amp;s=64" width="32" alt="CamelotActual"></a> | **[CamelotActual](https://github.com/CamelotActual)**<br><sub>The accountant</sub> | The car running out of video memory, and an installer that didn't find the car although SSH worked<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/537">discussion 537</a> · <a href="https://github.com/valinet/nbt-aacp/discussions/501">discussion 501</a></sub> | 🧮 **Overdrawn**<br><i>we had asked for 20 and used 8</i> |
| <a href="https://github.com/445990772"><img src="https://avatars.githubusercontent.com/u/9440839?v=4&amp;s=64" width="32" alt="445990772"></a> | **[445990772](https://github.com/445990772)**<br><sub>The second chance</sub> | A first install that was cut off and never tried again, and 30 FPS that left a black screen<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/545">discussion 545</a> · <a href="https://github.com/valinet/nbt-aacp/discussions/418">discussion 418</a></sub> | 🔁 **Once more, please**<br><i>the same stick, one more try</i> |
| <a href="https://github.com/buzzer"><img src="https://avatars.githubusercontent.com/u/152911?v=4&amp;s=64" width="32" alt="buzzer"></a> | **[buzzer](https://github.com/buzzer)**<br><sub>The lost and found</sub> | An uninstall that took a file of another tool with it, and a lane row that went away mid-route<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/294">discussion 294</a> · <a href="https://github.com/valinet/nbt-aacp/discussions/369">discussion 369</a></sub> | 🧳 **Not yours**<br><i>we put it back</i> |
| <a href="https://github.com/shane-edmonds"><img src="https://avatars.githubusercontent.com/u/1720458?v=4&amp;s=64" width="32" alt="shane-edmonds"></a> | **[shane-edmonds](https://github.com/shane-edmonds)**<br><sub>The twin spotter</sub> | Two iPhones on the cable that shared one tick<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/497">discussion 497</a></sub> | 👯 **Double trouble**<br><i>same phone, different owner</i> |
| <a href="https://github.com/Ayhan5818"><img src="https://avatars.githubusercontent.com/u/144155433?v=4&amp;s=64" width="32" alt="Ayhan5818"></a> | **[Ayhan5818](https://github.com/Ayhan5818)**<br><sub>The code breaker</sub> | The second value a retrofitted 6WB needs, in the cluster itself<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/301">discussion 301</a></sub> | 🧩 **The missing piece**<br><i>it takes two</i> |
| <a href="https://github.com/kasaronaldo98-gif"><img src="https://avatars.githubusercontent.com/u/372455848?v=4&amp;s=64" width="32" alt="kasaronaldo98-gif"></a> | **[kasaronaldo98-gif](https://github.com/kasaronaldo98-gif)**<br><sub>The brave one</sub> | Flashed an NBT of 2012 to newer BMW software, and wrote down how<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/465">discussion 465</a></sub> | 🩺 **Heart surgery**<br><i>25 minutes without blinking</i> |
| <a href="https://github.com/frillhouse"><img src="https://avatars.githubusercontent.com/u/187303349?v=4&amp;s=64" width="32" alt="frillhouse"></a> | **[frillhouse](https://github.com/frillhouse)**<br><sub>The bookkeeper</sub> | Did it too, on a proper power supply, and compared every control unit before and after<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/479">discussion 479</a></sub> | 📋 **21 of 21**<br><i>all control units present</i> |
| <a href="https://github.com/erogulkin"><img src="https://avatars.githubusercontent.com/u/42036545?v=4&amp;s=64" width="32" alt="erogulkin"></a> | **[erogulkin](https://github.com/erogulkin)**<br><sub>The sign reader</sub> | A speed sign that ate Yandex's arrow<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/445">discussion 445</a></sub> | 🚸 **Hungry sign**<br><i>now on a diet</i> |
| <a href="https://github.com/denisvmedia"><img src="https://avatars.githubusercontent.com/u/5462781?v=4&amp;s=64" width="32" alt="denisvmedia"></a> | **[denisvmedia](https://github.com/denisvmedia)**<br><sub>The reviewer</sub> | Went through the code that tells the clusters apart, and found two holes in it<br><sub><a href="https://github.com/valinet/nbt-aacp/pull/304">#304</a></sub> | 🔎 **Changes requested**<br><i>and they were right</i> |
| <a href="https://github.com/BH5HDJ"><img src="https://avatars.githubusercontent.com/u/34330455?v=4&amp;s=64" width="32" alt="BH5HDJ"></a> | **[BH5HDJ](https://github.com/BH5HDJ)**<br><sub>The model</sub> | The photo of the 6WB up here, and the first 6WB at the other address<br><sub><a href="https://github.com/valinet/nbt-aacp/discussions/301">discussion 301</a></sub> | 📸 **Cover car**<br><i>the face of the 6WB</i> |

🔎 **Eagle eyes**, each of them found something that is fixed now: [znaximus](https://github.com/znaximus) and [5yjd48s9v2-commits](https://github.com/5yjd48s9v2-commits) ([the retrofitted 6WB](https://github.com/valinet/nbt-aacp/discussions/156)),
[wolfeeydebug](https://github.com/wolfeeydebug) ([boxes instead of street names](https://github.com/valinet/nbt-aacp/discussions/428)),
[bogdann16](https://github.com/bogdann16) ([Waze with Bold Text](https://github.com/valinet/nbt-aacp/discussions/454)),
[sp3nc3r-520d](https://github.com/sp3nc3r-520d) ([a mirrored roundabout](https://github.com/valinet/nbt-aacp/discussions/511)),
[dntnev](https://github.com/dntnev) ([made-up Cyrillic street names](https://github.com/valinet/nbt-aacp/discussions/488)),
[ntstudioads-source](https://github.com/ntstudioads-source) ([Vietnamese ones](https://github.com/valinet/nbt-aacp/discussions/422)),
[etozhewhsk](https://github.com/etozhewhsk) and [lvwonx](https://github.com/lvwonx) ([a phone that kept the next one off the Wi-Fi](https://github.com/valinet/nbt-aacp/discussions/468)),
[allexxm2003-crypto](https://github.com/allexxm2003-crypto) ([an unticked iPhone that stayed](https://github.com/valinet/nbt-aacp/issues/249)),
[joshparker0](https://github.com/joshparker0) ([CarPlay on a slow USB link](https://github.com/valinet/nbt-aacp/discussions/228)),
[f20bmw2013](https://github.com/f20bmw2013) ([Android Auto that refused every phone](https://github.com/JayJay3071/nbt-android-auto/issues/269)),
[panovdmitry](https://github.com/panovdmitry) and [a6856759](https://github.com/a6856759) ([the no-name Wi-Fi stick](https://github.com/valinet/nbt-aacp/discussions/260)),
[TomasTomce](https://github.com/TomasTomce) ([a blank page with the ignition off](https://github.com/valinet/nbt-aacp/discussions/600)),
[angelospathis12](https://github.com/angelospathis12) ([an iPhone that took the sound from the radio](https://github.com/valinet/nbt-aacp/discussions/424)),
[p-splichal](https://github.com/p-splichal), [squidbust](https://github.com/squidbust), [Brickerl1](https://github.com/Brickerl1) and
[MrRovers530](https://github.com/MrRovers530) ([an installer taken for a trojan](https://github.com/valinet/nbt-aacp/discussions/391)).

🌍 **Translators** of the web page (not in a release yet): [botho](https://github.com/botho) (French),
[Metsavend](https://github.com/Metsavend) (Estonian), [lasttry](https://github.com/lasttry) (Portuguese) and
[Madq92](https://github.com/Madq92) (Chinese).

🧪 **The test drivers**: everyone who drove around with a half-finished build and sent a log, a photo or a report. You are in
the [compatibility list](docs/COMPATIBILITY.md).

> [!TIP]
> **Want a card?** Fix something, find something, or send a good log. Forgot you, or got something wrong?
> [Tell us](../../discussions).

<a name="credits-and-license"></a>
## <img src="docs/images/icons/credits.svg" width="28" align="top" alt=""> Credits and license

Built on [NBT-AAD](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto) by nanaisu (the Android Auto protocol core and
parts of the controller code) and on [JayJay3071/nbt-android-auto](https://github.com/JayJay3071/nbt-android-auto). CarPlay over
USB follows [xcertplay](https://github.com/shilapi/xcertplay).

Licensed under the [PolyForm Noncommercial License 1.0.0](LICENSE): free for private and other noncommercial use,
**no commercial use**. CarPlay (`nbt_carplay`), the decoder (`nbt_decoder`) and the other files listed in
[NOTICE.md](NOTICE.md#gplv3-parts) are licensed under the [GNU GPL version 3](LICENSE-GPL-3.0.txt). Third-party
notices (Mbed TLS, FFmpeg, lwIP, Monocypher, Dropbear, OpenSSH): [NOTICE.md](NOTICE.md).

Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)

<a name="disclaimer-and-limitation-of-liability"></a>
## <img src="docs/images/icons/legal.svg" width="28" align="top" alt=""> Disclaimer and limitation of liability

**Unofficial, experimental project.** This is an independent, non-commercial hobby project. It is not affiliated
with, authorised by, sponsored by or endorsed by BMW AG, Harman, Apple Inc. or Google LLC. BMW, iDrive, CarPlay and
Android Auto are trademarks of their respective owners. References to these names identify the systems with which the
project is intended to interact and do not imply official approval.

For the purposes of this notice, "Software" includes the project's source code, binaries, installers, scripts,
configuration files and accompanying documentation.

**No warranty.** To the maximum extent permitted by applicable law, the Software is provided "AS IS" and "AS AVAILABLE",
without warranties or conditions of any kind, whether express, implied or statutory, including merchantability, fitness
for a particular purpose and non-infringement. No assurance is given that the Software is error-free, secure, reliable
or compatible with any particular vehicle, head unit, firmware version, phone or other equipment, or that it will remain
compatible after updates.

**Installation and use at your own risk.** Obtaining root access and installing, updating, configuring or removing the
Software may modify the head unit beyond its original configuration. These modifications may cause instability, crashes,
loss of functionality, data loss, security vulnerabilities or permanent damage, including an inoperable ("bricked") head
unit. They may also interfere with other vehicle functions, including the reversing camera, park distance control,
displays and audible alerts.

Diagnosis, recovery, reprogramming, repair or replacement may require specialist assistance and involve substantial
costs. Modifications may also affect manufacturer warranty coverage or eligibility for manufacturer-supported service,
subject to applicable law and the relevant warranty terms.

You are responsible for deciding whether to install and use the Software and for taking appropriate precautions for your
particular setup, including backups where available. Installation and use are at your own risk to the extent permitted
by applicable law.

**Limitation of liability.** Subject to the mandatory legal protections below and to the maximum extent permitted by
applicable law, the authors, maintainers, contributors and copyright holders of this project and its upstream components
shall not be liable to you for any claim, damage, loss or expense arising out of or relating to the Software, its
installation, updating, configuration, removal, use or inability to be used, or reliance on its documentation.

This limitation includes direct, indirect, incidental, special and consequential losses; damage to a vehicle, head unit,
phone or other property; diagnosis, recovery, repair, replacement, reprogramming and towing costs; loss of use; and loss
or corruption of data. It applies regardless of the legal basis of the claim, including contract, tort (including
negligence) or otherwise, even if the possibility of such damage has been advised.

**Safety guidance.** Perform installation, updates, configuration and initial testing only while the vehicle is safely
parked. Camera images, displays and parking alerts may be unavailable, delayed or incorrect. Never rely solely on them:
check your surroundings directly and use appropriate precautions when manoeuvring. Do not operate your phone or
configure the Software while driving. If a modification affects safe vehicle operation, have the problem addressed
before driving.

**Legal compliance and third-party terms.** You are responsible for ensuring that your installation and use comply with
applicable laws and any third-party terms that apply to you. This notice does not grant permission to use third-party
proprietary software, services or trademarks beyond the rights otherwise available to you.

**No commitment to support.** Unless required by applicable law or expressly agreed in writing, no author, maintainer or
contributor undertakes to provide support, maintenance, security fixes, bug fixes, updates or continued compatibility.

**Mandatory legal protections.** Nothing in this notice excludes or limits liability for fraud or intentional
misconduct, or any other liability that cannot lawfully be excluded or limited. This includes liability for gross
negligence or death or personal injury where applicable law prohibits its exclusion or limitation. Nothing in this
notice waives any non-waivable statutory rights.

**Applicable licences.** The Software and its components remain subject to their respective licences and third-party
notices. This notice supplements those licences; it does not replace them or impose additional restrictions on the
rights they grant. If there is a conflict, the applicable licence governs the relevant component.
