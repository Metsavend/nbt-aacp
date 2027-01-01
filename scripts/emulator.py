"""Deploy the iDrive plugin to the BMW NBT Emulator (github.com/DAviS0d/BMW-NBT-Emulator) and start it, to test the
menus and pages without a car. Started by build_all.py --emulator: the emulator is the submodule
modules/BMW-NBT-Emulator, checked out, its image fetched and our patches/emulator/ applied first (prepare_modules).

The emulator boots the original NBT firmware image in QEMU, with nothing on disk and no network, so nothing can be
installed into it the usual way. Instead this builds a copy of its native-profile image with the plugin inside:

  - the plugin's six files go into the image under /boot/aa/NbtAndroidAuto: the loader and the manifest
    (installer/payload/plugin/), the real plugin, its XML and its texts and images (installer/payload/slot/);
  - the startup script copies them as the installer does on the car, right before HmiMain3D starts (its RAM disk):
    the loader and the manifest to /var/opt/hmi/data/rw/Plugins/NbtAndroidAuto, the others to slot a
    (NbtAndroidAutoRT/slot-a, with the payload's version in its version file; the slot file says a), and creates
    /fs/ram3;
  - NBT_EMULATOR_SETUP (environment): shell commands run right after that, to test the slots (a second slot, a mark,
    the slot file) and the stick (/fs/usb0/disable_aacp.txt), e.g.
      /boot/bin/cp -r /var/opt/hmi/data/rw/NbtAndroidAutoRT/slot-a /var/opt/hmi/data/rw/NbtAndroidAutoRT/slot-b;
  - the plugin's log (/fs/ram3/nbt-aa-plugin.log) is a link to the serial port: each line is in the run's
    serial_com1.log as the plugin writes it (emulator 2026-12-07; the plugin opens the file for each line);
  - 45 s after the HMI start it copies /fs/ram3's listing, the slot info and the HMI's trace file into
    serial_com1.log (NBT_AA_PLUGIN_LOG_BEGIN / NBT_OTF_DUMP_BEGIN);
  - nbt_hmi_start (scripts/emulator/hmi_start.c) gives iDrive's start the CPU the emulator takes from it: a thread
    of HmiMain3D spins there (a data item it waits with is missing) and kept the start from running, so the plugin
    was created about 94 s after HmiMain3D started; with it about 10 s (emulator 2026-12-07);
  - fake_diag (scripts/emulator/fake_diag.c) plays the head unit's own diagnostic server (port 6801), which the
    emulator does not run, for nbt_reset (Advanced > Reboot), which goes into slot a. A step can be made to fail once:
    /fs/ram3/fake-diag-fail (in fake_diag.c), e.g. from NBT_EMULATOR_SETUP;
  - /bin/sh: the plugin starts nbt_reset through /bin/sh with iDrive's environment, as on the car; there it is
    sh_wrapper (scripts/emulator/sh_wrapper.c), which drops the emulator's LD_PRELOAD for HmiMain3D (the car's
    HmiMain3D has none) and runs the image's shell.

No service programs (no phone): the emulator plays the parts below in their place; if nbt_knob does not build, only
the plugin, and the page shows no phone session. The emulator's folder gets only our patches (patches/emulator/); its
own tools (tools/inspect_nbt_ifs.py, tools/repack_nbt_ifs.py) build the image copy into local/emulator/ of this
repository, and its viewer is started with that image in place of its native one.

The emulator plays the car's parts our programs talk to (user 2026-12-06: emulate what our programs expect):
  - nbt_knob runs there too (from the package's folder, as native_service starts it), with its MOST client on the
    emulator's MOST server;
  - the iDrive controller sends its keys on MOST as the car's does (scripts/emulator/ccs_controller.py), so iDrive
    and nbt_knob both get them; the viewer's actions also take "press:back" / "release:back" (a held key);
  - a CarPlay session: /fs/ram3/nbt-aa-state as native_service writes it when a phone is connected (EMULATED_PHONE),
    every 2 s as native_service does (the plugin takes the file only while it is fresh);
  - the session's stages: /fs/ram3/nbt-aa-step as native_service, nbt_carplay and oneplus_native write it while the
    session is set up (EMULATED_STEPS, one every STEP_PACE seconds from 36 s after the HMI start, then "ready"), so the
    page shows them before "Device connected"; NBT_EMULATOR_STEPS=carplay|wireless|android|all|none chooses the list
    (default: the emulated phone's);
  - iDrive's own trace (HmiMain3D's OTF output, filtered by the emulator's libnbt_otf_quiet.so) unfiltered
    (libnbt_otf_platform_debug.so, also in its image), copied into serial_com1.log again 260 s after the HMI start.
  - made-up devices for the Connections pages (devices_script: NbtAndroidAutoRT/usb/<id>, bt-list, the ticked ones'
    .on files), listed in serial_com1.log after NBT_EMULATOR_DEVICES; NBT_EMULATOR_DEVICES=none: none;
  - NBT_EMULATOR_FEED=<script>: scripted guidance for nbt_cluster (scripts/emulator/nav_feed.c: nav.state and the
    speed sign's files step by step, the cluster's drawing after each step in serial_com1.log), instead of nav_emu;
    NBT_EMULATOR_CLUSTER=6wb | 6wa-f15: nbt_cluster as on a 6WB, or a 6WA with the other layout (default: a 6WA).

The stability notice (user 2026-12-11; nbt_decoder.c "the stability notice"), unless --no-overlay: in the car
nbt_decoder draws it into its own video window, which the emulator does not have (it shows HmiMain3D's frames only).
So, as for the NBT project's main-menu badge (2026-12-06), a copy of its GL bridge gets an overlay
(scripts/emulator/overlay_*.c): a thread in its guest library (libnbtgl.so, in HmiMain3D) sends the picture in
/fs/ram3/nbt-overlay.bin to its Windows renderer, which lays it over iDrive's frame. The bridge is built from the
emulator's sources with its Zig toolchain into local/emulator/bridge/ (the renderer needs ANGLE's import libraries,
made here from its DLLs, and the Khronos EGL / GLES2 headers, fetched once into local/emulator/angle/). The picture
comes from nbt_notice (scripts/emulator/notice_emu.c: nbt_decoder's drawing, src/android_auto/decoder/nbt_notice.h;
nbt_decoder itself, FFmpeg included, made the image too large to boot, emulator 2026-12-11): the box as the car shows
it alone over iDrive (NBT_EMULATOR_NOTICE_LOOK=picture: as over the phone's picture), its lines (NBT_NOTICE) and the
overlay thread's (NBT_OVERLAY) in serial_com1.log. Every emulator start is a version's first one (its RAM disk is new):
so the slot is marked proven (no 20 s held splash, no notice) unless NBT_EMULATOR_NOTICE_LOOK=idrive|picture asks for
the notice.
Emulator 2026-12-06: nbt_knob's start at boot brings the page up about 1 s after the session appears: MENU first to
get to the main menu.

Standalone, with the plugin files already in installer/payload (plugin/ and slot/):
  python scripts/emulator.py <emulator folder> [--phone carplay|android|none] [--no-overlay]
(--phone: the session it plays, CarPlay by default; none = native_service running without a phone)
"""
import importlib.util
import json
import os
import shutil
import struct
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

NATIVE_IFS = "work/bridge-v2/ifs/walthread_keyboard_dma_v2_native.ifs"
RUNNER = "work/graphics-port/hmi-runner"
# the plugin's files in the payload (installer/payload/<folder>/<name>), as the installer places them: the loader and
# the manifest in Plugins/NbtAndroidAuto, the rest in a slot (user 2026-12-06)
PLUGIN_FILES = ("libNbtAndroidAuto.so", "NbtAndroidAuto.manifest")
SLOT_FILES = ("libNbtAndroidAutoMain.so", "NbtAndroidAuto.xml", "NbtAndroidAuto_ALL_Texts.zip",
              "NbtAndroidAuto_ALL_Images.zip")
FILES = tuple(("slot", name) for name in SLOT_FILES) + tuple(("plugin", name) for name in PLUGIN_FILES)
IMAGE_DIR = "/boot/aa/NbtAndroidAuto"
PLUGIN_DIR = "/var/opt/hmi/data/rw/Plugins/NbtAndroidAuto"
RT_DIR = "/var/opt/hmi/data/rw/NbtAndroidAutoRT"
ANCHOR = b"echo HMI_ORIGINAL_RUN_TEST;"   # in the startup-script record that starts HmiMain3D
ROOT = Path(__file__).resolve().parent.parent
BRIDGE = "work/bridge-v2"
ZIG = "work/graphics-port/toolchain/zig-x86_64-windows-0.15.2/zig.exe"
ANGLE_BIN = "work/graphics-port/host/angle/angle-x64/bin"
GUEST_LIB = "boot/lib/libnbtgl.so"        # the native image's guest GL library (preloaded into HmiMain3D)
KHRONOS = {"EGL/egl.h": "EGL-Registry/main/api/EGL/egl.h",
           "EGL/eglplatform.h": "EGL-Registry/main/api/EGL/eglplatform.h",
           "KHR/khrplatform.h": "EGL-Registry/main/api/KHR/khrplatform.h",
           "GLES2/gl2.h": "OpenGL-Registry/main/api/GLES2/gl2.h",
           "GLES2/gl2platform.h": "OpenGL-Registry/main/api/GLES2/gl2platform.h"}
