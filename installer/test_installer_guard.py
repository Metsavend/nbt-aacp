# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Valentin Radu
"""The installer's safety net (user 2026-12-07): python installer/test_installer_guard.py

A stand-in head unit (no SSH) runs the real install, uninstall and "Save diagnostic logs" with the payload in
installer/payload: every command they send must pass the check, the slot cleanup must not see '.' and '..' (the head
unit's ls lists them for root), and the dry run must send only commands that read. Then the commands the check must
refuse: the two of the 2026-12-07 slot cleanup and others outside our folders. Then the cable pulled out in
the middle, and last the personal data "Save diagnostic logs" removes from the zip."""
import io
import os
import socket
import sys
import tarfile
import tempfile
import types
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import nbt_aa_installer as m  # noqa: E402

FAILED = []


def check(ok, what):
    print(('ok    ' if ok else 'FAIL  ') + what)
    if not ok:
        FAILED.append(what)


class StandIn(m.Nbt):
    """The head unit as the installer sees it: files written with cat, read back, renamed; ls lists '.' and '..'."""

    def __init__(self, dry_run=False):   # no SSH
        self.log = lambda text: None
        self.root = ''
        self.dry_run = dry_run
        self.files = {}
        self.sent = []

    def execute(self, command, stdin, timeout, check):
        self.sent.append(command)
        words = command.split()
        if command.startswith('cat > '):
            self.files[command[7:-1]] = bytes(stdin)
            return 0, b'', b''
        if command.startswith("cat '"):
            path = command[5:-1]
            return (0, self.files[path], b'') if path in self.files else (1, b'', b'')
        if 'mv ' in command and command.startswith('chmod'):
            tmp, target = command.split("'")[3], command.split("'")[5]
            self.files[target] = self.files.pop(tmp)
            return 0, b'', b''
        if words and words[0] == 'ls' and len(words) == 2:
            folder = command[4:-1]
            names = sorted({p[len(folder) + 1:].split('/')[0] for p in self.files if p.startswith(folder + '/')})
            return 0, ('\n'.join(['.', '..'] + names) + '\n').encode(), b''
        if command.startswith('uname -s'):
            return 0, b'QNX\nx86pc\n6.5.0\n', b''
        if command.startswith('test -d /opt/hmi/ID5') or command.startswith('test -e'):   # no NbtAad; removed
            return 1, b'', b''
        return 0, b'', b''

    def close(self):
        pass


# --- install, uninstall, logs through the check
unit = StandIn()
try:
    m.install(unit, lambda text: None)
    check(True, 'install: every command passed the check (%d sent)' % len(unit.sent))
except m.InstallError as exc:
    check(False, 'install: %s' % exc)
check(unit.files.get(m.UPDATE_DIR + '/request') == b'install auto\n', 'install: auto slot marker written last')
check(unit.files.get(m.UPDATE_DIR + '/slot/version', b'').strip() != b'', 'install: slot version staged')
check(m.UPDATE_DIR + '/slot/libNbtAndroidAutoMain.so' in unit.files, 'install: plugin staged into slot tree')
check(m.UPDATE_DIR + '/slot/libNbtAndroidAutoMain.so' in unit.files and
      not any(k.startswith(m.RT_DIR + '/slot-a/') for k in unit.files),
      'install: service will do the slot swap, not the installer')
for name, call in (('uninstall', lambda u: m.uninstall(u, lambda t: None)),
                   ('logs', lambda u: m.save_logs(u, lambda t: None, os.path.join(tempfile.mkdtemp(), 'l.zip')))):
    unit = StandIn()
    try:
        call(unit)
        check(True, '%s: every command passed the check (%d sent)' % (name, len(unit.sent)))
    except m.InstallError as exc:
        check(False, '%s: %s' % (name, exc))
unit = StandIn()
m.uninstall(unit, lambda text: None)
check(unit.files.get(m.UPDATE_DIR + '/request') == b'uninstall\n',
      'uninstall: queues the uninstall request')


