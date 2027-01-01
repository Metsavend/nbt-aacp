# Troubleshooting

- [The phone is there, but nothing starts](#the-phone-is-there-but-nothing-starts)
- [CarPlay keeps dropping](#carplay-keeps-dropping)
- [No music](#no-music)
- [The controller does nothing (NBT of 2012)](#the-controller-does-nothing-nbt-of-2012)
- [It isn't there at all](#it-isnt-there-at-all)
- [Restarting the head unit](#restarting-the-head-unit)
- [Holding BACK does nothing](#holding-back-does-nothing)
- [No turn arrows](#no-turn-arrows)
- [Retrofitted 6WB: no arrows](#retrofitted-6wb-no-arrows)
- [ConnectedDrive stopped working](#connecteddrive-stopped-working)
- [Installer messages](#installer-messages)
- [Your antivirus says the installer is a trojan](#your-antivirus-says-the-installer-is-a-trojan)

Not in here, or it didn't help? [Report it with the logs](../README.md#reporting-problems).

## The phone is there, but nothing starts

**The phone is plugged in or paired, but nothing starts.**

Tick it in [Settings](SETTINGS.md) > Connections, under Wired or
Wireless. For wireless see [docs/WIRELESS.md](WIRELESS.md#if-it-doesnt-connect).

## CarPlay keeps dropping

**CarPlay keeps connecting and disconnecting, or the Trust prompt disappears.**

Nearly always the cable: use a short, good
data cable straight into the car's USB port, and clean the phone's port. Then tick **Limit supplied power for connected
device** in Connections > Wired. On one 2016 F10 it took both that and a USB hub in between.

## No music

**No music, but calls and navigation voice work.**

- **NBT software of 2012** (`NBT_A12…`, `C12…`, `D12…`): no setting helps, the source for it came with BMW's software of 2013.
  [Update the NBT's software](COMPATIBILITY.md#nbt-software-of-2012).
- **NBT software of 2013:** set Sound > **Playback method** to **Legacy (F6)** and restart the head unit. NBT\_B13185A and NBT\_B13322A need it
  on v2026.12.25.154 and older, and one X3 F25 did. Builds from v2026.12.27.174 on play on Automatic.
- **Newer than that and still silent?** So far that's one X5 F15 of 2014. [Report it with the logs](../README.md#reporting-problems).

## The controller does nothing (NBT of 2012)

**The iDrive controller does nothing in CarPlay, on NBT software of 2012.**

These units speak an older version of the car's network. The
[pre-releases](https://github.com/valinet/nbt-aacp/releases) after v2026.12.25.154 speak it too, there is nothing to set. On older builds it was one line in
the slot's `boot.sh`: [how the owners did it](https://github.com/JayJay3071/nbt-android-auto/issues/203).
Music needs [newer NBT software](COMPATIBILITY.md#nbt-software-of-2012) either way.

## It isn't there at all

**There's no CarPlay / Android Auto in Multimedia, and holding <kbd>BACK</kbd> does nothing.**

It isn't running at all:
- REMOTE_HMI has to be active in the HU_NBT coding, or install again with **Install with SRM** ticked. TERMINAL_UI isn't needed:
  leave it, switching it on can turn the screen black. Some units only showed CarPlay after 6NR was added to the vehicle order.
- [Restart the head unit](#restarting-the-head-unit) after installing, and don't cut the 2-minute check short.
- Installed with a USB stick? The error iDrive shows at the end is normal: the update goes in at the next real restart.
- It stopped after a crash or a coding change? Run **Install / Update** again.

## Restarting the head unit

**A new version only goes in when the head unit really restarts.** Ignition off and on again isn't enough: it stays awake for a few
minutes. Any one of these does it, but not while the box on the screen is counting down its 2 minutes:

- **With the installer and an ENET cable**, no SSH or password needed. Ignition on and click **Reboot head unit**. The log then says `the head unit accepted the reset`. If it says
  `No gateway found`, check the cable and the ignition, and let the installer through the Windows firewall.
- **Let the car go to sleep.** Lock it, keep the key well away and wait until the Start/Stop button and the light switch are dark.
  Often that takes 3 to 10 minutes, give it 30 to be sure, or leave it overnight. Then turn the ignition on.
- **In the car**, if the CarPlay / Android Auto screen already opens: **Settings** → **System** → **Reboot**.
- **Hold the power button** for 30 to 60 seconds. Some cars don't react to it at all, then use one of the others.
- **Last resort: the battery.** With the car asleep, take the cable off the battery's negative terminal for a few minutes. The clock
  and some other settings may have to be set again afterwards. Nobody has reported needing this so far.

## Holding BACK does nothing

**It is in Multimedia, but holding <kbd>BACK</kbd> does nothing.**

Tick **BACK long press** in
[Settings](SETTINGS.md) > Interaction > Controller and steering wheel buttons.

## No turn arrows

**No turn arrows in the instrument cluster or the HUD.**

Navigation > **Show directions in cluster / HUD** has to be ticked, and
a route running. The plug-in finds out by itself which cluster it is: 6WA-extended, 6WA-full or 6WB. A
basic one doesn't show the phone's arrows yet ([which one do I have?](../README.md#clusters)). Some 6WA cars with a HUD need
one more file: [docs/CLUSTER-GUIDANCE.md](CLUSTER-GUIDANCE.md#options) lists them.

## Retrofitted 6WB: no arrows

**The 6WB was put in later, and the phone's arrows don't show up, or only small ones.**

That's the coding of the retrofit, not the plug-in. Plugging the cluster in isn't enough: until the head unit and the
cluster are both coded for it, it only shows the older, smaller layout, and the part of the screen our arrows go to is
switched off. Do this before you report it:

1. Back up the coding of both units.
2. Head unit: HU_NBT > 3000 > `KOMBI_AUFLOESUNG` to active.
3. Cluster: KOMBI > 3000 > `NAVI_NBT_ENABLE` to "NBT display" (not `kein_nbt`).
4. Did you make the files `cluster-6wa` or `hud-6wa-05`? Delete them over SSH:
   `cd /var/opt/hmi/data/rw/NbtAndroidAutoRT && rm -f cluster-6wa hud-6wa-05`
5. Restart the head unit and start a route.

- **Always both values.** With only one of them set, BMW's own arrows can go away too.
- **"But BMW's navigation shows its arrows"** doesn't mean the coding is right: it uses the smaller layout then.
- **You don't code yourself?** Send these two values to whoever put the cluster in. It's part of the retrofit.
- **You don't want it coded?** Make the empty file `cluster-6wa` in that folder with `touch` and restart. You get the small
  arrow, the distance and the street, but no lanes.

This fixed it in an F11 ([discussion 301](https://github.com/valinet/nbt-aacp/discussions/301)). Both values set, no files, and
still no arrows? Then [report it](../README.md#reporting-problems), with the logs and both values.

## ConnectedDrive stopped working

**ConnectedDrive or the car's online services stopped working.**

Seen after unlocking SSH with a HU Tool USB file: what it
leaves behind switches the head unit's firewall off every 15 seconds. It isn't CarPlay.
[The fix, found by PCichowczyc](https://github.com/JayJay3071/nbt-android-auto/issues/195#issuecomment-7911097129): make sure SSH
answers on port 22 first, then rename `/var/opt/sys/srm.cfg`. Not if you installed with SRM: then that file is ours.

## Installer messages

When the installer stops with a line starting with **Error:**, nothing breaks: the version you already had keeps
running and the half-copied one is never started. Fix what the table says and click **Install / Update** again.

| Message | What it means | What to do |
|---|---|---|
| `No connection to …` | The laptop can't reach the NBT at that address. | Check the ENET cable and that the ignition is on. If the address is right, try again: after a restart the NBT sometimes uses another `169.254.x.x` address for a while. |
| `Login failed` | The NBT answered but didn't accept the user or password. | Check the root password ([the usual one](SSH-ACCESS-SERIAL.md#enabling-ssh)). |
| `SSH is closed` | The head unit doesn't take SSH logins, as it came from BMW. | Click **Open SSH** (installer 2026.12.29.203 or newer), then go on. |
| `This is not a QNX head unit` | Something answered at that address, but it isn't a head unit. | Check the IP address. |
| `Unsupported head unit: … not found` | It's a head unit, but parts of the original NBT software are missing. | This isn't an original NBT (for example an NBT Evo), so it can't be installed. |
| `The HMI data directory is read-only` | The folder the installer writes to can't be written right now. | Restart the head unit and try again. If it stays, send a bug report. |
| `warning DSI library` or `warning DisplayManager` | A part that the controller or the picture uses wasn't found. The install carries on. | Nothing yet. If the controller or the picture doesn't work afterwards, send a bug report. |
| `warning another Android Auto solution (NbtAad) is installed` | Another Android Auto add-on is already on the unit. | Don't use both at once. |
| `Payload missing` | The installer can't find its own files. | Unzip the whole download again. For the Python version, keep the `payload` folder next to the script. |
| `Payload damaged` | A file in the download doesn't match its checksum. | Download the installer again. |
| `The package is from before the slots` | An old package. | Download the current release. |
| `Read-back mismatch` | A copied file read back from the NBT doesn't match what was sent. | Click **Install / Update** again. It carries on where it stopped and skips the files that are already fine. |
| `Command failed` | A command on the NBT returned an error. | Click **Install / Update** again. |
| `Timeout` | A command on the NBT didn't finish within 2 minutes. | Click **Install / Update** again. |
| `Refused, nothing of it sent to the head unit` | The installer's own safety check stopped a command that would have touched something outside its two folders. Nothing was sent. | Send a bug report; trying again won't help. |
| `paramiko is missing` | Python version only: a library it needs isn't installed. | Run `pip3 install "paramiko>=3.4,<4"`. |
| `only offers ssh-rsa host keys` | Python version only: paramiko 4 can't talk to the NBT's older SSH keys. | Run `pip3 install "paramiko>=3.4,<4"`. |

If the same error keeps coming back, click **Save diagnostic logs** and attach the zip to a
[bug report](https://github.com/valinet/nbt-aacp/discussions/new?category=bug-reports).

## Your antivirus says the installer is a trojan

Microsoft Defender and Bitdefender remove the Windows installer, with names like `Trojan:Win32/Wacatac.B!ml`,
`Trojan:Script/Wacatac.H!ml` or `Gen:Variant.Yogi`. We take it for a false alarm. `!ml`, `Gen` and `Heur` stand for a guess from how a
file looks, not for a virus somebody found, and ours looks suspicious: it isn't signed and it carries all the programs for the car.

It didn't come in with a new version either. The first report is from 22 December 2026, and older releases that used to be fine are
blocked now too. The one from 12 December sat on a PC with Bitdefender for over two weeks. Downloaded again on 29 December,
it was blocked at once. On that day Bitdefender blocked 22 of our 34 `.exe` releases, every one since 11 December and one before.

No antivirus company has confirmed the false alarm so far, so here is what you can do and check yourself:

- **Leave your antivirus on** and use the [Python version](../installer/README.md#without-the-app-windows-macos-linux): the same installer
  as plain text you can read. We have no report of that one being removed, and Defender left 204's alone on the PC where it removes the
  Windows zip.
- **Check your download.** `Get-FileHash <file>` in PowerShell has to show the same SHA-256 as `SHA256SUMS.txt` of that release. Then it's the file GitHub
  built from the code in this repository, each release links its build with the full log.
- **Since 2026.12.29.203** the Windows installer is a normal folder in a zip, no longer one `.exe` that unpacks itself. Bitdefender leaves it
  alone, Defender still removes the zip when you download it. It names no file inside it, and the same files unpacked pass its scan. A test
  build without any `.exe` of ours was removed just the same, so that isn't what it is after
  ([discussion 391](https://github.com/valinet/nbt-aacp/discussions/391)).
