# Development guide

This page explains how the pieces are built and how to work on the car safely. **One command builds every program of
the installed package** with the QNX SDP 6.5.0 toolchain on your PC: `python scripts/build_all.py`, and with
`--install` it also installs it on the car and reboots the head unit (see [Building everything](#building-everything)).
Built from this repository, the programs are byte-identical to the ones in installer 2026.11.10.2 (details below).

## What you need

- A Windows PC with Python 3.8+. Git is not needed: the build fetches its own (MinGit).
- The **QNX SDP 6.5.0** toolchain for Windows hosts and its license, see [The local folder](#the-local-folder).
- An NBT with SSH root access. Two libraries have to be copied **from your own NBT** for linking the plugin. They are
  BMW software: never commit or publish them.

Private files belong in `local\` and build output in `build\`; both are ignored by git.

## The local folder

`python scripts\build_all.py` checks these first; all are required. When one is missing, it prints the list (green
check: there, red cross: missing) and stops. CI takes the same files from `local.7z`, see
[Building on GitHub](#building-on-github).

| In `local\` | What |
|---|---|
| `QNX650\` | the QNX SDP 6.5.0 toolchain, unless it is installed in `C:\QNX650` |
| `qnxconfig\` | its license, unless it is installed in `C:\Program Files (x86)\QNX Software Systems` |
| `hmi-libs\libAppFramework.A.so`, `hmi-libs\libCoreFramework.A.so` | the two HMI libraries from your car |
| `pem\cert.pem`, `pem\key.pem`, `pem\ca.pem` | the Android Auto TLS identity, for the installer payload |
| `password.txt` | the car's SSH password, for `--install` |

Realtek's Wi-Fi firmwares and their licences (`wifi\rtl8821aufw.bin` and `wifi\rtw8822b_fw.bin`) are fetched
automatically into `local\wifi\` by `scripts\local_setup.py` from pinned FreeBSD / `linux-firmware` commits and
verified by size and SHA-256 ([WIRELESS-LOCAL-WIFI.md](WIRELESS-LOCAL-WIFI.md#firmware)); nothing needs to be placed
there by hand.

Set the SSH shortcut of [WORKFLOW.md](WORKFLOW.md#ssh-shortcut) (`%CAR%`) for the commands below, and run them in
`cmd` in the repository folder.

### The toolchain: `C:\QNX650` or `QNX650\`

1. Download [QNXSDP65.7z](https://archive.org/download/qnxsdp-65.7z/QNXSDP65.7z) and unpack it: it holds an ISO.
2. Open the ISO and run `qnxsdp-6.5.0-x86-201007091524-win32.exe`.
3. Install to `C:\QNX650`.
4. At the end the wizard may hang on a blank page: the toolchain is installed by then, close the wizard.

The build finds it in this order: the folder named in the variable `NBT_QNX650`, then `C:\QNX650`, then
`local\QNX650` (a copy of the installed folder, e.g. on a PC without the installer, and in CI):
```
robocopy C:\QNX650 local\QNX650 /E
```

### Its license: installed or `qnxconfig\`

The installer puts the license into `C:\Program Files (x86)\QNX Software Systems\license\`. `qcc` stops with "license
check failed" without it. The build finds it in this order: the folder named in `QNX_CONFIGURATION` (the folder that
contains `license\`), then `C:\Program Files (x86)\QNX Software Systems`, then `local\qnxconfig` (a copy):
```
robocopy "C:\Program Files (x86)\QNX Software Systems" local\qnxconfig /E
```

### `hmi-libs\`: the two HMI libraries from your car

1. Check that they are where the HMI loads them from:
```
%CAR% "ls -l /opt/hmi/lib/libAppFramework.A.so /opt/hmi/lib/libCoreFramework.A.so"
```
2. Make the folder:
```
mkdir local\hmi-libs
```
3. Copy both (read only on the car):
```
%CAR% "cat /opt/hmi/lib/libAppFramework.A.so" > local\hmi-libs\libAppFramework.A.so
```
```
%CAR% "cat /opt/hmi/lib/libCoreFramework.A.so" > local\hmi-libs\libCoreFramework.A.so
```

### `pem\`: the Android Auto identity

The three files are in `payload/rt/` of an official release of the project this fork is based on, e.g.
[NBT-AndroidAuto-Python-2026.11.28.zip](https://github.com/JayJay3071/nbt-android-auto/releases/download/v2026.11.28/NBT-AndroidAuto-Python-2026.11.28.zip)
from [JayJay3071/nbt-android-auto](https://github.com/JayJay3071/nbt-android-auto/releases).

1. Download it:
```
curl -L -o local\jayjay.zip https://github.com/JayJay3071/nbt-android-auto/releases/download/v2026.11.28/NBT-AndroidAuto-Python-2026.11.28.zip
```
2. Make the folder:
```
mkdir local\pem
```
3. Take the three files out of it:
```
tar -xf local\jayjay.zip -C local\pem --strip-components=3 NBT-AndroidAuto-Python-2026.11.28/payload/rt/cert.pem NBT-AndroidAuto-Python-2026.11.28/payload/rt/key.pem NBT-AndroidAuto-Python-2026.11.28/payload/rt/ca.pem
```

### `password.txt`: the car's SSH password

For `--install`, which installs on the car without asking. The first line is the root password, usually `ts&SK412`:
```
echo ts^&SK412>local\password.txt
```

### `arrows\`: guidance shapes for the cluster (optional)

nbt_cluster draws the arrows with the navigation's own guidance shapes: first from the head unit's navigation
(`/fs/sda0/opt/nav/<region>/bin/gvStyleDB`), then from a copy built into it from `arrows\` (that `bin` folder's
`gvStyleDB\...`, as in the car); without either, its own shapes. Your car's are BMW's: for testing, never shipped.

### Fetched by the build itself

Once, into `local\`: NBT-AAD at commit 41975f2 (`reference-nbt-aad\`; keep it unmodified, the build applies our
changes to a copy), Mbed TLS, FFmpeg (its compiled libraries are kept in `ffmpeg-lib-<key>\` and reused), yasm, the
CarPlay libraries, FreeBSD's `sys/dev/rtwn` at commit c87fbaa73f68 for `nbt_wifi`'s headers
(`freebsd-src-c87fbaa73f68\`: only that folder; `scripts/wifi_deps.py` applies `patches/freebsd-rtwn-headers.patch` to a
copy), and MinGit 2.56.1 (`mingit-2.56.1\`: Git for Windows' portable build, used for every git call of
the build). All are pinned and checked (commit, SHA-256); nothing is installed. yasm (`yasm-1.3.0-win64.exe`) needs the
Visual C++ 2010 x64 runtime (`MSVCR100.dll`); without it the build stops with that message instead of building
`nbt_decoder` (the GitHub workflow installs it with `choco install vcredist2010`).

To compile something by hand, in `cmd` (the same variables the build sets; with the toolchain in `C:\QNX650` and the
license where the installer puts it):
```
set QNX_HOST=C:\QNX650\host\win32\x86
```
```
set QNX_TARGET=C:\QNX650\target\qnx6
```
```
set QNX_CONFIGURATION=C:\Program Files (x86)\QNX Software Systems
```
```
set PATH=%QNX_HOST%\usr\bin;%PATH%
```
```
qcc -V4.4.2,gcc_ntox86 -O2 -Wall -Wextra src\hello_nbt.c -o hello_nbt
```

## Building on GitHub

`.github/workflows/build.yml` builds everything on each push on a GitHub-hosted Windows runner (not when a push only
changes docs, Markdown or the issue and discussion templates; `installer/README.md` still counts) and uploads the
programs, the plugin resources and the build log as an artifact (the run's page, "Artifacts"), and the Windows installer
of that build as another, `NBT-AndroidAuto-Installer-<run>-<commit>` (GitHub packs it into a ZIP). The runner fills
`local/` from one encrypted archive, `local.7z`, and runs `scripts/build_all.py`, as on a PC.

`local.7z` holds the files of [The local folder](#the-local-folder) (not in the repository; at the top of the
archive or in one folder): `QNX650\`, `qnxconfig\`, `hmi-libs\`, `pem\` and `password.txt` (Wi-Fi firmwares are fetched
automatically by the build). An installed toolchain and license are copied into `local\` first (the `robocopy` lines
above). Packed in `local\` with 7-Zip into `local.7z` next to it (ignored by git), AES-encrypted, file names hidden too
(`-mhe=on`; `-p` asks for the password):

```
cd local
```
```
"C:\Program Files\7-Zip\7z.exe" a -mhe=on -p ..\local.7z QNX650 qnxconfig hmi-libs pem password.txt
```

Upload it where the runner can download it, e.g. as an asset of a release. To use it on a PC: extract it into
`local\` in the repository folder (7-Zip: "Extract to local\"). Repository secrets (Settings > Secrets and variables >
Actions > Secrets):

| Name | Value |
|---|---|
| `VM_ARCHIVE_URL` | where `local.7z` is downloaded from (the name is from when it held a VM disk) |
| `RES_7Z_PASSWORD` | its password |

On the default branch the workflow also publishes a pre-release `v<date>.<run number>-<first 8 characters of the commit>`:
the Windows installer `NBT-AndroidAuto-Installer-<version>-windows.zip` (a folder with the .exe, the payload beside it; built with
`installer/build_windows.ps1`), the Python installer (`nbt_aa_installer.py`, `requirements.txt`, its README and
the `payload/` made by `installer/make_payload.py --built`) as one ZIP, and `SHA256SUMS.txt`. The description links every commit since the previous release of the workflow.
GitHub adds the source archives to every release itself. Once a pre-release has proven itself in a few cars, one of us
makes it the latest release: **Edit** on its page, untick **Set as a pre-release**, tick **Set as the latest release**.

The workflow runs on pushes and by hand ("Run workflow"), never for pull requests, so other people's code never gets
the secrets.

## Building everything

Which program is built from which files: [src/README.md](../src/README.md).

Once: fill [the local folder](#the-local-folder). Then, with the laptop on the car's ENET cable and the ignition on,
build, install on the car and reboot the head unit in one command:

```
python scripts\build_all.py --install
```

It logs in to the head unit first (root, the password from `local\password.txt`), so a wrong password or a missing
cable stops it before the build; then it builds, makes the payload, installs it as the installer does (files with the
same content are not written again) and reboots the head unit with `nbt_reset` (UDS 11 01 to the head unit's own diagnostic server). It needs paramiko 3.x
(`pip install "paramiko>=3.4,<4"`). `--car <ip>`: another head unit address (default `169.254.199.99`); `--port <n>`:
its SSH port (default 22; an F31 2013 NBT_B13185A has it on 31, logisk, PR 113); `--force`: write every file, also the
unchanged ones.

Only build (no car needed):

```
python scripts\build_all.py
```

`--compare installer\payload` compares the result with an installer payload (for example unpacked from a release
ZIP); `--version` sets the start of the package version, `+CLEAN` or `+DIRTY` follows (default:
`<UTC date>-<commit>`, see [installer/README.md](../installer/README.md#for-developers)); `-j N` runs N compilers at once (default: one per
CPU). It prints how long each part took and leaves:

- `build/qnx-build-<time>/programs/` - all programs for the head unit, plus `boot.sh` / `restart.sh`
- `build/qnx-build-<time>/plugin-resources/` - plugin XML, manifest and the text/image ZIPs
- `build/qnx-build-<time>/build.log` - every compiler command and its output, with the comparison table
- `build/qnx-build-<time>/work/` - the sources as they were compiled
- `installer/payload/` - the installer payload, with the three `.pem` files in `local\pem\`

### Testing the menus in the BMW NBT Emulator

[BMW-NBT-Emulator](https://github.com/DAviS0d/BMW-NBT-Emulator) runs the original NBT firmware in QEMU on Windows.
It is the submodule `modules/BMW-NBT-Emulator`, next to [ChairPlay](https://github.com/NumberOneBot/ChairPlay)
(`modules/ChairPlay`, a CarPlay receiver on the PC). Our changes to both are patches, `patches/emulator/` and
`patches/chairplay/`, numbered in the order they were made. `build_all.py` puts the iDrive plugin into a copy of the
emulator's native-profile image and starts it, so the menu entry, the page, the settings and the focus handling can be
tried without a car:

```
python scripts\build_all.py --emulator
```

It checks the submodules out the first time, fetches the emulator's image (Git LFS) and applies the patches that are
not applied yet; `.gitmodules` has `ignore = dirty`, so the patched modules do not show as changed. `--emulator
<folder>` uses another emulator folder as it is. It works together with `--install`.

`--coding NAME=VALUE ...` changes iDrive's coding for that run, with HmiMain3D's parameter names and values (the
emulator's table `work/graphics-port/syset-native/hmi_native_coding_schema.json`), e.g. the menu entry with
`--coding CARSHARING=1`, or `--coding REMOTE_HMI=off A4A_REMOTE_APPS=0`. A value is a number or one of the
parameter's names (`aktiv`, `nicht_aktiv`, `restricted`, `sia`, ..., also `on` / `off`). A copy of the emulator's NCD
with them goes to `local\emulator\coding.ncd`, and its coding step uses it. Only iDrive sees this coding: the
emulator runs no Connectivity (so `ENT_BTAS_IAP` does nothing there).

- Git LFS must be installed (the image is otherwise a 134-byte pointer). Close the emulator before building: a running
  emulator stops the deploy.
- Only the plugin goes in: the emulator has no USB, no network and no car, so the service programs are not included
  and the page shows no phone session.
- The emulator's own tools build the image copy into `local\emulator\native_aa.ifs`, and its viewer is started with
  that image. Don't publish the image.
- The plugin's log (`/fs/ram3/nbt-aa-plugin.log`) is a link to the emulator's serial port there: each line is in the
  run's `serial_com1.log` (newest `work\graphics-port\hmi-runner\runs\run-*` folder of the emulator) as soon as the
  plugin writes it, so a test can wait for a line instead of a fixed time. 45 s after the HMI starts, the listing of
  `/fs/ram3`, the slot info and the HMI's trace file are copied there too, between `NBT_AA_PLUGIN_LOG_BEGIN` /
  `NBT_AA_PLUGIN_LOG_END` and `NBT_OTF_DUMP_BEGIN` / `NBT_OTF_DUMP_END`.
- Without help the HMI creates the plugin about 2 minutes after the start (about 94 s after HmiMain3D starts). The
  cause is in the emulator (2026-12-07): HmiMain3D's thread `tHMI_Platform` (priority 11) waits on its queue with a
  timeout taken from a data item (0x1000006) that nothing provides there, so the timeout is 0 and the thread spins;
  the start thread (priority 10) got 4 ms of CPU in the first 90 s. `nbt_hmi_start` (`scripts/emulator/hmi_start.c`,
  built and started by `scripts/emulator.py` at priority 30) lowers that thread to 9 until the loader has run
  (`/fs/ram3/nbt-aa-slot-info`), then puts its priority back (left at 9 it starved later: grey main-menu entries, no
  controller). Emulator 2026-12-07: the plugin created about 10 s after HmiMain3D started (about 27 s after the
  deploy began), our page up by itself at 51 s; the main menu all white, the controller worked. Other HmiMain3D
  threads at priority 10 still keep the CPU until about 94 s, so what we start there runs at 13 (below). Supplying
  the data item as the car does would be the real fix; where it comes from is not known yet.
  Now and then `tHMI_Platform`'s name is never set (thread 15 at priority 11 without a name): `nbt_hmi_start` then
  takes the thread at priority 11 that spins (more than half of 500 ms of CPU). Until that (2026-12-07) it gave up
  after 60 s (`NBT_HMI_START ... tHMI_Platform not found`, then the thread list) and the plugin came at about 94 s as
  without it; earlier notes took those runs for "no plugin" because they did not wait so long. Not seen in a run with
  the fallback yet.
  There is no menu entry since 2026-12-06 (applicationType CarSharing): with the emulated phone the page opens by
  itself; else hold BACK (the viewer's Back button held, or Esc / Backspace held).
- The emulator runs NBT software `003_009_004`; the plugin is linked against your car's HMI libraries.
- The emulator plays the car's parts our programs talk to (`scripts\emulator.py`): nbt_knob runs there as
  native_service starts it; the iDrive controller sends its keys on MOST as the car's does
  (`scripts/emulator/ccs_controller.py`, which replaces the emulator's keyboard path), so iDrive and nbt_knob both
  get them; a CarPlay session (`/fs/ram3/nbt-aa-state`, rewritten every 2 s as native_service does:
  the plugin takes an older file as "service down" and ignores show requests). HmiMain3D's trace goes unfiltered, and
  is copied again at 260 s. nbt_knob is built with the QNX
  toolchain; its MOST client needs `libcpp.so.4`, which the emulator's image lacks: the SDK's copy is added. If
  nbt_knob does not build, only the plugin goes in. `--phone none` (on `build_all.py --emulator` or
  `scripts\emulator.py`) plays native_service without a phone instead (`--phone android` an Android Auto session).
- The stability notice (docs/DECODER.md) shows over iDrive's frame through an overlay in a copy of the emulator's GL
  bridge (`scripts/emulator/overlay_*.c`, built into `local\emulator\bridge\` with the emulator's Zig toolchain;
  `scripts\emulator.py --no-overlay` leaves it out); `nbt_notice` (`scripts/emulator/notice_emu.c`) draws it with
  nbt_decoder's code. Every emulator start is a version's first, so the emulator marks it proven: no 20 s held
  splash and no notice. `set NBT_EMULATOR_NOTICE_LOOK=idrive` plays a version's first start with the notice
  (`picture`: drawn as over the phone's picture). nbt_decoder itself cannot go into the
  image: with it the image did not boot (emulator 2026-12-11, the kernel stopped at once).
- The web page (`nbt_remote`, docs/REMOTE.md) at port 8000 of this PC, on all its addresses (admin / admin): QEMU gets a network
  card with that port forwarded (`patches/emulator/0002`, `NBT_EMULATOR_NET`), the guest a PCI server and its driver
  from the QNX SDK (`pci-bios`, `devnp-e1000.so`), and a default route through QEMU (`route`, for other PCs). `nbt_remote` does not fit into the image (2.9 MB larger, the kernel
  stopped at its start), so it is fetched at boot from QEMU's TFTP server (`scripts/emulator/tftp_get.c`,
  `local\emulator\tftp\`). The picture: `nbt_remote` asks `libwal_nvidia.so` for a PNG of the screen; the
  emulator's never answers (its frames are drawn on the PC), so a stand-in (`scripts/emulator/wal_emu.c`) fetches the
  window's frame from the launcher on this PC (127.0.0.1:8879), and `scripts/emulator/prio_floor.c` (preloaded) keeps
  `nbt_remote`'s picture thread at 13: at its 8, below the busy iDrive, it never ran.
  `--headless` (on `build_all.py --emulator` or `scripts\emulator.py`) starts it without a window: the web page shows
  and drives it; `python scripts\emulator.py --stop` ends it (also one with a window).
  The page's Route Simulation plays to ChairPlay's iPhone with the CarPlay session: `scripts/emulator/route_emu.c` does
  nbt_carplay's part (the drive the page writes, as a GPX track to ChairPlay's `POST /api/track`, its speed factor as
  `pace:`, the status for the page's map).
  The cluster: `nbt_cluster` runs as boot.sh starts it (fetched over TFTP; no instrument cluster answers here, so a
  6WB unless the package says `cluster-6wa`), and the page's simulated cluster shows what it draws. Its guidance
  shapes come from the copy built into nbt_cluster (below), as the emulator has no navigation. Its guidance
  (`nav.state`) comes from `scripts/emulator/nav_emu.c`, which compiles nbt_carplay's own code: the iPhone's route
  guidance (Apple Maps, Google Maps: cp_iap2.c) from ChairPlay's `GET /api/guidance` (`patches/chairplay/0003`, the
  messages as the iPhone sent them), and Waze's turn card (cp_alt_card.h / cp_alt_pub.h, with "Show Waze arrows") from
  ChairPlay's AltScreen picture. The network part of the boot is a script in the image (`/boot/aa/emu-net.sh`): the
  boot command has a length limit.
- A real iPhone through ChairPlay (`modules/ChairPlay`, with `patches/chairplay`). With the CarPlay session (the
  default `--phone`), `build_all.py --emulator` builds it (`gradlew installDist`, JDK 17; the first build takes
  minutes and the network) and starts it with its settings folder `local\emulator\chairplay\` (put its `offline-mfi\`
  there once; the iPhone's pairing stays there), set as the car's screens: CarPlay 1280x480 at 30 fps and the
  AltScreen 1280x200 with the turn card (Waze's card for the cluster). A ChairPlay already running on its port is kept
  and gets those settings through its API. `--chairplay HOST[:PORT]` uses a ChairPlay on another PC instead (our
  patched build: `gradlew jpackageImage` in `modules/ChairPlay` makes `build\jpackage\ChairPlay\`, with its own Java;
  add `offline-mfi\`, and open port 7529 in that PC's firewall): nothing is built or started here, it gets the
  settings through its API. The pictures come uncompressed (about 0.9 MB each): over Wi-Fi expect fewer frames. While
  nbt_decoder would show the picture (a session, our page on screen, the Layout's window), the same overlay lays
  ChairPlay's CarPlay picture into that window (`GET /api/frame`), and nbt_knob's lines go to ChairPlay's buttons (`POST /api/control`), as nbt_carplay sends them to
  the iPhone. Without ChairPlay the page stays as before. The renderer's lines (`glhost: phone ...`, `glhost: ChairPlay ...`) are in the run's
  `relay\renderer-stderr.log`, the guest's (`NBT_PHONE`) in `serial_com1.log`.
  The viewer's buttons and keys hold as the car's controller does:
  the press when the mouse button or key goes down, the release when it comes up, so a long BACK can be held from the
  window. RADIO does nothing there (it is not on the controller). To drive it from a script, append
  `{"action": "press:back"}`, `"release:back"`, `"tilt_left"`, `"menu"`, ... lines to the run's
  `controller-actions.jsonl`. `"stop"` ends the run (the viewer's window stays: close it).
- In the emulator, HmiMain3D's threads run at priority 12 and keep the CPU busy: a program started at the default 10
  gets no CPU after a moment. nbt_knob, the session loop and the shells that wait to start them or to copy the logs
  are started with `on -p 13` (at 10 those shells woke only after about 94 s).
- The plugin goes in as the installer puts it (2026-12-06): the loader and the manifest in `Plugins/NbtAndroidAuto`,
  the real plugin, its XML and texts in `NbtAndroidAutoRT/slot-a`, the slot file `a`. `NBT_EMULATOR_SETUP` (shell
  commands, run right after that) sets up other cases. Emulator 2026-12-06: the loader loaded slot A; About showed the
  slots; "Reboot and use slot A" wrote the slot file; with slot B selected
  and marked, A started and About said so; with a stick file (`/fs/usb0` linked to a folder) `disable_aacp.txt` no
  plugin was loaded and iDrive ran on normally (its menus, Telephone):
```
set NBT_EMULATOR_SETUP=/boot/bin/cp -r /var/opt/hmi/data/rw/NbtAndroidAutoRT/slot-a /var/opt/hmi/data/rw/NbtAndroidAutoRT/slot-b; echo x > /var/opt/hmi/data/rw/NbtAndroidAutoRT/slot-b/unproven; echo b > /var/opt/hmi/data/rw/NbtAndroidAutoRT/slot;
```
- The head unit's own diagnostic server (`NbtDiagHuHighApp`, port 6801), which nbt_reset (System > Reboot) talks
  to, does not run in the emulator. `scripts/emulator/fake_diag.c` plays it: a reset that is answered but not done.
  nbt_reset goes into slot A. A request can be made to fail once, e.g.
  `set NBT_EMULATOR_SETUP=echo silent11 > /fs/ram3/fake-diag-fail;` (the keys: `fake_diag.c`). Its lines and
  nbt_reset's output are in `serial_com1.log`. The plugin starts nbt_reset through `/bin/sh` with iDrive's
  environment; in the emulator that has `LD_PRELOAD` with the emulator's libraries for HmiMain3D, which stop any other
  program ("ldd:FATAL: Could not resolve all symbols"), so the emulator's `/bin/sh` is `scripts/emulator/sh_wrapper.c`
  (static), which drops it (the car's HmiMain3D has none) and logs each command (`SH_WRAPPER`). Emulator 2026-12-07:
  Reboot's 11 01 was accepted.
- The session's stages on the main page (`/fs/ram3/nbt-aa-step`, written by native_service, nbt_carplay and
  oneplus_native) are played by the emulator too, as those programs write them (`EMULATED_STEPS` in
  `scripts/emulator.py`, one every 2 s from 36 s after the HMI start, then `ready`): the emulated phone's list by default,
  `set NBT_EMULATOR_STEPS=all` for wired CarPlay, wireless CarPlay and Android Auto one after the other (`none`: no
  stages, "Device connected" at once). Emulator 2026-12-07 with `all`: every stage on one or two lines in place of the
  status line, then "Device connected"; a line of 34 characters lost its start (iDrive shows the end of a label too
  long for it), so the plugin wraps at 30.

What `build_all.py` puts together and `scripts/build_qnx.py` compiles:

| Step | What |
|---|---|
| Mbed TLS 3.6.7 | release archive + `scripts/mbedtls_legacy_time.py` (old phone certificate dates) + QNX config (no AES-NI/ASM/PadLock), static libraries |
| NBT-AAD core `libnbt_aa_core.a` | upstream `milestone-7/src` + `scripts/aa_session_overlay.py` + `patches/*.patch` + our `aa_cryptor_mbedtls.cpp` (Mbed TLS instead of OpenSSL) |
| `oneplus_native` | `oneplus_aoa.c` (`-DNBT_AA_TLS_HANDSHAKE -DNBT_AA_CAPTURE`), `aa_video_capture.cpp`, `tls_usb_probe.cpp` + core + Mbed TLS, `-lsocket -lm -lusbdi` |
| `native_service`, `decode_runner` | C, `-O2` |
| `fifo_http`, `accessory_window` | C, no optimisation (as shipped) |
| `nbt_knob`, `nbt_hwvideo`, `nbt_cluster` | C++ `-O1`, with the MOST/DSI client from `knob/ref/` |
| `nbt_wifi` | `src/wifi/` (`-Wall -Wextra`) and the FreeBSD port `src/wifi/rtwn/rtwn_r21au.c` (`-Wall`) + Mbed TLS's crypto, `-lusbdi -lsocket` |
| `nbt_iapgate`, `nbt_btlink` | C, `-O2` |
| `nbt_keygen` | C, `-O2` + Mbed TLS's crypto, with its own copies of `bignum.c` and `bignum_core.c` (`scripts/mbedtls_fast_primes.py`); every other program has the unchanged ones |
| `libNbtAndroidAutoMain.so` | the iDrive plugin (in a slot): C++ shared library without exceptions/RTTI, linked against the two HMI libraries |
| `libNbtAndroidAuto.so` | the loader iDrive loads (`src/idrive/aa_loader.c`): C, `-nostdlib`, no library named; `build_qnx.py` stops if it names one or imports more than `LOADER_IMPORTS` from the libc iDrive runs on |

**Verified on 2026-11-11** against installer 2026.11.10.2: `native_service`, `decode_runner`, `fifo_http`,
`accessory_window`, `nbt_knob`, `nbt_cluster` and `libNbtAndroidAuto.so` are byte-identical, `oneplus_native` is
identical apart from the symbol table (file names). `nbt_hwvideo` differs on purpose: the source has one more
read-only diagnostic option (`--registry-all`, 2026-11-08) than the shipped program.

## Installer and release

1. `build_all.py` runs `python installer/make_payload.py <version> --built build/qnx-build-<time> --pem-dir local/pem`
   itself (with the three PEM files): it collects everything into `installer/payload/` and writes `manifest.json` with SHA-256 per file. The PEM files are
   the public NBT-AAD head-unit identity; take them from `rt/` of a release payload. (Without `--built` the script
   uses the original developer's private build folders.)
2. `installer/build_windows.ps1` builds the Windows installer, `installer/build_mac.sh` the macOS app (on a Mac).
   paramiko must stay below 4 (the NBT only offers `ssh-rsa`).
3. Test against the VM first: the installer has hidden options `--key <ssh key>` and `--root <test dir>` to install
   below a test folder instead of the system. Then test on a car.

Release assets: the Windows installer ZIP, the Python package ZIP (installer + payload), and SHA-256 sums.

The older test scripts `scripts/Test-QnxTls.py`, `Test-AndroidAutoCore.py` and `Test-AndroidAutoSession.py` still run
the offline TLS and protocol tests (simulated phone) in the VM.

## Testing the F15 / F11 colour windscreen HUD

6WA-full cars (an F15 and an F11 with the colour windscreen HUD, an F10 2012 in the cluster itself) draw from other MOST
areas than the 6WA-extended cluster (`docs/CLUSTER-GUIDANCE.md`). For a manual test, use `nbt_cluster --f15-hud --demo --seconds 20`
with the normal cluster process stopped. In the car the cluster is asked at the start and the layout
chosen by its answer; `touch /var/opt/hmi/data/rw/NbtAndroidAutoRT/cluster-f15-hud` forces it: boot.sh then starts nbt_cluster with `--f15-hud` from the next
reboot. 6WA / 6WB is still detected (or set with `cluster-6wa` / `cluster-6wb`); the layout is used on a 6WA only.

## Working on the car

`tools/nbt_ssh_session.py` keeps one SSH session open (you type the root password in your own terminal; it is never
stored) and `tools/nbt_request.py` sends single commands or scripts through it:

```sh
python tools/nbt_ssh_session.py
python tools/nbt_request.py "tr -d '\015' | sh -s list" --input-file scripts/car-dev-leftovers.sh
```

Pin the NBT host key in `local/nbt_known_hosts` first. The NBT shell lacks many tools (`head`, `printf`, `env`,
`which`); use `sed Nq`, `echo`, `ls -R`. Logs: `sloginfo`, `/fs/ram3/nbt-aa-boot.log`, the package `logs/` folder.

### Safety rules (learned the hard way)

- Everything our code can delete, move, stop or change on the car is listed in [CAR-SAFETY.md](CAR-SAFETY.md); keep it
  current. Never delete from a directory listing on the car: its `ls` lists `.` and `..` for root (2026-12-07).
- **Never stop or restart stock processes** such as `io-nme` or `HmiMain3D`. Stop only your own processes, with SIGTERM.
- **Do not revive the WAL sprite overlay** (`experiments/wal-overlay/`): unpaced sprite uploads deadlocked the
  `WalServer` and crashed the NVIDIA driver, which restarted the head unit. Paced ones too: the trip computer box as a
  sprite (one upload a second) ended in a Fifo Parse Error on WalServer's channel (2026-11-26). The box is now
  libnmsdk's subpicture (`docs/DECODER.md`).
- **No standalone EGL experiments** on the car; one crashed it. Never copy VM-only libraries to the car.
- Write files as `.tmp`, compare, then rename. Do not blindly repeat a command whose result is unknown.
- Test new things in RAM (`/fs/ram3/...`) first; it is gone after a restart.
- If the head unit hangs: hold the power button for about 30 s to restart the iDrive. Not every car reacts to it:
  [other ways](TROUBLESHOOTING.md#restarting-the-head-unit).

## Open topics

See [CONTRIBUTING.md](../CONTRIBUTING.md#where-help-is-needed).