OVERLAY_FILE = "/fs/ram3/nbt-overlay.bin"  # scripts/emulator/overlay_guest.c
# the stability notice's font (nbt_notice.h; in the car a file in the slot, next to nbt_decoder), for nbt_notice
NOTICE_FONT = ("src/android_auto/decoder/nbt_notice.font", "/boot/aa/nbt_notice.font")
# the emulator's own guest programs and ours it runs (QNX toolchain, scripts/build_qnx.py's flags): name -> source,
# path in the image. nbt_reset (src/idrive/reboot) is copied into slot a as the installer puts it.
GUEST = {"nbt_hmi_start": ("scripts/emulator/hmi_start.c", "/boot/aa/nbt_hmi_start", []),
         "fake_diag": ("scripts/emulator/fake_diag.c", "/boot/aa/fake_diag", ["-lsocket"]),
         "nbt_reset": ("src/idrive/reboot/nbt_reset.c", "/boot/aa/nbt_reset", ["-lsocket"]),
         "sh_wrapper": ("scripts/emulator/sh_wrapper.c", "/boot/aa/sh_wrapper", ["-static"]),
         "tftp_get": ("scripts/emulator/tftp_get.c", "/boot/aa/tftp_get", ["-lsocket"]),
         "libwal_emu.so": ("scripts/emulator/wal_emu.c", "/boot/aa/libwal_emu.so",
                           ["-shared", "-lsocket", "-DFRAME_PORT=8879"]),
         "libprio_floor.so": ("scripts/emulator/prio_floor.c", "/boot/aa/libprio_floor.so", ["-shared"]),
         "route_emu": ("scripts/emulator/route_emu.c", "/boot/aa/route_emu", ["-lsocket", "-lm"]),
         "nav_emu": ("scripts/emulator/nav_emu.c", "/boot/aa/nav_emu", ["-I" + str(ROOT / "src/carplay"),
                     "-I" + str(ROOT / "src/android_auto/decoder"), "-lsocket", "-lm"]),
         "nav_feed": ("scripts/emulator/nav_feed.c", "/boot/aa/nav_feed", []),
         "nbt_notice": ("scripts/emulator/notice_emu.c", "/boot/aa/nbt_notice",
                        ["-I" + str(ROOT / "src/android_auto/decoder")])}
KNOB = "/boot/aa/nbt_knob"
# the web page (nbt_remote, docs/REMOTE.md) at http://<this PC>:WEB_PORT/ on all its addresses: QEMU gets a network card
# (NBT_EMULATOR_NET, patches/emulator/0002) with that port forwarded to the guest, the guest its driver from the QNX
# SDK; nbt_remote comes over that network at boot (tftp_get from QEMU's TFTP server, the folder TFTP_DIR), as the
# image cannot hold it (2.9 MB larger it stopped at the kernel's start, "Shutdown[-32,0]", emulator 2026-12-21; the
# emulator's repack only appends, and more guest memory did not boot at all), and starts from a RAM folder as
# web-server.sh does (it unpacks its own page files there)
WEB_PORT = 8000
NIC_DRIVER = ("target/qnx6/x86/lib/dll/devnp-e1000.so", "/boot/aa/devnp-e1000.so")
# and a PCI server for it: the image's pci-poulsbo (the head unit's chipset) is not running on QEMU's ("devnp-e1000:
# Could not attach to PCI server", emulator 2026-12-21)
PCI_SERVER = ("target/qnx6/x86/sbin/pci-bios", "/boot/aa/pci-bios")
# and its default route through QEMU (10.0.2.2): a connection from another PC comes with that PC's address, and without
# the route the guest never answered it (only this PC's own, which QEMU sends from 10.0.2.2; emulator 2026-12-21)
ROUTE = ("target/qnx6/x86/sbin/route", "/boot/aa/route")
TFTP_DIR = "tftp"                         # in the emulator's build folder (local/emulator)
SSH_PROGRAMS = ("dropbear", "sftp-server")
PTY_DRIVER = "target/qnx6/x86/sbin/devc-pty"
WEB = False                               # set by deploy when the driver, tftp_get and nbt_remote are there
# the web page's picture: nbt_remote asks libwal_nvidia.so for a PNG of the screen; the emulator's never answers (its
# frames are drawn on the PC), so ours (scripts/emulator/wal_emu.c) fetches the window's frame from the launcher (VIEWER)
# on this PC's FRAME_PORT (only 127.0.0.1: QEMU's 10.0.2.2 for the guest)
FRAME_PORT = 8879                         # (8878 is the viewer's own one-instance guard)
EMULATED_PHONE = "carplay"                # the session nbt-aa-state says runs: carplay, android or none
# the session's stages as the programs write them (src/android_auto/nbt_native_service.c, src/carplay/*.c,
# src/android_auto/aa_video_capture.cpp, patches/nbt-aad-session-steps.patch), in their order; "ready" last
EMULATED_STEPS = {
    "carplay": ["iPhone found: starting the picture decoder", "CarPlay: starting",
                "CarPlay: waiting for the iPhone on USB", "CarPlay: switching the iPhone to CarPlay mode",
                "CarPlay: connecting to the iPhone", "Tap Trust on the iPhone", "CarPlay: connecting to the iPhone",
                "CarPlay: the iPhone is checking the car", "CarPlay: waiting for the iPhone to connect",
                "CarPlay: securing the connection", "CarPlay: waiting for the picture", "ready"],
    "wireless": ["Wireless: starting the picture decoder", "Wireless: starting CarPlay",
                 "CarPlay: checking the authentication chip", "Wireless: connecting to the bridge board",
                 "Wireless: waiting for the bridge board", 'Wireless: bridge board ready (Wi-Fi "NBT-CarPlay-4F2A")',
                 "Wireless: waiting for the iPhone over Bluetooth", "Wireless: iPhone on Bluetooth",
                 "CarPlay: iAP2 link", "CarPlay: identification and authentication",
                 "Wireless: iPhone joining the Wi-Fi", "CarPlay: iPhone connected", "CarPlay: AirPlay pairing",
                 "CarPlay: setting up the screen", "CarPlay: waiting for the picture", "ready"],
    "android": ["Android phone found: switching to Android Auto", "Android Auto: starting the picture decoder",
                "Android Auto: connecting", "Android Auto: version exchange", "Android Auto: TLS handshake",
                "Android Auto: service discovery", "Android Auto: opening the channels",
                "Android Auto: waiting for the picture", "ready"]}
STEP_PACE = 2                             # seconds per stage
STEPS_FILE = "/boot/aa/emulated-steps.txt"


def emulated_steps():
    """The stages the emulator plays (NBT_EMULATOR_STEPS, default the emulated phone's), [] for none."""
    which = os.environ.get("NBT_EMULATOR_STEPS", "").strip() or ("none" if EMULATED_PHONE == "none" else
                                                                 EMULATED_PHONE)
    if which == "all":
        return EMULATED_STEPS["carplay"] + EMULATED_STEPS["wireless"] + EMULATED_STEPS["android"]
    return EMULATED_STEPS.get(which, [])
HMI_TRACE = (b"/boot/lib/libnbt_otf_quiet.so", b"/boot/lib/libnbt_otf_platform_debug.so")   # preload swapped
# deploy(hook=...): libnbt_aa_guard.so (src/srm) first in HmiMain3D's preload list, libnbt_aa_hook.so where the guard
# loads it from. The car's srm does the preload with its EnvSpec; the emulator runs no srm, so this tests the guard, the
# hook and the plugin's start through them, not srm or the update.
HMI_PRELOAD = b"LD_PRELOAD=/boot/lib/libnbt_offline_syset.so:"
GUARD_LIB = "boot/aa/libnbt_aa_guard.so"
HOOK_LIB = "boot/aa/libnbt_aa_hook.so"
HOOK_DIR = RT_DIR + "/slot-a"   # aa_guard.c loads libnbt_aa_hook.so from the chosen slot folder
HOOK = False
DSI_LIB = "/boot/lib/libsys_dsi_colibry.so.3"   # the emulator's DSI library (the car's is in /opt/sys/lib)
# the C++ runtime nbt_knob's MOST client needs: the car has it, the emulator's image only libcpp-ne.so.4 (emulator
# 2026-12-06: "ldd:FATAL: Could not load library libcpp.so.4"), so the QNX 6.5 SDK's copy goes in
CPP_RUNTIME = ("boot/lib/libcpp.so.4", "target/qnx6/x86/lib/libcpp.so.4")


