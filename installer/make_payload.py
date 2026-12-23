"""Collect the car-tested build outputs into installer/payload (+ manifest.json with SHA-256 per file).
Usage: python installer/make_payload.py [version]
       python installer/make_payload.py [version] --built build/qnx-build-<time> [--pem-dir <folder>]
version: as given; without it build_version() (user 2026-12-07): <date>-<commit>+CLEAN or +DIRTY.
The payload contains binaries and the head-unit TLS identity; it is not committed (see .gitignore) but bundled into the
release builds. Slots (user 2026-12-06): the files of one version (the real plugin libNbtAndroidAutoMain.so, its XML and
texts, boot.sh and the programs) are in slot/ and have the target {slot}/<name>, which the installer puts into
NbtAndroidAutoRT/slot-a or slot-b; plugin/ holds only the loader libNbtAndroidAuto.so and the manifest, the files of
Plugins/NbtAndroidAuto; rt/ the files shared by both slots (CarPlay's car icon). Rebuild libNbtAndroidAuto.so in the QNX VM after any change to src/idrive/aa_entry_plugin.cpp first.
--built takes the programs and plugin files from a scripts/build_all.py run instead of the developer's build folders,
plus nbt_reset (Advanced > Reboot) and the optional SRM files (guard, hook, srm.cfg) for the USB/SSH installers;
the PEM files (public NBT-AAD head-unit identity) then come from --pem-dir (default: slot/ of an existing payload, rt/
before the slots, e.g. unpacked from a release ZIP).
"""
import argparse
import hashlib
import json
import shutil
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
OUT = REPO / 'installer' / 'payload'
RT = '/var/opt/hmi/data/rw/NbtAndroidAutoRT'
PLUGIN = '/var/opt/hmi/data/rw/Plugins/NbtAndroidAuto'
SRM = '/var/opt/sys'
SLOT = '{slot}'   # the installer's slot folder, NbtAndroidAutoRT/slot-a or slot-b
SRM_CFG_TEXT = (
    '<SRM-config><BaseSpec><ConnectSinkRetry>3</ConnectSinkRetry></BaseSpec>'
    '<EnvSpec><EnvSpecEntry><Process>HmiMain3D</Process><Key>LD_PRELOAD</Key>'
    '<Value>/var/opt/sys/libnbt_aa_guard.so</Value></EnvSpecEntry></EnvSpec>'
    '</SRM-config>\n'
)
ENTRY = REPO / 'build' / 'aa-entry-20261106'
PROTO = REPO / 'build' / 'native-prototype-20261106' / 'package'
# (local source, payload name, target path on the car, mode)
FILES = [
    (ENTRY / 'native_service', 'slot/native_service', SLOT + '/native_service', '700'),
    (ENTRY / 'oneplus_native', 'slot/oneplus_native', SLOT + '/oneplus_native', '700'),
    (ENTRY / 'nbt_knob', 'slot/nbt_knob', SLOT + '/nbt_knob', '700'),
    (ENTRY / 'nbt_hwvideo', 'slot/nbt_hwvideo', SLOT + '/nbt_hwvideo', '700'),
    (ENTRY / 'decode_runner', 'slot/decode_runner', SLOT + '/decode_runner', '700'),
    (ENTRY / 'nbt_cluster', 'slot/nbt_cluster', SLOT + '/nbt_cluster', '700'),
    (ENTRY / 'nbt_remote', 'slot/nbt_remote', SLOT + '/nbt_remote', '700'),
    (PROTO / 'accessory_window', 'slot/accessory_window', SLOT + '/accessory_window', '700'),
    (PROTO / 'fifo_http', 'slot/fifo_http', SLOT + '/fifo_http', '700'),
    (PROTO / 'cert.pem', 'slot/cert.pem', SLOT + '/cert.pem', '600'),
    (PROTO / 'key.pem', 'slot/key.pem', SLOT + '/key.pem', '600'),
    (PROTO / 'ca.pem', 'slot/ca.pem', SLOT + '/ca.pem', '600'),
    (REPO / 'scripts' / 'nbt-aa-boot.sh', 'slot/boot.sh', SLOT + '/boot.sh', '700'),
    (REPO / 'scripts' / 'nbt-aa-restart.sh', 'slot/restart.sh', SLOT + '/restart.sh', '700'),
    (REPO / 'scripts' / 'nbt-web-server.sh', 'slot/web-server.sh', SLOT + '/web-server.sh', '700'),
    (REPO / 'scripts' / 'nbt-gpu-watch.sh', 'slot/gpu-watch.sh', SLOT + '/gpu-watch.sh', '700'),
    (REPO / 'scripts' / 'nbt-a2i-shim.sh', 'slot/a2i-shim.sh', SLOT + '/a2i-shim.sh', '700'),
    (ENTRY / 'NbtAndroidAuto' / 'libNbtAndroidAutoMain.so', 'slot/libNbtAndroidAutoMain.so',
     SLOT + '/libNbtAndroidAutoMain.so', '755'),
    (ENTRY / 'NbtAndroidAuto' / 'NbtAndroidAuto.xml', 'slot/NbtAndroidAuto.xml', SLOT + '/NbtAndroidAuto.xml', '644'),
    (ENTRY / 'NbtAndroidAuto' / 'NbtAndroidAuto_ALL_Texts.zip', 'slot/NbtAndroidAuto_ALL_Texts.zip',
     SLOT + '/NbtAndroidAuto_ALL_Texts.zip', '644'),
    (ENTRY / 'NbtAndroidAuto' / 'NbtAndroidAuto_ALL_Images.zip', 'slot/NbtAndroidAuto_ALL_Images.zip',
     SLOT + '/NbtAndroidAuto_ALL_Images.zip', '644'),
    # Plugins/NbtAndroidAuto: the loader (src/idrive/aa_loader.c) and the manifest only
    (ENTRY / 'NbtAndroidAuto' / 'libNbtAndroidAuto.so', 'plugin/libNbtAndroidAuto.so', PLUGIN + '/libNbtAndroidAuto.so', '755'),
    (ENTRY / 'NbtAndroidAuto' / 'NbtAndroidAuto.manifest', 'plugin/NbtAndroidAuto.manifest',
     PLUGIN + '/NbtAndroidAuto.manifest', '644'),
]


