# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Valentin Radu
"""The installer's safety net (user 2026-12-07): python installer/test_installer_guard.py

A stand-in head unit (no SSH) runs the real install, uninstall and "Save diagnostic logs" with the payload in
installer/payload: every command they send must pass the check, the slot cleanup must not see '.' and '..' (the head
unit's ls lists them for root), and the dry run must send only commands that read. Then the commands the check must
refuse: the two of the 2026-12-07 slot cleanup and others outside our folders."""
import io
import os
import sys
import tarfile
import tempfile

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
                "cd '%s' && A=b; rm -f 'x'" % m.RT_DIR,
                "cd '%s' || rm -f 'x'" % m.RT_DIR, "(cd '%s') && rm -f 'x'" % m.RT_DIR, "cd '%s'; rm -f 'x'" % m.RT_DIR]:
    problem = m.refused(command)
    check(problem is not None, 'refused %-60s %s' % (command, problem))
for command in ["rm -rf '%s/old'" % S, "rm -f '%s/unproven'" % m.SLOT_LINK, "rm -r '%s'" % m.PLUGIN_DIR,
                'slay -f -Q -s TERM native_service', "cd '%s' && rm -f 'boot.sh' 'VERSION'" % m.RT_DIR,
                "test -f '%s/vid.dpi' || echo 100 > '%s/vid.dpi'" % (m.RT_DIR, m.RT_DIR),
                "cksum '%s/boot.sh' 2>/dev/null" % S, "cd '%s' && rm -f 'a' && rm -f 'b'" % m.RT_DIR,
                'uname -a; pidin 2>&1 | grep -e native_service', "cat '%s/logs/a$(b)`c`'" % m.RT_DIR,
                "rm -f '%s'" % m.SRM_CFG, "cat > '%s.tmp'" % m.SRM_GUARD,
                "chmod 644 '%s.tmp' && mv '%s.tmp' '%s'" % ((m.SRM_GUARD,) * 3),
                "rm -f '%s' '%s'" % (m.SRM_MARK, m.SRM_LOG),
                "rm -f '%s'" % m.SRM_HOOK_LEGACY,
                "rm -r '%s'" % m.UPDATE_DIR, "mkdir -p '%s/slot'" % m.UPDATE_DIR,
                "cat > '%s/request'" % m.UPDATE_DIR]:
    check(m.refused(command) is None, 'allowed %s' % command)

print('FAILED: %d' % len(FAILED) if FAILED else 'all passed')
sys.exit(1 if FAILED else 0)