class NoGuard(StandIn):
    """A head unit without the SRM guard, its loader as given: one from before the boot service does not name the
    update folder."""

    def __init__(self, loader):
        StandIn.__init__(self)
        self.files[m.PLUGIN_DIR + '/libNbtAndroidAuto.so'] = loader

    def execute(self, command, stdin, timeout, check):
        if command.startswith('test -f') and m.SRM_GUARD in command:
            self.sent.append(command)
            return 1, b'', b''
        return StandIn.execute(self, command, stdin, timeout, check)


unit = NoGuard(b'\x7fELF\0\0 /var/opt/hmi/data/rw/NbtAndroidAutoUpdate/request \0')
m.uninstall(unit, lambda text: None)
check(unit.files.get(m.UPDATE_DIR + '/request') == b'uninstall\n' and not any(c.startswith('rm -r') for c in unit.sent),
      'uninstall with a loader that has the boot service: queued, nothing removed here')
unit = NoGuard(b'\x7fELF\0\0 /var/opt/hmi/data/rw/NbtAndroidAutoRT/slot \0')
try:
    m.uninstall(unit, lambda text: None)
    check(True, 'uninstall of an old package: every command passed the check (%d sent)' % len(unit.sent))
except m.InstallError as exc:
    check(False, 'uninstall of an old package: %s' % exc)
check(m.UPDATE_DIR + '/request' not in unit.files, 'uninstall of an old package: no request its loader would not read')
check(all(("rm -r '%s'" % d) in unit.sent for d in (m.PLUGIN_DIR, m.RT_DIR)),
      'uninstall of an old package: the plugin folder and the settings folder are removed now')

# --- optional SRM support: bootstrap + staging only with srm=True
unit = StandIn()
try:
    m.install(unit, lambda text: None, srm=True)
    check(True, 'install srm: every command passed the check (%d sent)' % len(unit.sent))
except m.InstallError as exc:
    check(False, 'install srm: %s' % exc)
for path in (m.SRM_CFG, m.SRM_GUARD):
    check(path in unit.files, 'install srm: bootstrap written %s' % path)
    check(m.UPDATE_DIR + '/sys/' + path.rsplit('/', 1)[1] in unit.files,
          'install srm: staged %s' % path.rsplit('/', 1)[1])
check(m.UPDATE_DIR + '/slot/libnbt_aa_hook.so' in unit.files, 'install srm: slot hook staged')
unit = StandIn()
m.install(unit, lambda text: None)
check(not any(c.startswith("cat > '%s" % m.SRM_DIR) for c in unit.sent),
      'install without srm: no global SRM file written')
check(m.UPDATE_DIR + '/slot/libnbt_aa_hook.so' in unit.files,
      'install without srm: slot hook still staged in slot')

# --- USB payload generation: staged tree, bootstrap, request last, SRM only with SRM
manifest = m.load_manifest()
for slot, srm in (('a', False), ('b', True)):
    data = m.build_swip_update(manifest, slot, srm)
    with tarfile.open(fileobj=io.BytesIO(data)) as tar:
        members = tar.getmembers()
        names = [member.name for member in members]
        request = tar.extractfile(members[-1]).read()
    stage_prefix = '/opt/hmi/data/rw/NbtAndroidAutoUpdate/'
    check(members[-1].name.endswith(stage_prefix + 'request') and request == ('install %s\n' % slot).encode(),
          'USB %s/%s: request last = install %s' % (slot, srm, slot))
    check(any(name.endswith(stage_prefix + 'slot/libNbtAndroidAutoMain.so') for name in names),
          'USB %s/%s: slot files staged' % (slot, srm))
    check(any(name.endswith(stage_prefix + 'slot/libnbt_aa_hook.so') for name in names),
          'USB %s/%s: slot hook staged' % (slot, srm))
    sys_files = [name for name in names if '/opt/sys/' in name]
    staged_sys = [name for name in names if stage_prefix + 'sys/' in name]
    check(bool(staged_sys) == srm, 'USB %s/%s: staged SRM files only with SRM' % (slot, srm))
    direct_sys = [name for name in names if '/opt/sys/' in name and stage_prefix not in name]
    check(bool(direct_sys) == srm, 'USB %s/%s: SRM bootstrap only with SRM' % (slot, srm))
    direct_loader = [name for name in names if '/Plugins/NbtAndroidAuto/' in name and stage_prefix not in name]
    check(bool(direct_loader) == (not srm), 'USB %s/%s: loader bootstrap only without SRM' % (slot, srm))