def built_files(built, pem_dir):
    """FILES with the sources replaced by a scripts/build_all.py output folder."""
    programs, resources = built / 'programs', built / 'plugin-resources'
    result = []
    for source, name, target, mode in FILES:
        leaf = Path(name).name
        if leaf.endswith('.pem'):
            source = pem_dir / leaf
        elif leaf.startswith('NbtAndroidAuto'):   # the XML, the manifest, the texts and images
            source = resources / leaf
        elif leaf.endswith('.sh'):
            pass  # boot.sh, restart.sh, web-server.sh, gpu-watch.sh: straight from scripts/
        else:
            source = programs / leaf
        result.append((source, name, target, mode))
    # Advanced > Reboot (src/idrive/reboot): UDS to the head unit's own diagnostic server
    result.append((programs / 'nbt_reset', 'slot/nbt_reset', SLOT + '/nbt_reset', '700'))
    # System > Update from USB (src/idrive/usb_update): verified inactive-slot installer from FAT32 USB
    result.append((programs / 'nbt_usb_update', 'slot/nbt_usb_update', SLOT + '/nbt_usb_update', '700'))
    # read-only test tool for the parking screen analysis (docs/PARKING-RETURN.md)
    result.append((programs / 'nbt_hmi_peek', 'slot/nbt_hmi_peek', SLOT + '/nbt_hmi_peek', '700'))
    return result


def git(*args):
    """git's output in the repository, stripped; None when git fails or is missing."""
    try:
        r = subprocess.run(['git', *args], cwd=str(REPO), capture_output=True, text=True)
    except OSError:
        return None
    return r.stdout.strip() if r.returncode == 0 else None


