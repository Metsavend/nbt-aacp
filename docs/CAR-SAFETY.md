# What our code can change on the car

Audit of 2026-12-07 (user, after the installer's slot cleanup ran `rm -rf <slot>/.` and `rm -rf <slot>/..` on the
car: it removed the slot it had just written). Every delete, move, process stop and write outside our own folders
that the code at this commit can do on the head unit, from reading the sources (`grep` for `rm`, `mv`, `unlink`,
`rename`, `rmdir`, `slay`, `kill`, `ln`, `pathmgr_symlink`, `system`, file opens for writing). Keep it current when
such code changes.

Our places:
- the package folder `/var/opt/hmi/data/rw/NbtAndroidAutoRT` (settings, slots, CarPlay pairing, logs);
- the plugin folder `/var/opt/hmi/data/rw/Plugins/NbtAndroidAuto` (the loader and its manifest);
- RAM: `/fs/ram3/nbt-*` and the runtime folder `/fs/ram3/nbt-aa-native` (gone at every restart).

## Deletes and moves

All of them name fixed files or folders in our places, except the four that work from a listing (marked).

| Who | What |
|---|---|
| installer: install | the slot's `.tmp` files after a failed read-back; `plugin.new` / `plugin.old` (its staging, in the package folder) and the plugin folder swapped by two renames; **files in the slot that the package does not have (from a listing: since patch 77 without `.` and `..`)**; the slot's mark and `proven`; in the package folder the old layout's program files by their names from the package, `disabled`, `gateway`; the running slot's mark (`/fs/ram3/nbt-aa-slot/unproven`) |
| installer: uninstall | the loader's RAM link and info (`/fs/ram3/nbt-aa-slot`, `nbt-aa-slot-info`), then **the two folders** (by design: Uninstall removes what it installed, settings and pairing included) |
| boot.sh | flag and mode files in the runtime folder and the package folder (`a2i-shim.trying`); `logs.prev`, then `logs` renamed to `logs.prev`; `/fs/ram3/nbt-aa-logging`; its copies of `nbt_wifi`, `nbt_iapgate` and `wifi.sock` in the runtime folder |
| restart.sh | the picture mode files in the package folder (after `cd` into it, the script stops if that fails); **snapshots beyond the newest 5 (from the glob `snapshots/restart-*.txt`)**; `service.lock` |
| native_service | its runtime files and FIFOs (relative names, its folder is `/fs/ram3/nbt-aa-native`), `/fs/ram3/nbt-aa-*` state files; **logs over their limit (`log_limit`: once half of `/fs/ram3` is used, 6 MB in its folder and 2 MB for `/fs/ram3/nbt-*.log`; 10 MB in the persistent `logs`): the biggest is shortened; only files with `.log` in the name** |
| plugin (in HmiMain3D) | settings files (fixed names) on a tick or "Reset values", and nbt_wifi's `wifi.ap` when wireless or the head unit's own Wi-Fi is switched off; the slot file and a slot's mark; `/fs/ram3/nbt-aa-*` request and state files |
| nbt_wifi (local wireless mode) | its socket `/fs/ram3/nbt-aa-native/wifi.sock` (a stale one at its start); writes `wifi.psk` (a made passphrase) and `wifi.ap` (its network, when it changed) in the package folder through `.tmp` + rename |
| nbt_knob, nbt_decoder, nbt_carplay, oneplus_native, decode_runner, nbt_reset | `/fs/ram3/nbt-*` files by name; nbt_knob also `panel-at-start`, `decoder.panelsize`, `decoder.panelpage2`, `decoder.altoverlay` in the package folder (the cluster's overlay menu); oneplus_native also `aa-chacha20-phones` there through `.tmp` + rename (16 lines at most, only when what it knows about a phone changes); nbt_reset the running slot's mark |
| accessory_window `--selftest` | its own fixture folder in `/tmp` (only that test mode) |

The installer itself refuses, before sending, any command that changes files outside our places, has `.` or `..`
in a path, a wildcard or a variable, a relative path without a `cd` into our places (a `cd` holds only for what
follows it with `&&`), or stops a program not ours; also any program it does not run itself, a command
substitution, and a shell operator it does not follow, quoted ones included
(`refused()` in `installer/nbt_aa_installer.py`; `installer/test_installer_guard.py`, also in CI). `--dry-run`
(`build_all.py --install --dry-run`, `nbt_aa_installer.py --cli install --dry-run`) sends only commands that read
and prints the others.

## Processes stopped

| Who | Which |
|---|---|
| native_service | its own children (each in its own process group: SIGTERM, SIGKILL after 5 s) |
| native_service (Android Auto, old hardware video path) | `NmeCmdLine` by name: our copy of BMW's player started by decode_runner; the stock player does not run `NmeCmdLine` (it goes through mme / io-media-cinemo), but `slay` by name would also end one of BMW's if it ran |
| decode_runner | its own child |
| restart.sh, installer uninstall | `native_service`; boot.sh and uninstall `nbt_cluster` (ours) |
| boot.sh | `nbt_wifi`, `nbt_iapgate`, `nbt_btlink` (ours, by name: those a killed native_service left), and with a stale `service.lock` also the service's other programs (ours) |
| **nbt_carplay** (`cp_usb.c`, `end_ipod_handlers`) | **the car's own iPod handler of the connected iPhone**: processes whose command line has `-dipod` and the iPhone's `busno=` / `devno=`, SIGTERM, SIGKILL after 3 s; only when the iPhone was plugged in before and those handlers hold its USB interfaces, so CarPlay can use them. The one stock process our code stops |

Never: natp, io-nme, HmiMain3D, WalServer or any other stock process (docs/DEVELOPMENT.md, safety rules).

**nbt_btlink** (the same mode, only while a phone is ticked for wireless) registers two services with the car's Bluetooth
stack (memory only, taken back when it ends; the car's own registrations are not touched, and the iPhone's service is
registered only when wireless starts, so a car coded for its own comes first) and opens links to phones ticked for wireless only. It never closes the
stack (`BSS_GAP_Close`).

**nbt_iapgate** (local wireless mode, docs/WIRELESS-LOCAL-WIFI.md) stops no process but **refuses stock processes the
iPhone's Bluetooth iAP channel**: registered in front of `/dev/IAP1` (process manager, memory only), it answers an open
from any process other than nbt_carplay with EACCES (BMW's iPod driver, `io-fs-media`, then does not get the iPhone
over Bluetooth; car 2026-12-15); processes whose name cannot be read are let through. It runs only while the USB Wi-Fi stick is the mode;
stopped (or killed), `/dev/IAP1` is BMW's alone again.

## Outside our places

| Who | What |
|---|---|
| boot.sh (Maintain Bluetooth on only) | `ln -sP` of our shim as `/opt/speech/lib/liba2i_client.so`: a process manager link, in memory until the next restart; the file on flash is not touched |
| aa_loader (in HmiMain3D) | the link `/fs/ram3/nbt-aa-slot` to the running slot (process manager, memory) |
| nbt_reset (Reboot) | UDS 11 01 (reset) to the head unit's own diagnostic server |
| nbt_hwvideo (old hardware video path) | commands to the display manager device (`/dev/DisplayManager:0`), no file |