data = m.build_swip_update(manifest, 'auto', False)
with tarfile.open(fileobj=io.BytesIO(data)) as tar:
    members = tar.getmembers()
    request = tar.extractfile(members[-1]).read()
    names = [member.name for member in members]
check(members[-1].name.endswith('/NbtAndroidAutoUpdate/request') and request == b'install auto\n',
      'USB auto slot: request marker install auto')
check(any(name.endswith('/NbtAndroidAutoUpdate/slot/libNbtAndroidAutoMain.so') for name in names),
      'USB auto slot: slot files are staged, not placed directly')
data = m.build_swip_update(manifest, action='uninstall')
with tarfile.open(fileobj=io.BytesIO(data)) as tar:
    members = tar.getmembers()
    names = [name for name in members]
    request = tar.extractfile(members[-1]).read()
check(len(members) == 3 and members[-1].name.endswith('/NbtAndroidAutoUpdate/request') and request == b'uninstall\n',
      'USB uninstall: one request file')
usb_dir = tempfile.mkdtemp()
for action, slot, srm in (('install', None, False), ('install', 'b', True), ('uninstall', None, False)):
    written = m.write_usb_update(usb_dir, manifest, slot=slot, srm=srm, action=action, log=lambda text: None)
    check(written.is_file() and written.name == 'UPD12345.BIN',
          'write_usb_update (%s, slot=%s, srm=%s) writes UPD12345.BIN' % (action, slot, srm))

# --- the dry run sends only what reads
unit = StandIn(dry_run=True)
m.install(unit, lambda text: None)
changing = [c for c in unit.sent if not m.reads_only(c)]
check(not changing and unit.sent, 'dry run: %d commands sent, all reading; nothing changing: %s'
      % (len(unit.sent), changing))
check(m.UPDATE_DIR + '/request' not in unit.files, 'dry run: nothing written')

# --- refused
S = m.RT_DIR + '/slot-a'
for command in ["rm -rf '%s/.'" % S, "rm -rf '%s/..'" % S, "rm -rf '%s/../..'" % S, 'rm -rf /var/opt/hmi/data/rw',
                "rm -f '/opt/sys/bin/HmiMain3D'", 'cd /tmp && rm -f x', "rm -f '%s/'*.log" % S, 'rm -rf $R',
                'slay natp', 'slay -f -Q -s TERM io-nme', "echo x > '/etc/passwd'",
                "mv '%s/a' '/opt/sys/a'" % m.RT_DIR, "cd '%s' && rm -f '../Plugins'" % m.RT_DIR, 'rm -rf .',
                "touch '/var/opt/hmi/data/rw/NbtAndroidAutoRTx'", "chmod 777 /", "mkdir -p '%s/../x'" % m.RT_DIR,
                "rm -rf '%s'" % m.SRM_DIR, "rm -f '%s/other'" % m.SRM_DIR,
                "cat > '%s/other.tmp'" % m.SRM_DIR, "rm -f '%s/nbt-aa-slotx'" % '/fs/ram3',
                "rm -rf '%sx'" % m.UPDATE_DIR]:
    problem = m.refused(command)
    check(problem is not None, 'refused %-60s %s' % (command, problem))
