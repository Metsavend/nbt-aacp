# NBT CarPlay / Android Auto installer

Installs CarPlay and Android Auto on an original BMW NBT, over the network cable (SSH) or with a USB stick. Step by step for
both ways: [the main README](../README.md#install). This page has the details behind it.

Afterwards hold <kbd>BACK</kbd> on any iDrive screen, or open <kbd>MENU</kbd> → **Multimedia** → **CarPlay / Android Auto**. The
installer's window is in German or English, following the computer's language. The SSH password is not stored anywhere.

| | Needs SSH on the NBT | Needs REMOTE_HMI coded |
|---|---|---|
| **USB stick** | no | yes, or tick **Install with SRM** |
| **Network cable (SSH)** | yes | yes, or tick **Install with SRM** |

The USB stick doesn't unlock SSH, it only installs this plug-in.

## SSH access

Only for the SSH way. The stock NBT does not accept SSH logins, so SSH has to be unlocked once:

- with the installer's own **Open SSH** button (network way), over the ENET cable, no other tool needed. It accepts
  only the original, locked NBT, saves the unit's original state on the PC first, and reports success only once a real
  SSH banner answers on port 22. **Close SSH** restores that saved state; on a unit this installer did not open it
  forces the stock locked state instead. On the command line: `--cli ssh-open` / `--cli ssh-close` / `--cli ssh-state`
  (see [NOTICE.md](NOTICE.md) for the licence and credit). It does not change the firewall or run any command on the
  unit;
- with **FeatureInstaller**. It can take several attempts, and the last step sometimes reports errors although SSH
  works: test the connection afterwards, e.g. `ssh root@169.254.199.99`;
- with a USB file made by HU Tool: SSH then answers on port `31`. What it leaves in `/var/opt/sys/srm.cfg` switches the head unit's
  firewall off every 15 seconds and breaks ConnectedDrive ([found by PCichowczyc](https://github.com/JayJay3071/nbt-android-auto/issues/195#issuecomment-7911097129)):
  get SSH on port 22 working, then rename that file;
- or yourself through the debug serial port: [../docs/SSH-ACCESS-SERIAL.md](../docs/SSH-ACCESS-SERIAL.md).

The root password is given in this forum thread (about the NBT Evo in the Toyota Supra):
[SSH access guide (supramkv.com)](https://www.supramkv.com/threads/ssh-access-guide-supra-nbtevo-headunit.24190/).

Unlocking SSH changes the head unit's configuration. Like everything here, you do it at your own risk.

## Use

1. Start the installer:
   - Windows: the `-windows.zip` from [Releases](https://github.com/valinet/nbt-aacp/releases/latest) (up to 2026.12.29.199 the
     `.exe`): unpack all of it, then start `NBT-AndroidAuto-Installer.exe` in it
   - macOS, Linux: the `-python.zip` from there, [run with Python](#without-the-app-windows-macos-linux)
2. Choose **USB stick** or **Network cable (SSH)**. **Advanced** shows the slot (the one not in use by default, or A/B) and, for
   SSH, the address, the port and the user. The line under the buttons says what was done and what comes next; **Show log** has every step.
   - USB: plug the stick in, it's found by itself (or browse to a folder), and click **Write USB update** (writes `UPD12345.BIN`).
     A stick that isn't FAT32 is formatted, after a question that names it. Then plug the stick into the car and
     start **Settings > Software update** in iDrive. The error it reports is expected: the file isn't signed by BMW, and iDrive only
     checks that after unpacking it. **Uninstall** in USB mode writes an uninstall-only `UPD12345.BIN` to the same target.
   - SSH: connect the laptop to the car with the ENET cable, ignition on. **Car** and **SSH** show by themselves whether the car is
     there and whether SSH is open (**Check SSH** reads it again). Click **Open SSH** if it's closed, enter the password and click
     **Install / Update**. The head unit's address and the port (22, 31 or 8000) are found by themselves.
   - In iDrive, **Settings > System > Uninstall** asks for confirmation and queues the same uninstall request before
     rebooting the head unit (removed on the next start).
   Tick **Install with SRM** when the head unit does not have `REMOTE_HMI` coded; the installer then
   also writes `/var/opt/sys/srm.cfg` and `libnbt_aa_guard.so` so SRM preloads the guard into `HmiMain3D` before
   iDrive starts. The hook is part of the slot (`slot-<a|b>/libnbt_aa_hook.so`). A `srm.cfg` that is already there is
   replaced: with HU Tool's, SSH on port 31 is gone from the next start on.
3. Restart the head unit: **Reboot head unit** (ENET cable and ignition on, no SSH needed; after an SSH install the installer asks
   by itself), or [let the car go to sleep](../docs/TROUBLESHOOTING.md#restarting-the-head-unit).
4. Plug in the phone and tick it once: hold <kbd>BACK</kbd>, <kbd>OPTION</kbd>, **Settings > Connections**. From then on it comes up by itself at
   the first connection after the car starts.

**Update:** run the installer of the new release the same way; settings are kept. The installer stages the update
and the boot service applies it before the plugin loads on the next start. **Uninstall** (SSH or USB) queues the same
uninstall request; the next start removes the two installed folders, the SRM guard and our `srm.cfg` (if present;
one that isn't ours stays) and any legacy global hook. **Save diagnostic logs** downloads the logs as a zip, e.g. for a
bug report.
Street names, phone names and numbers, device addresses, the Wi-Fi name and the VIN are removed from it where the
installer knows them (`privacy.txt` in the zip lists the places); still look through the zip before you post it.

## Slots and the USB stick

The NBT keeps two complete versions, **slot A** and **slot B**. An install goes into the slot that is not running, so
the version you had stays next to it; the **Slot** field (`--slot a` / `--slot b` on the command line) chooses one,
e.g. to keep a version you trust in A and try new ones in B. The new slot is used from the next start of iDrive.
iDrive's **Settings > System > About** shows the version in each slot and which one is in use, and switches to the other one
with **Reboot and use slot B** (or A).

A newly installed slot whose start did not run 2 minutes (iDrive or the head unit went down) is taken for broken and
not started again: the other slot is started instead, or nothing when that one is empty or broken too. About shows
it. Choosing a slot again (About, installing into it) gives it another try. Reboots through the page, the installer
and `nbt_reset` do not count; resetting the head unit by hand within 2 minutes of iDrive's start does. Once a slot has
run 2 minutes, this check is over for that version: later short starts (the car woken by a door and asleep again)
do not count. Installing into the slot starts the check again.

If iDrive does not come up properly, a **USB stick** (FAT32) switches this project off without a laptop: put a file
named `disable_aacp.txt` at its root (its content does not matter; Windows Explorer, when it hides extensions, shows it
as `disable_aacp`), plug the stick into the car's USB port and restart iDrive. While the stick is in, nothing of this
project is loaded (no page, no service), whatever else is set. The stick is only looked at, never written to. Take it
out and restart: everything is as before. Not tried in the car yet: whether the NBT has mounted the stick
(`/fs/usb0`) by the time iDrive loads the plugin.

## What is written to the NBT

| Folder | Content |
|---|---|
| `/var/opt/hmi/data/rw/NbtAndroidAutoRT/` | Settings files, CarPlay pairing (`carplay/`), `logs/`, `snapshots/`, the slot file `slot`, and the two slots `slot-a/` and `slot-b/`: each a complete version (the iDrive plugin and its pages, its `libnbt_aa_hook.so`, `boot.sh`, the programs, the certificates) |
| `/var/opt/hmi/data/rw/Plugins/NbtAndroidAuto/` | The small loader iDrive loads, which loads the plugin of a slot, and its manifest |
| `/var/opt/sys/` (only with **Install with SRM**) | `srm.cfg`, `libnbt_aa_guard.so`: SRM's config and global preload guard; the matching hook is in the slot |
| `/var/opt/hmi/data/rw/NbtAndroidAutoUpdate/` | transient staged package + request applied by the boot service on the next start, then removed |

Every SSH file is written as `.tmp` first, read back, compared byte by byte and only then renamed. Installs are
staged under `NbtAndroidAutoUpdate/` and the `request` file is written last, so a lost connection or interrupted USB
extraction is never applied; on the next start, the boot service swaps the target slot as a whole, leaving the other
slot untouched as fallback, and swaps the loader and manifest together. No other system file is changed. In memory only,
gone at the next reboot: the loader's link `/fs/ram3/nbt-aa-slot` to the running slot; at every boot `boot.sh` links the CarPlay call library as the car's
hands-free engine's `/opt/speech/lib/liba2i_client.so` (process manager link, docs/CARPLAY.md; only with Settings > Connections > "Keep phone
connected" on Always), and the service keeps
its state in `/fs/ram3` and `/dev/shmem`. After **Uninstall**, reboot the head unit: the hands-free engine keeps the
library loaded until then (it only passes the car's audio through while no CarPlay call runs).

## Without the app (Windows, macOS, Linux)

```
pip3 install "paramiko>=3.4,<4"
python3 nbt_aa_installer.py
python3 nbt_aa_installer.py --cli install [--srm] [--slot a|b]
python3 nbt_aa_installer.py --cli install --method usb --drive E:\ --slot a [--srm] [--format]
python3 nbt_aa_installer.py --cli uninstall --method usb --drive E: [--format]
python3 nbt_aa_installer.py --cli reboot --method usb
```

The first line installs paramiko (version 4 no longer supports the NBT's old `ssh-rsa`), the second opens the window,
the third installs from the terminal (`--slot a` / `--slot b` the slot);
`--cli reboot` reboots the head unit (over SSH via `nbt_reset`, clearing the running slot's `unproven` mark; with `--method usb`, without a password or when `nbt_reset` is not installed yet, by a direct HSFZ UDS 11 01 reset over ENET). The `payload/` folder must be next to the script.

## For developers

- `python installer/make_payload.py [version]` collects the build's files into `installer/payload/`, with
  `manifest.json` (SHA-256 per file): `slot/` the files of a slot (target `{slot}/<name>`), `plugin/` the loader and
  the manifest, `rt/` the files both slots share. The folder is not checked in.
- The package version, which the installer writes into the slot (`version`) and Settings > System > About shows, is named as
  the GitHub builds name it: `2026.12.07.17-b345a1ff` there (UTC date, run number, 8 characters of the commit),
  `2026.12.07-b345a1ff` from a build here; then `+CLEAN` when the working tree had no change and the commit is on
  GitHub, else `+DIRTY` (modified or new files, or commits not pushed yet). `make_payload.py` without a version
  makes it so; `build_all.py` makes it before it builds.
- `installer/build_windows.ps1` builds the Windows installer (a folder with the .exe), `installer/build_mac.sh` the app on a Mac.
- For tests in a QNX VM there are hidden options `--key <ssh-key>` and `--root <test folder>`, which install below a
  test folder instead of the system.
