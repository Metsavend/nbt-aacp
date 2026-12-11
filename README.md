# NBT CarPlay / Android Auto

Wired **Android Auto** and **Apple CarPlay** for the **original BMW NBT** head unit (F-series iDrive, 2013–2016,
QNX 6.5 on x86). No adapter and no extra hardware: the phone plugs into the NBT's own USB port, the picture runs
through the car's video path, the sound plays through the car, and the iDrive controller does the rest. Wireless
works too: Android Auto through a wired-to-wireless adapter, CarPlay through a small Linux board on the USB port.

**Not** for NBT Evo, CIC or later iDrive generations.

> **Status:** works daily in the developer's car (BMW F30 with NBT). Other cars, NBT software levels and phones have
> had little or no testing. Read the [disclaimer](#disclaimer-and-limitation-of-liability) first.

A fork of [JayJay3071/nbt-android-auto](https://github.com/JayJay3071/nbt-android-auto). What it changes:
[docs/FORK-CHANGES.md](docs/FORK-CHANGES.md); per version: [CHANGELOG.md](CHANGELOG.md).

## Features

| | |
|---|---|
| **Android Auto** | Any Android phone over USB, no phone-specific setup |
| **CarPlay** | Any iPhone over USB, authenticated with the car's own Apple chip ([docs/CARPLAY.md](docs/CARPLAY.md)) |
| **Picture** | Full screen and sharp: the phone draws for the 1280×480 display, shown 1:1, up to 60 fps. Decoded on the CPU or by the car's hardware decoder (iDrive setting). Optional split screen mode: 800×480 next to iDrive's split screen ([docs/DECODER.md](docs/DECODER.md)) |
| **iDrive controller** | Turn, tilt, push and BACK control the phone. MENU, MEDIA, COM and OPTION go to iDrive while the phone keeps running; NAV brings it back |
| **Sound over USB** | Music, navigation and system sounds play through the car as their own audio source. Playback on the phone switches to it; choosing another source pauses the phone |
| **Over the radio** | Navigation prompts and voice assistant answers play over the radio (or any other source), which carries on afterwards |
| **Steering wheel** | Roller = next / previous track, push = play / pause on the phone's source. Long press on the voice button = Google Assistant / Siri, short press = BMW voice control |
| **Car microphone** | The voice assistant hears the car's microphones |
| **Calls** | A call in iDrive pauses the phone's music and resumes it afterwards |
| **Night mode** | Maps go dark with the headlights on, or always day / night ("Color scheme" in the settings; CarPlay's not car-tested yet) |
| **Trip computer widget** | A small box over the picture with trip and car data; long NAV switches pages or hides it |
| **Parking assistant** | The phone's screen steps aside for park distance control and comes back when it closes |
| **iDrive page** | No menu entry: **hold BACK** on any iDrive screen opens the picture, or the connection status without a phone; it can also open by itself when a phone connects. OPTION there: the settings, **Reboot** |
| **Wireless CarPlay** | Through a small Linux board on the USB port (Radxa ZERO 3W) that brings the Bluetooth and Wi-Fi; picture, sound, controller and microphone as over USB ([docs/WIRELESS-BRIDGE.md](docs/WIRELESS-BRIDGE.md)) |
| **Wireless Android Auto** | With a wired-to-wireless adapter on the USB port (tested: E-Boda AA30) ([docs/WIRELESS.md](docs/WIRELESS.md)) |
| **Recovers by itself** | Unplug and replug, ignition off and on, service restarts: the session comes back without a reboot |

## Requirements

- **BMW with the original NBT.** CIC, NBT Evo and EntryNav are not supported.
- **REMOTE_HMI and TERMINAL_UI turned on in the HU_NBT coding.** The CarPlay / Android Auto page runs as a TerminalUI
  page inside iDrive's remote HMI, so without these two iDrive won't load it and nothing shows up. You can code them
  with E-Sys or any other coding tool.
- **A Windows laptop.** Other systems can use the Python version of the installer.
- **An ENET cable** from the laptop to the OBD port, with the ignition on.
  - The NBT is normally at `169.254.199.99`.
  - Sometimes it isn't there, for example after the head unit restarted and the gateway didn't answer. In that case
    the NBT picks another `169.254.x.x` address for itself.
- **SSH root access to the NBT.** The stock unit doesn't allow it, so you need to unlock it once, for example with
  FeatureInstaller and a feature code (FC), or through the debug serial port
  ([docs/SSH-ACCESS-SERIAL.md](docs/SSH-ACCESS-SERIAL.md)).
- **A good quality USB cable that carries data**, plugged into the NBT's own USB port.
- **For wireless (optional):** a wired-to-wireless adapter for Android Auto ([docs/WIRELESS.md](docs/WIRELESS.md)), or
  the bridge Radxa board for CarPlay ([docs/WIRELESS-BRIDGE.md](docs/WIRELESS-BRIDGE.md)).

## Install

> [!WARNING]
> Experimental software that modifies the vehicle's head unit. Installation or use may cause an inoperable head unit,
> unexpected restarts, or loss of other functionality. Read the [disclaimer](#disclaimer-and-limitation-of-liability)
> and the [known limitations](#known-limitations) before proceeding.

1. **Download the installer** from [Releases](../../releases). On Windows use the `.exe`, on other systems the
   `-python.zip` ([how to run it](installer/README.md#without-the-app-windows-macos-linux)).
2. **Connect the laptop** with the ENET cable and turn the ignition on.
3. **Run the installer**, enter the NBT's IP address and the root password, and click **Install / Update**. Every file
   shows up as `write` (copied and checked) or `same` (already on the head unit). If it ends with **Slot A is
   complete** (or B) and **Done. Now restart iDrive …**, everything went fine.

   A line starting with **Error:** means the install stopped there. Your current version keeps running, and the
   half-copied one is never started.
   - **Failed while copying** (`Read-back mismatch`, `Command failed`, `Timeout`): click **Install / Update** again. It
     continues where it stopped and skips the files that are already fine.
   - **Failed before copying** (`No connection`, `Login failed`, `Unsupported head unit`): check the cable, the
     ignition, the IP address and the password, then try again.
   - **Payload damaged**: the download is broken, so download the installer again.
   - **Still not working:** click **Save diagnostic logs** and attach the zip to a
     [bug report](../../discussions/new?category=bug-reports).
4. **Restart the head unit** with **Reboot head unit** in the installer. You can also hold the power button for 30–60
   seconds, but that doesn't work on every unit.
5. **Plug in your phone.** CarPlay / Android Auto opens by itself the first time a phone connects after the car starts.
   After that, **hold BACK** on any iDrive screen to open it again; MENU takes you back to iDrive.

**Updating:** run the installer from the new release the same way. Your settings stay.

**Removing:** click **Uninstall** in the installer, then restart the head unit.

The installer only writes to its own two folders, checks every file it copies and never saves your password. It keeps
two versions side by side, slot A and slot B, so a new version never overwrites the one you're running. You can switch
between them on the About page (OPTION on the CarPlay / Android Auto page, then Settings > About); the other version
starts after a reboot. If a new version crashes before it has run for 2 minutes, it's skipped from then on and the
other one starts instead. If iDrive doesn't come up properly, a USB stick with a `disable_aacp.txt` file on it switches
the whole thing off ([details](installer/README.md#slots-and-the-usb-stick)).

## Known limitations

- Off-the-shelf wired-to-wireless CarPlay adapters do not work: they need a USB role switch the NBT cannot do
  ([docs/WIRELESS.md](docs/WIRELESS.md)). Wireless CarPlay needs the bridge board instead.
- Phone calls: "Maintain Bluetooth" (Advanced, unticked by default since 2026-12-03) ticked keeps them over Bluetooth as
  before; unticked tries CarPlay's calls
  without Bluetooth, through the car's own call audio ([docs/CARPLAY.md](docs/CARPLAY.md); not car-tested yet). Then
  the steering wheel's PHONE key shows the iPhone's recent calls in the instrument cluster, with the call screens
  there too ([docs/CLUSTER-LISTS.md](docs/CLUSTER-LISTS.md); not car-tested).
- After changing the picture mode or the decoder, the picture comes back only after a system restart (the iDrive page
  asks for it).

## Reporting problems

Click **Save diagnostic logs** in the installer and attach the zip to a
[bug report](../../discussions/new?category=bug-reports) in Discussions; the form asks for the car, the NBT version and
the phone. How a release works on your car as a whole goes to
[Compatibility Reports](../../discussions/new?category=compatibility-reports).

## Documentation

| Document | Content |
|---|---|
| [docs/CARPLAY.md](docs/CARPLAY.md) | Wired CarPlay on the NBT: USB, authentication chip, iAP2, AirPlay |
| [docs/WIRELESS.md](docs/WIRELESS.md) | Wireless adapters: what works, what does not and why |
| [docs/WIRELESS-BRIDGE.md](docs/WIRELESS-BRIDGE.md) | Wireless CarPlay through a Radxa ZERO 3W bridge board |
| [docs/DECODER.md](docs/DECODER.md) | Picture path, settings files, hardware decoding, trip computer widget |
| [docs/CLUSTER-LISTS.md](docs/CLUSTER-LISTS.md) | The instrument cluster's lists: CarPlay's calls, the track, the overlay menu |
| [docs/FORK-CHANGES.md](docs/FORK-CHANGES.md) | Controller, steering wheel, audio sources, microphone and iDrive page in detail |
| [docs/ANDROID-AUTO.md](docs/ANDROID-AUTO.md) | Development log of the Android Auto USB and TLS bring-up |
| [src/README.md](src/README.md) | Which program on the head unit comes from which source files |
| [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md) | Setting up the QNX 6.5 toolchain, building, working on the car |
| [docs/CAR_INPUTS.md](docs/CAR_INPUTS.md) | Values the code still needs from the car (`CAR-INPUT(...)`), and how to collect them |
| [docs/WORKFLOW.md](docs/WORKFLOW.md) | Everyday build, install and debug commands |
| [CONTRIBUTING.md](CONTRIBUTING.md) | How to contribute |

Everything builds from this repository with one command and the QNX SDP 6.5.0 toolchain: `python scripts/build_all.py`;
`python scripts/build_all.py --install` also installs it on the car and reboots the head unit
([docs/DEVELOPMENT.md](docs/DEVELOPMENT.md#building-everything)).

## Credits and license

- Android Auto protocol core and parts of the controller code: **NBT-AAD** by nanaisu
  ([Sq00ky/Supra-iDrive6-Android-Auto](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)).
- The project this fork is based on: [JayJay3071/nbt-android-auto](https://github.com/JayJay3071/nbt-android-auto).
- The CarPlay USB route follows [xcertplay](https://github.com/shilapi/xcertplay).

Licensed under the [PolyForm Noncommercial License 1.0.0](LICENSE): free for private and other noncommercial use,
**no commercial use**. CarPlay (`nbt_carplay`), the decoder (`nbt_decoder`) and the other files listed in
[NOTICE.md](NOTICE.md#gplv3-parts) are licensed under the [GNU GPL version 3](LICENSE-GPL-3.0.txt). Third-party
notices (Mbed TLS, FFmpeg, lwIP, Monocypher): [NOTICE.md](NOTICE.md).

Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)

## Disclaimer and limitation of liability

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