# got through before 2026-12-11: programs not looked at, a name from ls with a quote in it (the slot cleanup), operators
# shlex returns as one run or that were quoted, command substitution, slay of a second name, a cd that did not hold
for command in ['reboot', 'dd if=/dev/zero of=/dev/hd0', "rm -rf '%s/x';reboot;'y'" % S,
                "(cd '%s');rm -rf /opt" % m.RT_DIR, 'true&&(rm -rf /opt)', 'echo x >| /etc/passwd',
                'echo x &> /etc/passwd', 'echo x >&/etc/passwd', 'cat "$(rm -rf /opt)"', 'test -e "`reboot`"',
                "rm -rf '%s/x' '&&' cat /opt" % S, 'slay natp native_service', 'slay -f -Q -s TERM natp native_service',
                'qdbc -dmme "DELETE FROM slots"', 'qdbc -dmme "SELECT 1; DELETE FROM slots"',
                'qdbc -dmme -f x.sql', 'qdbc -dother "SELECT 1"', 'qdbc -dmme "SELECT 1" "DELETE FROM slots"',
                'aps modify -b 50 interaction', 'aps create -b 10 x', 'aps', 'aps show -v; aps modify -b 50 interaction',
                "cd '%s' && A=b; rm -f 'x'" % m.RT_DIR,
                "cd '%s' || rm -f 'x'" % m.RT_DIR, "(cd '%s') && rm -f 'x'" % m.RT_DIR, "cd '%s'; rm -f 'x'" % m.RT_DIR]:
    problem = m.refused(command)
    check(problem is not None, 'refused %-60s %s' % (command, problem))
for command in ["rm -rf '%s/old'" % S, "rm -f '%s/unproven'" % m.SLOT_LINK, "rm -r '%s'" % m.PLUGIN_DIR,
                'slay -f -Q -s TERM native_service', "cd '%s' && rm -f 'boot.sh' 'VERSION'" % m.RT_DIR,
                "test -f '%s/vid.dpi' || echo 100 > '%s/vid.dpi'" % (m.RT_DIR, m.RT_DIR),
                "cksum '%s/boot.sh' 2>/dev/null" % S, "cd '%s' && rm -f 'a' && rm -f 'b'" % m.RT_DIR,
                'uname -a; pidin 2>&1 | grep -e native_service', 'pidin ttimes; aps show -v', "cat '%s/logs/a$(b)`c`'" % m.RT_DIR,
                "rm -f '%s'" % m.SRM_CFG, "cat > '%s.tmp'" % m.SRM_GUARD,
                "chmod 644 '%s.tmp' && mv '%s.tmp' '%s'" % ((m.SRM_GUARD,) * 3),
                "rm -f '%s' '%s'" % (m.SRM_MARK, m.SRM_LOG),
                "rm -f '%s'" % m.SRM_HOOK_LEGACY,
                "rm -r '%s'" % m.UPDATE_DIR, "mkdir -p '%s/slot'" % m.UPDATE_DIR,
                "cat > '%s/request'" % m.UPDATE_DIR]:
    check(m.refused(command) is None, 'allowed %s' % command)

# --- the cable pulled out: one message that says what to do, whatever paramiko raises
LOST = m.tr('lost').split('%s')[1]
if m.paramiko is None:   # as in CI, where this runs before paramiko is installed
    m.paramiko = types.SimpleNamespace(SSHException=type('SSHException', (Exception,), {}))


def lost(call, unit):
    """(the message, what was logged) of an action that must end with an InstallError"""
    said = []
    try:
        call(unit, said.append)
    except m.InstallError as exc:
        return str(exc), said
    except Exception as exc:
        return 'not translated: %r' % exc, said
    return 'no error', said


def save(unit, log):
    m.save_logs(unit, log, os.path.join(tempfile.mkdtemp(), 'l.zip'))


for error in (socket.timeout(), EOFError(), OSError('Socket is closed'), m.paramiko.SSHException('SSH session not active')):
    unit = StandIn()

    def cut(command, *rest, error=error, run=unit.execute):
        if command.startswith('cat > '):
            raise error
        return run(command, *rest)
    unit.execute = cut
    message, _ = lost(m.install, unit)
    check(LOST in message and '()' not in message, 'cut off, %r: %s' % (error, message))