def build_version(base=None):
    """The package's version (user 2026-12-07), shown in iDrive's Settings > About: the release builds' name,
    <UTC date>.<run number>-<8 characters of the commit> (the workflow passes it as base), or here
    <UTC date>-<commit>; then +CLEAN when the working tree has no change (no modified or new file git sees) and the
    commit is on the remote (a remote branch contains it), else +DIRTY (also without git)."""
    commit = git('rev-parse', '--short=8', 'HEAD')
    if not base:
        base = time.strftime('%Y.%m.%d', time.gmtime()) + ('-' + commit if commit else '')
    clean = bool(commit) and git('status', '--porcelain') == '' and bool(git('branch', '-r', '--contains', 'HEAD'))
    return base + ('+CLEAN' if clean else '+DIRTY')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('version', nargs='?', help='the package version (default: build_version())')
    parser.add_argument('--built', type=Path, help='output folder of scripts/build_all.py')
    parser.add_argument('--pem-dir', type=Path, default=OUT / 'slot' if (OUT / 'slot' / 'cert.pem').is_file() else OUT / 'rt',
                        help='folder with cert.pem, key.pem, ca.pem')
    parser.add_argument('--decoder', type=Path,
                        help='nbt_decoder to include (decoder mode). Default: the one --built has '
                             '(src/android_auto/decoder/nbt_decoder.c)')
    args = parser.parse_args()
    version = args.version or build_version()
    if args.built:
        files = built_files(args.built.resolve(), args.pem_dir.resolve())
        pems = {}
        for source, name, _, _ in files:   # read the PEMs before OUT is replaced (they may live in it)
            if name.endswith('.pem'):
                pems[name] = source.read_bytes()
    else:
        files, pems = FILES, {}
        plugin_src = REPO / 'src' / 'idrive' / 'aa_entry_plugin.cpp'
        plugin_bin = ENTRY / 'NbtAndroidAuto' / 'libNbtAndroidAutoMain.so'
        if plugin_bin.stat().st_mtime < plugin_src.stat().st_mtime:
            sys.exit('libNbtAndroidAutoMain.so is older than aa_entry_plugin.cpp: rebuild it in the QNX VM first.')
    if not args.decoder and args.built:
        args.decoder = args.built.resolve() / 'programs' / 'nbt_decoder'
    if args.decoder and args.decoder.is_file():
        files = list(files) + [(args.decoder, 'slot/nbt_decoder', SLOT + '/nbt_decoder', '700')]
        print('including', args.decoder, '(decoder mode, used unless decoder.off is on the car)')
        # the stability notice's font (user 2026-12-11): a file next to nbt_decoder, read by it only while a new
        # version is being checked (src/android_auto/decoder/nbt_notice.h)
        font = REPO / 'src' / 'android_auto' / 'decoder' / 'nbt_notice.font'
        files = list(files) + [(font, 'slot/nbt_notice.font', SLOT + '/nbt_notice.font', '644')]
    carplay = args.built.resolve() / 'programs' / 'nbt_carplay' if args.built else None
    if carplay and carplay.is_file():
        files = list(files) + [(carplay, 'slot/nbt_carplay', SLOT + '/nbt_carplay', '700')]
        print('including', carplay, '(CarPlay mode, used unless carplay.off is on the car)')
        keygen = carplay.with_name('nbt_keygen')   # makes the pairing keys ahead; without it nbt_carplay does
        if keygen.is_file():
            files += [(keygen, 'slot/nbt_keygen', SLOT + '/nbt_keygen', '700')]
    # SSH and SFTP on the web interface's port (scripts/ssh_deps.py, docs/REMOTE.md): the two only together
    ssh = [args.built.resolve() / 'programs' / name for name in ('dropbear', 'sftp-server')] if args.built else []
    if ssh and all(path.is_file() for path in ssh):
        files = list(files) + [(path, 'slot/' + path.name, SLOT + '/' + path.name, '700') for path in ssh]
        for name in ('dropbear.LICENSE', 'sftp-server.LICENCE'):   # their licences, with them
            if (ssh[0].with_name(name)).is_file():
                files += [(ssh[0].with_name(name), 'slot/' + name, SLOT + '/' + name, '644')]
    # CarPlay's car icon (2026-12-03): local/carplay.oem-icon.png, the driver's own picture (local/ is not committed),
    # goes to the package when it is there; nbt_carplay takes it before the car's own logo (cp_airplay.c, oem_icon).
    # Shared by both slots, as the settings: the driver's picture, not part of a version
    icon = REPO / 'local' / 'carplay.oem-icon.png'
    if icon.is_file():
        files = list(files) + [(icon, 'rt/carplay.oem-icon.png', RT + '/carplay.oem-icon.png', '644')]
        print('including', icon, "(CarPlay's car icon)")
    # local wireless mode (docs/WIRELESS-LOCAL-WIFI.md): nbt_wifi, nbt_iapgate, the example settings and Realtek's
    # firmware with its licence text, from local/wifi/ (not committed; checked as scripts/local_setup.py lists it),
    # shared by both slots like the settings
    wifi = args.built.resolve() / 'programs' / 'nbt_wifi' if args.built else None
    if wifi and wifi.is_file():
        sys.path.insert(0, str(REPO / 'scripts'))
        import local_setup
        if not local_setup.WIFI_FIRMWARE.is_file():
            try:
                local_setup.fetch_wifi_firmware()
            except OSError as error:   # offline clone without local/wifi/: leave local wireless out
                print('leaving out', wifi, '(local wireless mode): could not fetch firmware:', error)
                wifi = None
        if wifi and not local_setup.wifi_firmware_ok():
            sys.exit('nbt_wifi needs %s (%d bytes, SHA-256 %s) and %s next to it: see docs/WIRELESS-LOCAL-WIFI.md'
                     % (local_setup.WIFI_FIRMWARE, local_setup.WIFI_FIRMWARE_SIZE, local_setup.WIFI_FIRMWARE_SHA256,
                        local_setup.WIFI_LICENCE.name))
    if wifi:
        files = list(files) + [
            (wifi, 'slot/nbt_wifi', SLOT + '/nbt_wifi', '700'),
            (args.built.resolve() / 'programs' / 'nbt_iapgate', 'slot/nbt_iapgate', SLOT + '/nbt_iapgate', '700'),
            (args.built.resolve() / 'programs' / 'nbt_btlink', 'slot/nbt_btlink', SLOT + '/nbt_btlink', '700'),
            (REPO / 'src' / 'wifi' / 'wifi.conf.default', 'rt/wifi.conf.default', RT + '/wifi.conf.default', '644'),
            (local_setup.WIFI_FIRMWARE, 'rt/wifi-firmware/rtl8821aufw.bin',
             RT + '/wifi-firmware/rtl8821aufw.bin', '644'),
            (local_setup.WIFI_LICENCE, 'rt/wifi-firmware/rtl8821aufw.bin.licence.txt',
             RT + '/wifi-firmware/rtl8821aufw.bin.licence.txt', '644')]
        print('including', wifi, '(local wireless mode, with the firmware from local/wifi/)')
        # the RTL8812BU's (TP-Link Archer T3U), when it is in local/wifi/ too
        t3u = local_setup.WIFI_FIRMWARE_8822B
        if t3u.is_file():
            if not local_setup.wifi_firmware_ok(t3u, local_setup.WIFI_FIRMWARE_8822B_SIZE,
                                                local_setup.WIFI_FIRMWARE_8822B_SHA256):
                sys.exit('%s: not %d bytes, SHA-256 %s, or %s.licence.txt missing: see docs/WIRELESS-LOCAL-WIFI.md'
                         % (t3u, local_setup.WIFI_FIRMWARE_8822B_SIZE, local_setup.WIFI_FIRMWARE_8822B_SHA256, t3u.name))
            files += [(t3u, 'rt/wifi-firmware/' + t3u.name, RT + '/wifi-firmware/' + t3u.name, '644'),
                      (t3u.with_name(t3u.name + '.licence.txt'), 'rt/wifi-firmware/' + t3u.name + '.licence.txt',
                       RT + '/wifi-firmware/' + t3u.name + '.licence.txt', '644')]
            print('including', t3u, '(the Archer T3U\'s firmware)')
    shim = args.built.resolve() / 'programs' / 'libnbt_a2i_shim.so' if args.built else None
    if shim and shim.is_file():
        files = list(files) + [(shim, 'slot/libnbt_a2i_shim.so', SLOT + '/libnbt_a2i_shim.so', '755')]
    # SRM support (src/srm): the hook lives in each slot together with the plugin;
    # the guard and srm.cfg stay global in /var/opt/sys and are written only with the SRM checkbox (--srm).
    srm_src = (args.built.resolve() / 'programs') if args.built else (REPO / 'build' / 'final-srm-programs')
    srm_cfg = None
    if (srm_src / 'libnbt_aa_guard.so').is_file() and (srm_src / 'libnbt_aa_hook.so').is_file():
        srm_cfg = SRM_CFG_TEXT.encode('ascii')
        files = list(files) + [
            (srm_src / 'libnbt_aa_hook.so', 'slot/libnbt_aa_hook.so', SLOT + '/libnbt_aa_hook.so', '755'),
            (srm_src / 'libnbt_aa_guard.so', 'srm/libnbt_aa_guard.so', SRM + '/libnbt_aa_guard.so', '755'),
            (None, 'srm/srm.cfg', SRM + '/srm.cfg', '644')]
        print('including SRM support:', srm_src)
    else:
        print('leaving out SRM support: libnbt_aa_guard.so / libnbt_aa_hook.so not in', srm_src)
    if OUT.exists():
        shutil.rmtree(OUT)
    entries = []
    for source, name, target, mode in files:
        if name == 'srm/srm.cfg':
            data = srm_cfg
        else:
            data = pems[name] if name in pems else source.read_bytes()
        if name.endswith('.sh'):
            data = data.replace(b'\r\n', b'\n')     # the car's shell does not accept CR
        destination = OUT / name
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_bytes(data)
        entries.append({'source': name, 'target': target, 'mode': mode, 'size': len(data),
                        'sha256': hashlib.sha256(data).hexdigest()})
        print('%-42s %8d' % (name, len(data)))
    # layout "slots": the installer refuses a payload without it (and an older installer this one, as its targets
    # name {slot})
    (OUT / 'manifest.json').write_text(json.dumps({'version': version, 'layout': 'slots', 'files': entries}, indent=2),
                                       encoding='utf-8')
    print('payload', version, '->', OUT)


if __name__ == '__main__':
    main()