# the development modules (git submodules, .gitmodules) and our patches for each, applied in place in file-name order
# (patches/<name>/0001-…, 0002-…); ignore = dirty keeps the patched modules from showing as changed here
MODULES = (("modules/BMW-NBT-Emulator", "patches/emulator"), ("modules/ChairPlay", "patches/chairplay"))
EMULATOR = ROOT / MODULES[0][0]


def git(*args, check=True, quiet=False):
    return subprocess.run(["git"] + list(args), check=check, cwd=str(ROOT),
                          stdout=subprocess.DEVNULL if quiet else None, stderr=subprocess.DEVNULL if quiet else None)


def patched_files(patches):
    """The paths the patches touch (their "diff --git a/<path>" lines)."""
    paths = set()
    for patch in patches:
        for line in patch.read_text(encoding="utf-8").splitlines():
            if line.startswith("diff --git a/"):
                paths.add(line.split()[2][2:])
    return paths


def applied_count(folder, patches):
    """How many of the patches (in order) the module has: the most, from the last down, that reverse one after the
    other. Tried on a copy of the files they touch, in a scratch repository with the module's line-ending setting
    (git apply reads the files as the module's checkout does): a later patch may change a file an earlier one made
    (chairplay 0003 on 0002's GrabRoutes.kt), so one patch alone does not say whether it is applied."""
    import tempfile
    autocrlf = subprocess.run(["git", "-C", str(folder), "config", "core.autocrlf"], capture_output=True,
                              text=True).stdout.strip() or "false"
    files = patched_files(patches)
    for count in range(len(patches), 0, -1):
        with tempfile.TemporaryDirectory() as scratch:
            subprocess.run(["git", "init", "-q", scratch], check=True)
            subprocess.run(["git", "-C", scratch, "config", "core.autocrlf", autocrlf], check=True)
            for path in files:
                if (folder / path).is_file():
                    (Path(scratch) / path).parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(folder / path, Path(scratch) / path)
            if all(subprocess.run(["git", "-C", scratch, "apply", "--reverse", "--whitespace=nowarn", str(p)],
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode == 0
                   for p in reversed(patches[:count])):
                return count
    return 0


def prepare_modules():
    """The submodules checked out (git submodule update --init the first time), the emulator's image through Git LFS,
    and our patches applied in order, from the first the module does not have yet (applied_count)."""
    for path, patches in MODULES:
        folder = ROOT / path
        if not (folder / ".git").exists():
            print("module %s: checking out" % path)
            git("submodule", "update", "--init", "--recursive", path)
        todo = sorted((ROOT / patches).glob("*.patch"))
        for patch in todo[applied_count(folder, todo):]:
            if git("-C", str(folder), "apply", "--check", str(patch), check=False, quiet=True).returncode != 0:
                raise SystemExit("module %s: %s neither applies nor is applied (the module changed?)" % (path, patch.name))
            git("-C", str(folder), "apply", "--whitespace=nowarn", str(patch))
            print("module %s: %s applied" % (path, patch.name))
    image = EMULATOR / NATIVE_IFS
    if image.is_file() and image.stat().st_size < 1024 * 1024:   # a Git LFS pointer, not the image
        print("module %s: fetching its image (Git LFS)" % MODULES[0][0])
        if git("-C", str(EMULATOR), "lfs", "pull", check=False).returncode != 0:
            raise SystemExit("emulator: %s is a Git LFS pointer and git lfs pull failed (Git LFS installed?)" % image)


CHAIRPLAY = ROOT / MODULES[1][0]
CHAIRPLAY_AT = "127.0.0.1:7529"            # its ui.port's default; another PC's with --chairplay (NBT_CHAIRPLAY)
# ChairPlay as the car's screens: CarPlay 1280x480 at 30 fps (nbt_carplay's main screen) and the AltScreen as
# cp_alt.c declares it (1280x240, the turn card: Waze's card for the cluster); and its position to the iPhone over
# CarPlay, for the web page's Route Simulation (route_emu.c): off, ChairPlay played the drive but the iPhone got nothing
# ("carplay-reconnect-needed", emulator 2026-12-21); the iPhone learns of it when it connects
# The AltScreen as the car declares it (cp_alt.c), so the iPhone draws Waze's card as in the car: the turn card with the
# ETA on top (the same initialURL), the whole 1280x240 as its view area (ChairPlay's default: the middle three eighths,
# a boxed card the reader's templates did not know, emulator 2026-12-21), and the appearance left to the iPhone, as the
# car's automatic one without a headlights value (ChairPlay's default follows Windows' theme)
CHAIRPLAY_SETTINGS = {"display.width": "1280", "display.height": "480", "display.fps": "30",
                      "altscreen.enabled": "true", "altscreen.width": "1280", "altscreen.height": "240",
                      "altscreen.content": "card", "altscreen.cards": "top", "altscreen.card.area": "full",
                      "display.theme": "phone"}
CHAIRPLAY_GPS = {"gps.enabled": "true", "gps.method": "carplay"}   # in its file; a running one: POST gps-enabled


def chairplay_api(route, body=None):
    """ChairPlay's answer to GET (body None) or POST /api/<route>, None when nothing answers on its port."""
    data = None if body is None else json.dumps(body).encode()
    request = urllib.request.Request("http://%s/api/%s" % (CHAIRPLAY_AT, route), data=data,
                                     headers={"Content-Type": "application/json"} if data else {})
    try:
        with urllib.request.urlopen(request, timeout=3) as answer:
            return json.loads(answer.read() or b"{}")
    except (OSError, ValueError):
        return None


def chairplay(folder, at=None):
    """ChairPlay for the emulator's CarPlay session (overlay_host.c): built from modules/ChairPlay (gradlew installDist;
    JDK 17), its settings folder folder/ with CHAIRPLAY_SETTINGS, started unless one already answers on its port (that
    one gets CHAIRPLAY_SETTINGS through its API). Its own setup (MFi files in offline-mfi/, the iPhone's pairing) is
    kept in folder/ from start to start. at: "host[:port]" of a ChairPlay on another PC (our patched build, its port
    open there): nothing is built or started here, it gets CHAIRPLAY_SETTINGS through its API, and the renderer asks
    it (NBT_CHAIRPLAY)."""
    global CHAIRPLAY_AT
    if at:
        CHAIRPLAY_AT = at if ":" in at else at + ":7529"
        os.environ["NBT_CHAIRPLAY"] = CHAIRPLAY_AT   # the viewer, and so the renderer, inherit it
    if chairplay_api("state") is not None:
        answer = chairplay_api("settings", {"changes": CHAIRPLAY_SETTINGS})
        gps = chairplay_api("gps-enabled", {"enabled": True})
        print("chairplay: running at %s, its settings set (%s), its GPS to the iPhone on (%s); a changed screen size and "
              "the GPS apply from the next connection" % (CHAIRPLAY_AT, "done" if answer is not None else "refused",
                                                          "done" if gps is not None else "refused"))
        return
    if at:
        print("chairplay: nothing answers at %s (started there? port open in its firewall?): the emulator asks it "
              "every 2 s; its settings are not set" % CHAIRPLAY_AT)
        return
    env = dict(os.environ)
    jdk = Path(os.environ.get("ProgramFiles", r"C:\Program Files")) / "Java" / "jdk-17"
    if not env.get("JAVA_HOME") and jdk.is_dir():
        env["JAVA_HOME"] = str(jdk)
    started = time.monotonic()
    print("chairplay: building (gradlew installDist; the first build takes minutes and the network)")
    result = subprocess.run([str(CHAIRPLAY / "gradlew.bat"), "installDist", "--console=plain", "-q"], cwd=str(CHAIRPLAY),
                            env=env)
    if result.returncode != 0:
        print("chairplay: the build failed: the emulator starts without it")
        return
    print("chairplay: built (%d s)" % (time.monotonic() - started))
    folder.mkdir(parents=True, exist_ok=True)
    settings = folder / "settings.properties"
    lines = settings.read_text(encoding="utf-8").splitlines() if settings.is_file() else []
    wanted = dict(CHAIRPLAY_SETTINGS, **CHAIRPLAY_GPS)
    lines = [l for l in lines if l.split("=", 1)[0].strip() not in wanted]
    settings.write_text("\n".join(lines + ["%s=%s" % kv for kv in wanted.items()]) + "\n", encoding="utf-8")
    launcher = CHAIRPLAY / "build/install/chairplay/bin/chairplay.bat"
    subprocess.Popen(["cmd", "/c", str(launcher), "run"], cwd=str(folder), env=env, stdin=subprocess.DEVNULL,
                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                     creationflags=subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0)
    print("chairplay: started, its settings and setup in %s%s" % (
        folder, "" if (folder / "offline-mfi").is_dir() else " (no offline-mfi/ there yet: its start screen asks)"))


def check(emulator):
    """The emulator folder as needed here (cloned with Git LFS: the image is a 134-byte pointer otherwise)."""
    image = emulator / NATIVE_IFS
    for path in (image, emulator / "tools/repack_nbt_ifs.py", emulator / RUNNER / "viewer.py"):
        if not path.is_file():
            raise SystemExit("emulator: %s not found (is %s the BMW-NBT-Emulator folder?)" % (path, emulator))
    if image.stat().st_size < 1024 * 1024:
        raise SystemExit("emulator: %s is only a Git LFS pointer: git lfs pull in %s" % (image, emulator))


NET_SCRIPT = "/boot/aa/emu-net.sh"
# guest programs fetched over the network rather than put into the image (near its size limit, see WEB)
NET_PROGRAMS = ("route_emu", "nav_emu", "nav_feed")
# scripted guidance instead of a phone's (scripts/emulator/nav_feed.c): NBT_EMULATOR_FEED = its script file on this PC,
# NBT_EMULATOR_FEED_TICK = ms a tick (default 250); nbt_cluster's drawing after every step goes to the serial log
# ("[feed] scene ..."), with any emulated phone, and no nav_emu then
FEED = os.environ.get("NBT_EMULATOR_FEED", "").strip()
FEED_FILE = "nav-feed.txt"                # in TFTP_DIR
# made-up devices for the Connections pages (wave 1 contract: NbtAndroidAutoRT/usb/<id>, usb/<id>.on, bt-list,
# bt/<addr>.on, and nbt_knob's list in RAM), created at every boot: a ticked and an unticked one of each kind, a long
# serial, a device without name or serial, a phone that is only a telephone. NBT_EMULATOR_DEVICES=none: no devices
DEVICES_SCRIPT = "/boot/aa/emu-devices.sh"
FAKE_USB = (("0123456789ab", "Phone A", "iphone", True), ("0123456789cd", "Phone B", "android", False),
            ("00008030-0123456789ABCDEF", "Phone C", "iphone", False), ("v0781p5567", "", "", False))
FAKE_BT = (("0123456789ab", "0007", "Phone A", True), ("0123456789cd", "0003", "手机 B", False),
           ("0123456789ef", "0001", "Phone D", False))


def devices_script():
    """The shell lines that create the made-up devices ("" with NBT_EMULATOR_DEVICES=none)."""
    if os.environ.get("NBT_EMULATOR_DEVICES", "").strip().lower() == "none":
        return ""
    rt = RT_DIR
    lines = ["# scripts/emulator.py devices_script: made-up devices for the Connections pages",
             "/boot/bin/mkdir -p %s/usb %s/bt" % (rt, rt)]
    for ident, name, kind, on in FAKE_USB:
        lines.append("{ echo '%s'; echo '%s'; } > %s/usb/%s" % (name, kind, rt, ident))
        if on:
            lines.append("echo > %s/usb/%s.on" % (rt, ident))
    lines.append("{ %s } > %s/bt-list" % (" ".join("echo '%s\t%s\t%s';" % (a, f, n) for a, f, n, _ in FAKE_BT), rt))
    lines.append("/boot/bin/cp %s/bt-list /fs/ram3/nbt-aa-bt-list" % rt)
    lines += ["echo > %s/bt/%s.on" % (rt, a) for a, _, _, on in FAKE_BT if on]
    lines.append("echo NBT_EMULATOR_DEVICES; /boot/bin/ls %s/usb %s/bt; /boot/bin/cat %s/bt-list" % (rt, rt, rt))
    return "\n".join(lines).replace("\\t", "\t") + "\n"


CLUSTER_KIND = os.environ.get("NBT_EMULATOR_CLUSTER", "").strip().lower()   # "" (6wa), 6wb, 6wa-f15


def net_script(guest=()):
    """The guest's network (QEMU's user network: the guest 10.0.2.15, this PC 10.0.2.2; io-pkt already runs, lo0 only),
    and what uses it: nbt_cluster and nbt_remote, fetched from QEMU's TFTP server (TFTP_DIR; the image has no room), and
    with the CarPlay session ChairPlay's helpers: route_emu (the page's Route Simulation) and nav_emu (the cluster's
    guidance). nbt_cluster as boot.sh starts it: 6WA or 6WB from the package's files (no cluster answers here: 6WB)."""
    rt = RT_DIR
    lines = ["# scripts/emulator.py net_script: the emulator's network and what uses it",
             PCI_SERVER[1], "/boot/bin/mount -T io-pkt " + NIC_DRIVER[1], "/boot/bin/sleep 1",
             "/boot/bin/ifconfig wm0 10.0.2.15/24 up", ROUTE[1] + " add default 10.0.2.2", "/boot/bin/sleep 20",
             "/boot/bin/ln -sP %s /opt/sys/lib/libwal_nvidia.so" % GUEST["libwal_emu.so"][1],
             "/boot/bin/mkdir -p /fs/ram3/nbt-web-server /fs/ram3/nbt-cluster-run",
             "if test -e %s/cluster-off; then echo 'cluster guidance off (cluster-off)'; else" % rt,
             "  cd /fs/ram3/nbt-cluster-run",
             # boot.sh's choice; with neither file the owner's car's 6WA (no cluster answers here to ask; 6WB with
             # NBT_EMULATOR_CLUSTER=6wb). A 6WA asks the cluster for its layout (C04 on area 0x15) and, as nothing
             # answers here, draws the plain one 6 s later; NBT_EMULATOR_CLUSTER=6wa-f15: the other layout (--f15-hud,
             # as the hidden file cluster-f15-hud)
             "  CA=--%s; test -e %s/cluster-6wa && CA=--6wa; test -e %s/cluster-6wb && CA=--6wb"
             % ("6wb" if CLUSTER_KIND == "6wb" else "6wa", rt, rt),
             "  F15=%s; test -e %s/cluster-f15-hud && F15=--f15-hud" % ("--f15-hud" if CLUSTER_KIND == "6wa-f15" else "", rt),
             "  %s 10.0.2.2 nbt_cluster nbt_cluster && NBT_DSI_LIB=%s LD_PRELOAD=%s ./nbt_cluster $CA $F15 "
             "> /dev/ser1 2>&1 &" % (GUEST["tftp_get"][1], DSI_LIB, GUEST["libprio_floor.so"][1]),
             "fi",
             "cd /fs/ram3/nbt-web-server",
             # dropbear and sftp-server next to nbt_remote, as web-server.sh puts them ("Enable SSH and SFTP on port 8000")
             "".join("%s 10.0.2.2 %s %s; " % (GUEST["tftp_get"][1], name, name) for name in SSH_PROGRAMS),
             # Dropbear wants the car's /dev/urandom, which this image has not: a file of this PC's random bytes
             "test -e /dev/urandom || { %s 10.0.2.2 urandom urandom; /boot/bin/ln -sP /fs/ram3/nbt-web-server/urandom "
             "/dev/urandom; }" % GUEST["tftp_get"][1],
             # and the car's root in /etc/passwd (sftp-server asks who it is) and its pseudo-terminals (devc-pty, the
             # SDK's: a shell over SSH, the web page's terminal)
             "test -e /etc/passwd || { echo 'root::0:0::/:/bin/sh' > passwd; /boot/bin/ln -sP "
             "/fs/ram3/nbt-web-server/passwd /etc/passwd; }",
             "test -e /dev/ptyp0 || { %s 10.0.2.2 devc-pty devc-pty && ./devc-pty; }" % GUEST["tftp_get"][1],
             "%s 10.0.2.2 nbt_remote nbt_remote && NBT_DSI_LIB=%s LD_PRELOAD=%s ./nbt_remote > /dev/ser1 2>&1 &"
             % (GUEST["tftp_get"][1], DSI_LIB, GUEST["libprio_floor.so"][1])]
    if FEED and "nav_feed" in guest:
        lines += ["/boot/bin/mkdir -p /fs/ram3/nbt-emu; cd /fs/ram3/nbt-emu",
                  "%s 10.0.2.2 %s %s && %s 10.0.2.2 nav_feed nav_feed && /boot/bin/sleep 15 && ./nav_feed %s %d "
                  "> /dev/ser1 2>&1 &" % (GUEST["tftp_get"][1], FEED_FILE, FEED_FILE, GUEST["tftp_get"][1], FEED_FILE,
                                          int(os.environ.get("NBT_EMULATOR_FEED_TICK", "250") or 250))]
    elif EMULATED_PHONE == "carplay":
        host, port = CHAIRPLAY_AT.rsplit(":", 1)
        host = "10.0.2.2" if host in ("127.0.0.1", "localhost") else host
        lines.append("/boot/bin/mkdir -p /fs/ram3/nbt-emu; cd /fs/ram3/nbt-emu")
        for name in NET_PROGRAMS:
            if name in guest:
                lines.append("%s 10.0.2.2 %s %s && ./%s %s %s %s > /dev/ser1 2>&1 &"
                             % (GUEST["tftp_get"][1], name, name, name, host, port, CHAIRPLAY_AT))
    return "\n".join(lines) + "\n"


def install_commands(services=False, guest=(), version="emulator build", overlay=False):
    slot = RT_DIR + "/slot-a"
    extra = ""
    if services:
        # the phone session, as native_service writes it, and nbt_knob from the package's folder on the emulator's DSI
        # library, its output into the serial log. At priority 13, as the emulator starts mtp2most: HmiMain3D runs at
        # 12 (-p1=12) and keeps the CPU busy, so at the default 10 a program got no CPU after its first 0.2 s
        # (emulator 2026-12-06)
        # native_service rewrites it every 2 s while it runs; the plugin takes an older one (8 s) as "service down"
        # and then ignores show requests ("Android Auto not running", emulator 2026-12-06): rewritten as often here,
        # at priority 13 too (at 10 the loop stopped once HmiMain3D was busy, emulator 2026-12-06). The shells that
        # wait to start them too: at 10 they woke only after about 94 s (emulator 2026-12-07)
        state = ("/boot/bin/on -p 13 /boot/bin/sh -c 'while :; do { %s} > /fs/ram3/nbt-aa-state.tmp; "
                 "/boot/bin/mv -f /fs/ram3/nbt-aa-state.tmp /fs/ram3/nbt-aa-state; /boot/bin/sleep 2; done' & " %
                 "".join("echo %s; " % line for line in
                         (("state=running", "phone=1", "session=1") if EMULATED_PHONE != "none" else
                          ("state=waiting_for_phone", "phone=0", "session=0")) + ("reboot=0", "kind=%s" % EMULATED_PHONE)))
        extra = ("/boot/bin/rm -f /fs/ram3/nbt-aa-state; %s"
                 "/boot/bin/on -p 13 /boot/bin/sh -c '/boot/bin/sleep 30; cd %s; "
                 "NBT_DSI_LIB=%s NBT_PTT_ASSISTANT=1 %s' & "
                 "/boot/bin/on -p 13 /boot/bin/sh -c '/boot/bin/sleep 260; echo NBT_OTF_DUMP3_BEGIN; "
                 "/boot/bin/cat /dev/shmem/nbt_otf_agent.bin; echo; echo NBT_OTF_DUMP3_END' & "
                 % (state, RT_DIR, DSI_LIB, KNOB))
        if emulated_steps():
            # the stages, one every STEP_PACE s (a "ready" in the middle of "all" holds 4 times as long)
            extra += ("/boot/bin/on -p 13 /boot/bin/sh -c '/boot/bin/sleep 36; while read s; do echo \"$s\" > "
                      "/fs/ram3/nbt-aa-step.tmp; /boot/bin/mv -f /fs/ram3/nbt-aa-step.tmp /fs/ram3/nbt-aa-step; "
                      "echo NBT_STEP $s; if [ \"$s\" = ready ]; then /boot/bin/sleep %d; else /boot/bin/sleep %d; fi; "
                      "done < %s' & " % (4 * STEP_PACE, STEP_PACE, STEPS_FILE))
    if WEB and EMULATED_PHONE == "carplay":
        # the settings start fresh at every boot (the RAM disk is new): "Show Waze arrows" and "Phone map speed limit"
        # on, the cluster's guidance from Waze being what the emulator is for (owner 2026-12-21); off in the menu
        extra = "echo > %s/decoder.screennav; echo > %s/decoder.speedlimit; %s" % (RT_DIR, RT_DIR, extra)
    look = os.environ.get("NBT_EMULATOR_NOTICE_LOOK", "").strip()
    if look not in ("idrive", "picture"):
        # a proven version (user 2026-12-21): the plugin neither holds the splash 20 s nor checks for 2 minutes
        extra = "echo x > %s/proven; %s" % (slot, extra)
    elif overlay and "nbt_notice" in guest:
        # the stability notice for the overlay, at 13 as the programs above, its lines into the serial log
        extra += ("/boot/bin/on -p 13 /boot/bin/sh -c '%s --look %s --to %s --font %s > /dev/ser1 2>&1' & "
                  % (GUEST["nbt_notice"][1], look, OVERLAY_FILE, NOTICE_FONT[1]))
    if WEB:
        # the network and what uses it, from a script in the image (net_script): the boot command has a length limit
        # (a longer one: "Unable to start /boot/bin/sh (22)", emulator 2026-12-21)
        extra += "/boot/bin/on -p 13 /boot/bin/sh %s > /dev/ser1 2>&1 & " % NET_SCRIPT
    if devices_script():
        extra = "/boot/bin/sh %s; %s" % (DEVICES_SCRIPT, extra)
    if "fake_diag" in guest:
        # the head unit's diagnostic server for nbt_reset; at 13, as the programs above
        extra = "/boot/bin/on -p 13 %s & %s" % (GUEST["fake_diag"][1], extra)
    if "nbt_reset" in guest:
        extra = "/boot/bin/cp %s %s/; %s" % (GUEST["nbt_reset"][1], slot, extra)
    if "nbt_hmi_start" in guest:
        # above HmiMain3D's threads, so that it sees the thread in time; it sleeps between its looks
        extra = "/boot/bin/on -p 30 %s & %s" % (GUEST["nbt_hmi_start"][1], extra)
    # the car's /bin/sh, through which the plugin starts nbt_reset
    extra = "/boot/bin/ln -sP %s /bin/sh; %s" % (GUEST["sh_wrapper"][1] if "sh_wrapper" in guest else "/boot/bin/sh", extra)
    return ("echo NBT_AA_PLUGIN_INSTALL; /boot/bin/mkdir -p %s %s /fs/sda1/ram3; "
            # the plugin's log straight to the serial log, line by line
            "/boot/bin/ln -sP /fs/sda1/ram3 /fs/ram3; /boot/bin/ln -sP /dev/ser1 /fs/ram3/nbt-aa-plugin.log; "
            # the output of the programs the plugin starts (nbt_reset's log), alike
            "/boot/bin/ln -sP /dev/ser1 /fs/ram3/nbt-reboot.log; "
            "/boot/bin/cp %s %s/; "
            "echo '%s' > %s/version; echo a > %s/slot; /boot/bin/cp %s %s/; %s"
            "/boot/bin/ls -l %s %s; "
            # the HMI's warnings only reach BMWOTFagent's trace file: into the serial log once the HMI is up
            "/boot/bin/on -p 13 /boot/bin/sh -c '/boot/bin/sleep 45; echo NBT_AA_PLUGIN_LOG_BEGIN; "
            "/boot/bin/ls -l /fs/ram3; "
            "/boot/bin/cat /fs/ram3/nbt-aa-slot-info; echo NBT_AA_PLUGIN_LOG_END; "
            "echo NBT_OTF_DUMP_BEGIN; /boot/bin/cat /dev/shmem/nbt_otf_agent.bin; echo; echo NBT_OTF_DUMP_END' & %s"
            % (PLUGIN_DIR, slot, " ".join("%s/%s" % (IMAGE_DIR, n) for n in SLOT_FILES), slot,
               version.replace("'", ""), slot, RT_DIR,
               " ".join("%s/%s" % (IMAGE_DIR, n) for n in PLUGIN_FILES), PLUGIN_DIR,
               os.environ.get("NBT_EMULATOR_SETUP", "").strip() + " " if os.environ.get("NBT_EMULATOR_SETUP") else "",
               PLUGIN_DIR, slot, extra)).encode("ascii")


def patch_startup(data, services=False, guest=(), version="emulator build", overlay=False):
    """Insert the plugin copy into the single startup-script record that starts HmiMain3D."""
    result, offset, patched = bytearray(), 0, 0
    while offset + 4 <= len(data):
        size = struct.unpack_from("<H", data, offset)[0]
        if not size:
            result.extend(data[offset:])
            break
        if size < 4 or offset + size > len(data):
            raise SystemExit("emulator: invalid QNX startup-script record")
        record = data[offset:offset + size]
        if ANCHOR in record:
            if record.count(ANCHOR) != 1 or b"NBT_AA_PLUGIN_INSTALL" in record:
                raise SystemExit("emulator: unexpected HMI start record (image already has the plugin?)")
            copy = ("/boot/bin/mkdir -p %s; /boot/bin/cp /%s %s/; " % (HOOK_DIR, HOOK_LIB, HOOK_DIR)).encode() if HOOK else b""
            record = record.replace(ANCHOR, copy + install_commands(services, guest, version, overlay) + ANCHOR)
            if HOOK:
                if record.count(HMI_PRELOAD) != 1:
                    raise SystemExit("emulator: HmiMain3D's preload list not as expected (%s)" % HMI_PRELOAD.decode())
                record = record.replace(HMI_PRELOAD, HMI_PRELOAD[:11] + b"/" + GUARD_LIB.encode() + b":" + HMI_PRELOAD[11:])
            if services:
                if record.count(HMI_TRACE[0]) != 1:
                    raise SystemExit("emulator: HmiMain3D's preload list not as expected (%s)" % HMI_TRACE[0])
                record = record.replace(*HMI_TRACE)
            record = bytearray(record)
            record.extend(b"\0" * (-len(record) % 4))
            if len(record) > 0xffff:
                raise SystemExit("emulator: startup record too long")
            struct.pack_into("<H", record, 0, len(record))
            patched += 1
        result.extend(record)
        offset += size
    if patched != 1:
        raise SystemExit("emulator: expected exactly one HMI start record in the startup script")
    return bytes(result)


def replace_once(text, old, new, name):
    """Hook into a copy of the emulator's sources: old must occur exactly once (its line ends as the file's)."""
    if "\r\n" in text:
        old, new = old.replace("\n", "\r\n"), new.replace("\n", "\r\n")
    if text.count(old) != 1:
        raise SystemExit("emulator: %s: hook point found %d times (emulator sources changed?)" % (name, text.count(old)))
    return text.replace(old, new)


def hook(path, *pairs):
    text = path.read_bytes().decode("utf-8")
    for old, new in pairs:
        text = replace_once(text, old, new, path.name)
    path.write_bytes(text.encode("utf-8"))


def pe_exports(path):
    """The names a Windows DLL exports (its export directory)."""
    d = path.read_bytes()
    pe = struct.unpack_from("<I", d, 0x3c)[0]
    sections, optional_size = struct.unpack_from("<H", d, pe + 6)[0], struct.unpack_from("<H", d, pe + 20)[0]
    optional = pe + 24
    directories = optional + (112 if struct.unpack_from("<H", d, optional)[0] == 0x20b else 96)
    table = []
    for i in range(sections):
        size, address, raw_size, raw = struct.unpack_from("<IIII", d, optional + optional_size + 40 * i + 8)
        table.append((address, max(size, raw_size), raw))

    def offset(rva):
        return next(raw + rva - address for address, size, raw in table if address <= rva < address + size)

    directory = offset(struct.unpack_from("<I", d, directories)[0])
    count, names = struct.unpack_from("<I", d, directory + 24)[0], struct.unpack_from("<I", d, directory + 32)[0]
    result = []
    for i in range(count):
        start = offset(struct.unpack_from("<I", d, offset(names) + 4 * i)[0])
        result.append(d[start:d.index(b"\0", start)].decode("ascii"))
    return result


def angle(emulator, folder):
    """ANGLE's import libraries (from the emulator's DLLs) and the Khronos headers, made once; returns include, libs."""
    zig = emulator / ZIG
    lib, include = folder / "lib", folder / "include"
    lib.mkdir(parents=True, exist_ok=True)
    libs = []
    for name in ("libEGL", "libGLESv2"):
        implib = lib / (name + ".dll.lib")
        if not implib.is_file():
            definition = lib / (name + ".def")
            names = pe_exports(emulator / ANGLE_BIN / (name + ".dll"))
            definition.write_text("LIBRARY %s.dll\nEXPORTS\n" % name + "".join("  %s\n" % n for n in names))
            subprocess.run([str(zig), "dlltool", "-d", str(definition), "-l", str(implib), "-m", "i386:x86-64"],
                           check=True)
        libs.append(implib)
    for header, source in KHRONOS.items():
        target = include / header
        if not target.is_file():
            target.parent.mkdir(parents=True, exist_ok=True)
            with urllib.request.urlopen("https://raw.githubusercontent.com/KhronosGroup/" + source, timeout=60) as r:
                target.write_bytes(r.read())
    return include, libs


def build_overlay(emulator, folder):
    """The emulator's guest library and renderer with the overlay (scripts/emulator/overlay_*.c), into folder/;
    returns their paths."""
    spec = importlib.util.spec_from_file_location("nbt_emulator_bridge_build", emulator / BRIDGE / "build.py")
    bridge = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(bridge)          # only its compiler flags and source lists
    zig = str(emulator / ZIG)
    guest, host = folder / "guest", folder / "host"
    for part, target in (("guest", guest), ("host", host)):
        shutil.rmtree(target, ignore_errors=True)
        target.mkdir(parents=True)
        for source in (emulator / BRIDGE / part).iterdir():
            if source.suffix in (".c", ".h"):
                shutil.copy2(source, target / source.name)
        shutil.copy2(ROOT / ("scripts/emulator/overlay_%s.c" % part), target / ("overlay_%s.c" % part))
    hook(guest / "egl.c", ("NBT_API EGLBoolean eglSwapBuffers(EGLDisplay dpy, EGLSurface surf)\n{\n",
                           "NBT_API EGLBoolean eglSwapBuffers(EGLDisplay dpy, EGLSurface surf)\n{\n"
                           "    { extern void nbt_overlay_start(void); nbt_overlay_start(); }   /* overlay_guest.c */\n"))
    hook(host / "glh.h", ("#endif", "/* overlay_host.c (scripts/emulator.py) */\n"
                                    "int glh_overlay_validate(const uint8_t *p, uint32_t len);\n"
                                    "void glh_overlay_frame(uint8_t **pixels, int w, int h, const char *path);\n"
                                    "void glh_overlay_record(const uint8_t *p, uint32_t len, const char *path);\n"
                                    "void glh_phone_record(const uint8_t *p, uint32_t len, const char *path);\n"
                                    "void glh_input_record(const uint8_t *p, uint32_t len);\n\n#endif"))
    hook(host / "validate.c", ("    case 144: return L == 28;\n",
                               "    case 144: return L == 28;\n    case 200: return glh_overlay_validate(p, L);\n"
                               "    case 201: return L == 20;\n    case 202: return L > 0 && L < 64;\n"))
    hook(host / "render.c",
         ("if (main_target) glh_publish_async(&R.readback, R.w, R.h, R.frame_path);",
          "if (main_target) glh_overlay_frame(&R.readback, R.w, R.h, R.frame_path);"),
         ("    case 6: glFinish(); return RUN_ON;\n",
          "    case 6: glFinish(); return RUN_ON;\n    case 200: glh_overlay_record(p, L, R.frame_path); return RUN_ON;\n"
          "    case 201: glh_phone_record(p, L, R.frame_path); return RUN_ON;\n"
          "    case 202: glh_input_record(p, L); return RUN_ON;\n"))
    lib = guest / "libnbtgl.so"
    subprocess.run([zig, "cc", *bridge.GUEST_FLAGS, "-o", str(lib),
                    *[str(guest / s) for s in bridge.GUEST_SOURCES + ["overlay_guest.c"]]], check=True)
    include, libs = angle(emulator, folder.parent / "angle")
    renderer = host / "nbt-glhost-v2.exe"
    subprocess.run([zig, "cc", *bridge.HOST_FLAGS, "-o", str(renderer),
                    *[str(host / s) for s in bridge.HOST_SOURCES + ["overlay_host.c"]],
                    "-I", str(include), *[str(p) for p in libs], "-lws2_32", "-lkernel32", "-luser32"], check=True)
    return lib, renderer


def build_knob(folder):
    """nbt_knob for the car's QNX (the project's toolchain, as scripts/build_qnx.py builds it, with the MOST client
    nbt_key and nbt_hwvideo use); returns its path."""
    sys.path.insert(0, str(ROOT / "scripts"))
    import build_qnx
    build_qnx.use_toolchain()
    folder.mkdir(parents=True, exist_ok=True)
    knob_dir = ROOT / "src/android_auto/knob"
    ref = [str(knob_dir / "ref/dsi_client.cpp"), str(knob_dir / "ref/most/client.cpp")]
    knob = folder / "nbt_knob"
    subprocess.run([build_qnx.tool("qcc"), *build_qnx.CXX, "-Iref", "nbt_knob.cpp", *ref, "ref/car/ccs_input.cpp",
                    "-lm", "-o", str(knob)], check=True, cwd=str(knob_dir))
    return knob


def build_guest(folder):
    """The GUEST programs for the emulator's QNX; returns {name: path} of those that built (a failed one is left out,
    with a message)."""
    sys.path.insert(0, str(ROOT / "scripts"))
    import build_qnx
    build_qnx.use_toolchain()
    folder.mkdir(parents=True, exist_ok=True)
    result = {}
    for name, (source, _, libs) in GUEST.items():
        program = folder / name
        try:
            subprocess.run([build_qnx.tool("qcc"), *build_qnx.CC, "-O2", "-Wall", "-Wextra", "-Wc,-std=gnu99",
                            str(ROOT / source), *libs, "-o", str(program)], check=True)
            result[name] = program
        except (OSError, subprocess.CalledProcessError) as error:
            print("emulator: %s did not build (%s)%s" % (name, error, ": the plugin comes about 2 minutes after the start"
                                                         if name == "nbt_hmi_start" else ""))
    return result


def payload_version(payload):
    """The payload's version (its manifest), for the slot's version file as the installer writes it."""
    try:
        return str(json.loads((payload / "manifest.json").read_text(encoding="utf-8"))["version"])
    except (OSError, ValueError, KeyError):
        return "emulator build"


def build_image(emulator, payload, folder, knob=None, extra=None, guest=None, lib=None):
    """A copy of the emulator's native image with the plugin (and nbt_knob, the GUEST programs, guest = {name: path},
    the extra files, {image path: file}, the guest GL library with the overlay for the stability notice), in folder/;
    returns its path."""
    missing = ["%s/%s" % f for f in FILES if not (payload / f[0] / f[1]).is_file()]
    if missing:
        raise SystemExit("emulator: missing in %s: %s" % (payload, ", ".join(missing)))
    sys.path.insert(0, str(emulator / "tools"))
    from inspect_nbt_ifs import find_imagefs
    from repack_nbt_ifs import repack
    source = emulator / NATIVE_IFS
    data = source.read_bytes()
    entry = next(e for e in find_imagefs(data)["entries"] if e["path"] == "proc/boot/.startupscript")
    folder.mkdir(parents=True, exist_ok=True)
    script = folder / "startupscript.bin"
    script.write_bytes(patch_startup(data[entry["absolute_offset"]:entry["absolute_offset"] + entry["size"]],
                                     knob is not None, tuple(guest or ()), payload_version(payload),
                                     lib is not None))
    output = folder / "native_aa.ifs"
    output.unlink(missing_ok=True)
    add = {"%s/%s" % (IMAGE_DIR.lstrip("/"), name): payload / where / name for where, name in FILES}
    replace = {"proc/boot/.startupscript": script}
    if lib:
        replace[GUEST_LIB] = lib
    if knob:
        add[KNOB.lstrip("/")] = knob
    for name, path in (guest or {}).items():
        if not (WEB and name in NET_PROGRAMS):
            add[GUEST[name][1].lstrip("/")] = path
    if "nbt_notice" in (guest or {}):
        add[NOTICE_FONT[1].lstrip("/")] = ROOT / NOTICE_FONT[0]
    if knob and emulated_steps():
        steps = folder / "emulated-steps.txt"
        steps.write_text("".join(s + "\n" for s in emulated_steps()), encoding="ascii", newline="\n")
        add[STEPS_FILE.lstrip("/")] = steps
    add.update(extra or {})
    if devices_script():
        devices = folder / "emu-devices.sh"
        devices.write_text(devices_script(), encoding="utf-8", newline="\n")
        add[DEVICES_SCRIPT.lstrip("/")] = devices
    if WEB:
        net = folder / "emu-net.sh"
        net.write_text(net_script(guest or ()), encoding="ascii", newline="\n")
        add[NET_SCRIPT.lstrip("/")] = net
    repack(source, output, replace, add, add_mode=0o755)
    return output


# the emulator's viewer with our image as its native one (its module constant), as its launcher starts it
# and the iDrive controller on MOST as the car's (scripts/emulator/ccs_controller.py)
VIEWER = """
import sys
from pathlib import Path
runner, image, renderer, ours, ncd = sys.argv[1:6]
sys.path[0:0] = [runner, str(Path(runner).parent / "native-controls"), ours]
import os
if os.environ.get("NBT_EMULATOR_FRAMES"):   # the frame the window shows, as PNG, for the guest's libwal_emu.so
    import http.server, threading, time, zlib, struct
    import webui
    seen = [None, 0.0]
    good = [None]   # the last picture made: served when the frame cannot be read now

    def read_frame():
        # the renderer replaces frame.ppm several times a second: a read on its replacement fails (3 of 100 while the
        # screen changed, emulator 2026-12-21, and each such answer held nbt_remote's pictures up for 3 to 10 s)
        for attempt in range(5):
            try:
                return (seen[0] / "frame.ppm").read_bytes()
            except OSError:
                time.sleep(0.01)
        return b""

    def frame_png():
        if time.monotonic() - seen[1] > 2:
            seen[0], seen[1] = webui.current()[0], time.monotonic()
        data = read_frame() if seen[0] else b""
        parts = data.split(b"\\n", 3)
        if len(parts) < 4 or parts[0] != b"P6":
            return good[0]
        w, h = map(int, parts[1].split())
        px, row = parts[3], w * 3
        raw = b"".join(b"\\0" + px[r * row:(r + 1) * row] for r in range(h))
        chunk = lambda t, b: struct.pack(">I", len(b)) + t + b + struct.pack(">I", zlib.crc32(t + b))
        good[0] = (b"\\x89PNG\\r\\n\\x1a\\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
                   chunk(b"IDAT", zlib.compress(raw, 1)) + chunk(b"IEND", b""))
        return good[0]

    class Frames(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            try:
                png = frame_png() if self.path == "/frame.png" else None
            except (OSError, ValueError):
                png = good[0] if self.path == "/frame.png" else None
            self.send_response(200 if png else 404)
            self.send_header("Content-Length", str(len(png or b"")))
            self.end_headers()
            self.wfile.write(png or b"")

        def log_message(self, *args):
            pass
    server = http.server.ThreadingHTTPServer(("127.0.0.1", int(os.environ["NBT_EMULATOR_FRAMES"])), Frames)
    threading.Thread(target=server.serve_forever, daemon=True).start()
if ncd:   # --coding: the viewer's coding step (tools/apply_coding.py) takes our NCD in place of coding/*.ncd
    root = Path(runner).parents[2]
    sys.path[0:0] = [str(root / "tools"), str(root / "work/startup-analysis")]
    import apply_coding
    coded = apply_coding.coded_ifs
    apply_coding.coded_ifs = lambda source, ncd_=None, on_rebuild=None: coded(source, ncd=Path(ncd), on_rebuild=on_rebuild)
import viewer
import ccs_controller
ccs_controller.install()
if os.environ.get("NBT_EMULATOR_HEADLESS"):   # --headless: no window, the web page instead
    init = viewer.LiveViewer.__init__

    def __init__(self, *args, **kwargs):
        init(self, *args, **kwargs)
        self.root.withdraw()
    viewer.LiveViewer.__init__ = __init__
viewer.NATIVE_IFS = Path(image)
if renderer:
    viewer.DEFAULT_RENDERER = Path(renderer)
sys.argv = [viewer.__file__, "--native"]
viewer.main()
"""


def running(emulator):
    sys.path.insert(0, str(emulator / RUNNER))
    from webui import current
    return bool(current()[0])


# the emulator's coding table, recovered from HmiMain3D: per parameter its block, byte, mask and named values
CODING_SCHEMA = "work/graphics-port/syset-native/hmi_native_coding_schema.json"


def write_coding(emulator, changes, out):
    """A copy of the emulator's NCD (coding/*.ncd, Motorola S-records) with changes ["NAME=VALUE", ...] applied, into
    out: VALUE a number or one of the parameter's names in the table (aktiv / nicht_aktiv / sia / restricted / ...,
    also on / off). Only HmiMain3D sees this coding: the emulator runs no Connectivity."""
    records = json.loads((emulator / CODING_SCHEMA).read_text(encoding="utf-8"))["records"]
    sys.path.insert(0, str(emulator / "work/startup-analysis"))
    from startup_screen import NCD
    lines = Path(NCD).read_text(encoding="ascii").splitlines()
    widths = {"1": 2, "2": 3, "3": 4}
    for change in changes:
        name, _, text = change.partition("=")
        name, text = name.strip(), text.strip()
        rows = [r for r in records if r["parameter"] == name]
        if not rows or not text:
            raise SystemExit("--coding %s: no such coding parameter in HmiMain3D's table (NAME=VALUE)" % change)
        row = rows[0]
        if row["first_byte"] != row["last_byte"]:
            raise SystemExit("--coding %s: a parameter of several bytes, not supported" % name)
        names = {}
        for r in rows:
            suffix = r["feature_name"][len("va_" + name):].lstrip("_").lower() or "aktiv"
            names[suffix] = r["compare_value"]
        names.setdefault("on", names.get("aktiv"))
        names.setdefault("off", names.get("nicht_aktiv"))
        try:
            value = int(text, 0)
        except ValueError:
            value = names.get(text.lower())
        mask = row["mask"]
        shift = (mask & -mask).bit_length() - 1
        if value is None or value < 0 or value > mask >> shift:
            raise SystemExit("--coding %s: the value is one of %s or 0..%d" % (change, sorted(k for k in names if names[k] is not None), mask >> shift))
        address = (int(row["block_id"], 16) << 8) + row["first_byte"]
        for i, line in enumerate(lines):
            if len(line) < 4 or line[0] != "S" or line[1] not in widths:
                continue
            raw = bytearray.fromhex(line[2:])
            width = widths[line[1]]
            start = int.from_bytes(raw[1:1 + width], "big")
            at = address - start
            if 0 <= at < len(raw) - width - 2:
                old = raw[1 + width + at]
                new = (old & ~mask & 0xFF) | (value << shift)
                raw[1 + width + at] = new
                raw[-1] = 0xFF - (sum(raw[:-1]) & 0xFF)
                lines[i] = line[:2] + raw.hex().upper()
                print("coding: %s %d -> %d (block %s byte %d)" % (name, (old & mask) >> shift, value, row["block_id"],
                                                                   row["first_byte"]))
                break
        else:
            raise SystemExit("--coding %s: its byte is not in %s" % (name, NCD))
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("\r\n".join(lines) + "\r\n", encoding="ascii", newline="")
    return out


def start(emulator, image, renderer=None, ncd=None):
    """Start the emulator's viewer on image (in the background: build_all.py ends, the window stays), with renderer
    in place of its own if given, and the coding of ncd (write_coding) in place of its own if given."""
    runner = emulator / RUNNER
    sys.path.insert(0, str(runner))
    from webui import viewer_python
    python = viewer_python()
    pythonw = python.with_name("pythonw.exe")
    flags = subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0
    subprocess.Popen([str(pythonw if pythonw.is_file() else python), "-c", VIEWER, str(runner), str(image),
                      str(renderer) if renderer else "", str(ROOT / "scripts/emulator"), str(ncd) if ncd else ""],
                     cwd=str(emulator), stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                     stderr=subprocess.DEVNULL, creationflags=flags)
    print("emulator started with", image)
    print("  menu entry only with CARSHARING coded (--coding CARSHARING=1): else our page opens by itself with the")
    print("  emulated phone, or with a long BACK")
    print("  its log: %s (newest run-*), the plugin's lines as it writes them"
          % (runner / "runs" / "run-*" / "serial_com1.log"))


PHONES = ("carplay", "android", "none")


def stop():
    """Ends the running emulator (a --headless one has no window to close): the controller's stop, then its processes."""
    sys.path.insert(0, str(EMULATOR / RUNNER))
    import webui
    run, info = webui.current()
    if not run:
        print("emulator: not running")
        return
    with (run / "controller-actions.jsonl").open("a", encoding="utf-8") as actions:
        actions.write('{"action": "stop"}\n')
    for _ in range(20):
        if not webui.alive(info.get("qemu_pid")):
            break
        time.sleep(0.5)
    for pid in (info.get("owner_pid"), info.get("qemu_pid")):
        if pid and webui.alive(pid):
            subprocess.run(["taskkill", "/F", "/T", "/PID", str(pid)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    print("emulator: stopped (%s)" % run.name)


def deploy(emulator, payload, folder, phone=None, overlay=True, coding=None, chairplay_at=None, headless=False,
           hook=None):
    """Build the image with the plugin from the payload (installer/payload) into folder/ and start the emulator on it;
    with nbt_knob and the emulated session when nbt_knob builds; phone: the session it plays (PHONES, default
    EMULATED_PHONE); overlay: the stability notice over iDrive's frame (the GL bridge's overlay, nbt_decoder); coding:
    ["NAME=VALUE", ...] changed in the emulator's coding for this run (write_coding); chairplay_at: ChairPlay on
    another PC (chairplay()); headless: no window (the web page shows and drives it; stop() ends it); hook: this
    libnbt_aa_hook.so, with the libnbt_aa_guard.so next to it preloaded into HmiMain3D (HMI_PRELOAD)."""
    global EMULATED_PHONE, HOOK
    guard = Path(hook).with_name("libnbt_aa_guard.so") if hook else None
    for file in (hook, guard) if hook else ():
        if not Path(file).is_file():
            raise SystemExit("emulator: %s is not there" % file)
    HOOK = bool(hook)
    if phone:
        EMULATED_PHONE = phone
    emulator = Path(emulator).resolve()
    check(emulator)
    if running(emulator):
        raise SystemExit("emulator: it is running, close its window first (or python scripts/emulator.py --stop)")
    if headless:
        os.environ["NBT_EMULATOR_HEADLESS"] = "1"
    ncd = write_coding(emulator, coding, folder / "coding.ncd") if coding else None
    started = time.monotonic()
    knob, extra = None, {}
    try:
        knob = build_knob(folder / "out")
        import build_qnx   # on the path since build_knob
        runtime = build_qnx.find_sdp() / CPP_RUNTIME[1]
        if not runtime.is_file():
            raise OSError("%s not found (the QNX 6.5 SDK)" % runtime)
        extra[CPP_RUNTIME[0]] = runtime
        print("emulator: nbt_knob: %s" % knob)
    except (OSError, subprocess.CalledProcessError, SystemExit) as error:
        knob, extra = None, {}
        print("emulator: no nbt_knob (it did not build: %s); the plugin only" % error)
    try:
        guest = build_guest(folder / "out")
    except SystemExit as error:   # no toolchain
        guest = {}
        print("emulator: no guest programs (%s): the plugin comes about 2 minutes after the start" % error)
    global WEB
    import build_qnx   # on the path since build_knob / build_guest
    sdk = [build_qnx.find_sdp() / f[0] for f in (NIC_DRIVER, PCI_SERVER, ROUTE)]
    needed = ("tftp_get", "libwal_emu.so", "libprio_floor.so")
    if knob and all(n in guest for n in needed) and (payload / "slot/nbt_remote").is_file() and all(f.is_file() for f in sdk):
        served = folder / TFTP_DIR
        served.mkdir(parents=True, exist_ok=True)
        (served / "urandom").write_bytes(os.urandom(4096))   # net_script: the guest's /dev/urandom
        if (build_qnx.find_sdp() / PTY_DRIVER).is_file():
            shutil.copy2(build_qnx.find_sdp() / PTY_DRIVER, served / "devc-pty")
        for program in ("nbt_remote", "nbt_cluster") + SSH_PROGRAMS:
            if (payload / "slot" / program).is_file():
                shutil.copy2(payload / "slot" / program, served / program)
        for name in NET_PROGRAMS:
            if name in guest:
                shutil.copy2(guest[name], served / name)
        if FEED:
            shutil.copy2(FEED, served / FEED_FILE)
        for (_, there), path in zip((NIC_DRIVER, PCI_SERVER, ROUTE), sdk):
            extra[there.lstrip("/")] = path
        os.environ.setdefault("NBT_EMULATOR_NET", "-netdev user,id=net0,tftp=%s,hostfwd=tcp:0.0.0.0:%d-:%d "
                              "-device e1000,netdev=net0,romfile=" % (served, WEB_PORT, WEB_PORT))
        os.environ["NBT_EMULATOR_FRAMES"] = str(FRAME_PORT)   # the launcher's frame server (VIEWER)
        WEB = True
        print("emulator: the web page at http://<this PC>:%d/, every address (admin / admin unless remote.conf says otherwise)"
              % WEB_PORT)
    lib = renderer = None
    if overlay and "nbt_notice" in guest:
        try:
            lib, renderer = build_overlay(emulator, folder / "bridge")
            print("emulator overlay: %s, %s" % (lib, renderer))
        except (OSError, ValueError, subprocess.CalledProcessError, SystemExit) as error:
            lib = renderer = None
            print("emulator: no overlay (%s): no stability notice on screen" % error)
    elif overlay:
        print("emulator: nbt_notice did not build: no stability notice on screen")
    if EMULATED_PHONE == "carplay":
        chairplay(folder / "chairplay", chairplay_at)
    if hook:
        extra[GUARD_LIB], extra[HOOK_LIB] = guard, Path(hook)
        print("emulator: %s preloaded into HmiMain3D, %s in %s" % (guard, hook, HOOK_DIR))
    image = build_image(emulator, payload, folder, knob, extra, guest, lib)
    print("emulator image with the plugin: %s (%d s)" % (image, time.monotonic() - started))
    start(emulator, image, renderer, ncd)
    if headless:
        print("emulator: headless, no window: the web page shows it; python scripts/emulator.py --stop ends it")


if __name__ == "__main__":
    if sys.argv[1:] == ["--stop"]:
        stop()
        raise SystemExit(0)
    arguments = [a for a in sys.argv[1:] if a not in ("--no-overlay", "--headless")]
    phone = None
    if len(arguments) == 3 and arguments[1] == "--phone" and arguments[2] in PHONES:
        phone = arguments[2]   # the session the emulator plays (none: no phone connected)
        del arguments[1:]
    if len(arguments) != 1:
        raise SystemExit("usage: python scripts/emulator.py <emulator folder> [--phone carplay|android|none] "
                         "[--no-overlay] [--headless]  |  python scripts/emulator.py --stop")
    deploy(arguments[0], ROOT / "installer/payload", ROOT / "local/emulator", phone, "--no-overlay" not in sys.argv,
           headless="--headless" in sys.argv)