class Cut:
    """paramiko's client, transport and channel of a connection that ends during a command: no exit status (-1)"""
    closed = eof_received = True
    active = False

    def recv_ready(self):
        return False

    def exit_status_ready(self):
        return True

    def recv_exit_status(self):
        return -1

    def is_active(self):
        return self.active

    def get_transport(self):
        return self

    def open_session(self, timeout):
        return self

    def nothing(self, *args):
        pass
    recv_stderr_ready = recv_ready
    settimeout = exec_command = shutdown_write = join = close = nothing


# the last command cut off, sent with check=False: said "removed" / "saved" before
for name, call, last, done in (('uninstall', m.uninstall, 'chmod 644', m.tr('done_uninstall')),
                               ('logs', save, 'sloginfo', 'files saved')):
    unit = StandIn()
    unit.client = Cut()
    unit.execute = lambda command, *rest, unit=unit, last=last: (m.Nbt if command.startswith(last) else StandIn).execute(
        unit, command, *rest)
    message, said = lost(call, unit)
    check(LOST in message and not any(done in line for line in said), '%s, last command cut off: %s' % (name, message))
unit = StandIn()
unit.client = Cut()
unit.client.active = True
check(m.Nbt.execute(unit, 'true', b'', 1, False)[0] == -1, 'a program killed by a signal is no lost connection')

# --- personal data in the saved zip: the logs' lines (made-up values) and what is left of them
for before, after in [
        ("[NAV] msg 0x8006 status=1 type=5 angle=-1 dist=120m '120' road='Rue de l'\u00c9glise'\n",
         "[NAV] msg 0x8006 status=1 type=5 angle=-1 dist=120m '120' road='<15 letters>'\n"),
        ("  812.345 [cluster] big arrow: type 5 (120 m), next: type 7 'Hauptstrasse'\r\n",
         "  812.345 [cluster] big arrow: type 5 (120 m), next: type 7 '<12 letters>'\r\n"),
        ('AA_WIFI_LINK_UP ssid="My "home" net" ch=36 ip=192.168.7.2',
         'AA_WIFI_LINK_UP ssid="<removed>" ch=36 ip=192.168.7.2'),
        ('AA_WIFI_PHONE_JOINED mac=a4:75:b9:01:02:03', 'AA_WIFI_PHONE_JOINED mac=a4:75:b9:xx:xx:xx'),
        ('wifi: access point "BMW 12345" up on channel 36, BSSID 02:11:22:33:44:55, WPA2-PSK (CCMP)',
         'wifi: access point "<removed>" up on channel 36, BSSID 02:11:22:xx:xx:xx, WPA2-PSK (CCMP)'),
        ('wifi: "car", channel 36, country DE (/x/wifi.conf)',
         'wifi: "<removed>", channel 36, country DE (/x/wifi.conf)'),
        ('wireless: Wi-Fi "car" (02:11:22:33:44:55), channel 36, our address fe80::11:22ff:fe33:4455; head unit',
         'wireless: Wi-Fi "<removed>" (02:11:22:xx:xx:xx), channel 36, our address fe80::<removed>; head unit'),
        ('mdns: re-announced "BMW 12345" (192.168.7.1:7000)', 'mdns: re-announced "<removed>" (192.168.7.1:7000)'),
        ('btstack: local name BMW 12345 set', 'btstack: local name BMW xxxxx set'),
        ('hostapd: wpa_passphrase=abcd1234', 'hostapd: wpa_passphrase=<removed>'),
        ('{ deviceID: "A4:75:B9:01:02:03", name: "Ana "A" B", model: "iPhone16,1" }',
         '{ deviceID: "A4:75:B9:xx:xx:xx", name: "<removed>", model: "iPhone16,1" }'),
        ('airplay: iPhone "Ana\u2019s phone" (iPhone16,1, 23A1)', 'airplay: iPhone "<removed>" (iPhone16,1, 23A1)'),
        ('[Cluster] recent calls (opened), list 0A: Ana | 0612345678; focus 1',
         '[Cluster] recent calls (opened), list 0A: <removed>; focus 1'),
        ('[Cluster] push on "dial 0612345678" (recent calls)', '[Cluster] push on "dial <removed>" (recent calls)'),
        ('[Cluster] to the iPhone: dial 0612345678', '[Cluster] to the iPhone: dial <removed>'),
        ('airplay: showUI tel:0612345678', 'airplay: showUI tel:<removed>'),
        ('call from +33612345678', 'call from <number removed>'),
        ('pair: record from the state directory (HostID 1A2B-3C)',
         'pair: record from the state directory (HostID <removed>)'),
        ('airplay: identity 1a2b-3c, key 0123456789abcdef...', 'airplay: identity <removed>'),
        ('airplay: pair-verify done: iPhone 1A2B-3C, control', 'airplay: pair-verify done: iPhone <removed>, control'),
        ('usb serial number: R5CX1234', 'usb serial number: <removed>'),
        ('pos lat=48.858370 lon=2.294481', 'pos lat=<removed> lon=<removed>'),
        ('$GPRMC,120000,A,4851.5022,N,00217.6689,E', '$GPRMC,<removed>'),
        ('VIN TEST0000000000001 read', 'VIN <VIN removed> read')]:
    out = m.scrub(before.encode())[0].decode()
    check(out == after, 'removed from %s%s' % (ascii(before.strip()), '' if out == after else ': ' + ascii(out)))
# what a report needs stays: times, versions, ids, hex dumps, BMW's part names, an empty street
for line in ["[NAV] msg 0x8006 status=1 type=5 angle=-1 dist=120m '120' road=''",
             '12345.678 0142->2020 CA/00 fkt=C03 len=6: a4 75 b9 01 02 03', 'version 2026.12.21-5901f8ab+CLEAN (slot-a)',
             '10:20:30 state=running kind=android', 'NBT_O16255A', '_ZN14CDSIConnection3addER10CDSIClient',
             'BMW NAVIG', 'ip=192.168.7.2', 'wifi: a passphrase was made',
             '[Cluster] track (new), list 0B: a song; focus 0', 'cksum 4294967295 1186884', 'dr: 0.0123456 m per tick']:
    check(m.scrub(line.encode()) == (line.encode(), {}), 'kept    %s' % line)
unit = StandIn()
unit.files = {m.RT_DIR + '/logs/capture-last.log': b"\0\0\0\0\0\0[NAV] msg 0x8006 dist=120m '120' road='Rue Fictive'\n",
              m.NATIVE_DIR + '/native.log': b'ok\n',
              m.NATIVE_DIR + '/capture-3.log': b'AA_WIFI_PHONE_JOINED mac=a4:75:b9:01:02:03\n'}
run = unit.execute
unit.execute = lambda c, *a: (0, b'BMW 12345', b'') if c.startswith(('sloginfo', 'uname -a', 'tail', 'LD_LIB')) else run(c, *a)
target, said = os.path.join(tempfile.mkdtemp(), 'l.zip'), []
m.save_logs(unit, said.append, target)
with zipfile.ZipFile(target) as archive:
    files = {name: archive.read(name) for name in archive.namelist()}
check(not [n for n, d in files.items() if b'Fictive' in d or b'01:02:03' in d or b'12345' in d],
      'zip: removed from every file')
check(files[m.NATIVE_DIR[1:] + '/native.log'] == b'ok\n', 'zip: a file without personal data is unchanged')
privacy = files['privacy.txt'].decode()
check(m.RT_DIR[1:] + '/logs/capture-last.log: street name x1' in privacy and 'native.log' not in privacy,
      'zip: privacy.txt names the changed files')
check(m.tr('privacy_done') % 6 in said, 'zip: the window says how many places')

print('FAILED: %d' % len(FAILED) if FAILED else 'all passed')
sys.exit(1 if FAILED else 0)
