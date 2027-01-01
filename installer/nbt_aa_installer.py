#!/usr/bin/env python3
"""NBT Android Auto installer.

Installs the Android Auto package (service + iDrive's "CarPlay / Android Auto" page, opened by holding BACK) on a
BMW NBT head unit either over SSH or by writing a generated USB SWIP update file (for a slot A/B, optionally with
SRM support). In SSH mode the user enters the root password; nothing is stored on the computer. In USB mode the
installer builds the SWIP tar from its bundled payload and writes it to a USB drive or folder; the SWIP extractor on
the head unit writes it to /var. The window and the command line both go through perform().

What it changes on the head unit (and nothing else):
  /var/opt/hmi/data/rw/NbtAndroidAutoRT/        settings, vid.dpi, logs/, snapshots/, the slot file, and the
                                                two slots slot-a/ and slot-b/: each a complete version (the real
                                                plugin, its XML and texts, boot.sh, the programs, the certificates)
  /var/opt/hmi/data/rw/Plugins/NbtAndroidAuto/  the loader libNbtAndroidAuto.so and the manifest: iDrive loads the
                                                loader, which loads the plugin of a slot (src/idrive/aa_loader.c)
Installs and uninstalls are staged under /var/opt/hmi/data/rw/NbtAndroidAutoUpdate/ with a request file
(`install a|b` or `uninstall`), applied on the next start by the shared boot service (src/srm/aa_service.h):
the SRM guard in SRM mode, or the normal loader libNbtAndroidAuto.so in coded mode. The service swaps the whole
chosen slot (the other stays as fallback), swaps Plugins/NbtAndroidAuto, and moves shared files into place.
Uninstall is a request too: the service removes the SRM files, plugin folders and staging before the plugin loads.
The slot's "unproven"/"proven" 2-minute proof then works as before. Every SSH file is written as <name>.tmp, read
back and compared, and renamed; USB updates are written atomically with SHA-256 read-back.

GUI:  python3 nbt_aa_installer.py
CLI:  python3 nbt_aa_installer.py --cli install|uninstall|logs|reboot [--method ssh|usb] [--host 169.254.199.99]
          [--slot a|b] [--srm] [--drive E:|folder] [--format] [--dry-run]
Needs: Python 3.8+ with tkinter (GUI) and paramiko (pip install paramiko) for SSH mode. The release builds bundle both.
"""
import argparse
import ctypes
import getpass
import hashlib
import io
import json
import locale
import os
import posixpath
import queue
import re
import shlex
import shutil
import socket
import struct
import subprocess
import sys
import tarfile
import threading
import time
import zipfile
from pathlib import Path

try:
    import paramiko
except ImportError:  # shown nicely by the GUI / CLI below
    paramiko = None

try:
    import nbt_ssh_unlock as ssh   # the ENET SSH open/close (GPL-3.0, ported from myNBT-iD4-Apps); stdlib only
except ImportError:
    try:                            # isolated mode (-I) drops the script's own folder from sys.path: add it back
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import nbt_ssh_unlock as ssh
    except Exception:
        ssh = None

APP_NAME = 'NBT Android Auto Installer'
DEFAULT_HOST = '169.254.199.99'
RT_DIR = '/var/opt/hmi/data/rw/NbtAndroidAutoRT'
PLUGIN_DIR = '/var/opt/hmi/data/rw/Plugins/NbtAndroidAuto'
SLOT_FILE = RT_DIR + '/slot'                    # "a" / "b": the slot the loader starts
SLOT_INFO = '/fs/ram3/nbt-aa-slot-info'         # the loader, this boot: running=a|b|none|disabled
SLOT_LINK = '/fs/ram3/nbt-aa-slot'              # the loader's link to the running slot
NATIVE_DIR = '/fs/ram3/nbt-aa-native'           # native_service's folder in RAM: its programs' logs of this boot
SLOT_MARK = 'unproven'
SLOT_PROVEN = 'proven'                          # the plugin, after the slot's first 2 minutes: no mark from then on
SRM_DIR = '/var/opt/sys'
SRM_CFG = SRM_DIR + '/srm.cfg'
SRM_GUARD = SRM_DIR + '/libnbt_aa_guard.so'
SRM_FILES = (SRM_GUARD, SRM_CFG)                # global; the hook lives in each slot (slot-<x>/libnbt_aa_hook.so)
SRM_HOOK_LEGACY = SRM_DIR + '/libnbt_aa_hook.so'  # old global location, removed if still present
SRM_MARK = '/fs/ram3/nbt-aa-srm'                # the guard's marker of this boot, in RAM
SRM_LOG = '/dev/shmem/nbt-aa-srm-hook.log'      # the hook's fallback log, in RAM
UPDATE_DIR = '/var/opt/hmi/data/rw/NbtAndroidAutoUpdate'   # staged package + request for the boot service
USB_BIN = 'UPD12345.BIN'                        # BMW NBT Settings > Software update looks for UPD*.BIN
USB_BIN_LEGACY = ('NBT_AACP.BIN', 'NBT_AACP_SRM.BIN', 'NBT_AACP_UNINSTALL.BIN')
SWIP_PREFIX = 'SWIP_000014AF_002_255_077.xml'
SWIP_IDENT = '423/114'
SWIP_LINK_TARGET = '/var'
SWIP_MTIME = 1735689600  # 2025-01-01 00:00:00 UTC, as UPD12345.BIN
DRIVE_REMOVABLE = 2
FAT32 = 'FAT32'

# --------------------------------------------------------------------------------------------------------------------
# The safety net (user 2026-12-07, after the slot cleanup ran rm -rf on <slot>/. and <slot>/..): every command is
# checked before it is sent. A command that changes files may name only paths inside our two folders (and the
# loader's two RAM files); no '.' or '..' in a path, no wildcards, no variables, a relative path only after a cd into
# our folders; slay only for our own programs. Anything else is refused and nothing of that command reaches the head
# unit. The dry run (--dry-run) sends only the commands that read (READS) and prints the others.
# Also refused (2026-12-11; each of these got through before, test_installer_guard.py): a program the installer does
# not run (reboot, dd, ... were not looked at, only the programs in CHANGES and slay were), a command substitution
# (` or $( outside single quotes), a quoted operator ('&&' is a word to the shell, a separator to shlex: it hid
# "rm -rf '<ours>/x' '&&' cat /opt" as cat), an operator shlex returns as one run (');' and '&&(' hid the rm after them
# among the words before them; '>|' and '&>' write to a file), a slay naming any program not ours (only the last name
# was looked at); a cd counts only for what follows it with && (cd x || rm y, (cd x); rm y run rm elsewhere).
CHANGES = {'rm', 'rmdir', 'mv', 'cp', 'touch', 'mkdir', 'chmod', 'ln'}
READS = {'uname', 'test', 'ls', 'cksum', 'cat', 'pidin', 'grep', 'sed', 'true', 'sloginfo', 'tail', 'qdbc', 'aps'}
OTHERS = {'cd', 'echo', 'slay'}                 # the only other programs the installer runs (checked below)
OUR_PROGRAMS = {'native_service', 'nbt_cluster', 'nbt_remote'}
SEPARATORS = {'&&', '||', ';', '(', ')', '|', '&'}
OPERATOR_CHARS = '();<>|&'                      # shlex's punctuation_chars


def simple_commands(command):
    """[(words, redirect targets, the separator after it)] of a shell command line, split at && || ; ( ) | &.
    ValueError for an operator the check does not know."""
    lex = shlex.shlex(command, posix=True, punctuation_chars=True)
    lex.whitespace_split = True
    result, words, targets, redirect = [], [], [], None
    for token in list(lex) + [';']:
        if token in SEPARATORS:
            if words or targets:
                while words and '=' in words[0] and not words[0].startswith('/'):
                    words = words[1:]              # VAR=value before the program
                result.append((words, targets, token))
            words, targets = [], []
        elif token in ('>', '>>', '>&'):
            redirect = token
        elif redirect:
            if not (redirect == '>&' and (token.isdigit() or token == '-')):   # 2>&1: a descriptor, no file
                targets.append(token)
            redirect = None
        elif token and all(c in OPERATOR_CHARS for c in token):
            raise ValueError('a shell operator the check does not follow: %s' % token)
        else:
            words.append(token)
    return result


def live_syntax(command):
    """A command substitution (` or $( outside single quotes) or a quoted operator in command, or None."""
    state, start, i = None, 0, 0
    while i < len(command):
        c = command[i]
        if state != "'" and c == '\\':
            i += 2
            continue
        if state != "'" and (c == '`' or command.startswith('$(', i)):
            return 'a command substitution'
        if c in '\'"' and state in (None, c):
            if state and command[start:i] and all(p in OPERATOR_CHARS for p in command[start:i]):
                return 'a quoted shell operator: %s' % command[start - 1:i + 1]
            state, start = (None if state else c), i + 1
        i += 1
    return None


def refused(command, root=''):
    """Why command must not be sent, or None."""
    allowed = [RT_DIR, PLUGIN_DIR, UPDATE_DIR, SLOT_LINK, SLOT_INFO] + (
        [root + RT_DIR, root + PLUGIN_DIR, root + UPDATE_DIR] if root else [])
    allowed_files = set()
    for path in SRM_FILES + (SRM_HOOK_LEGACY, SRM_MARK, SRM_LOG):
        for prefix in (('', root) if root else ('',)):
            allowed_files.add(prefix + path)
            allowed_files.add(prefix + path + '.tmp')
    problem = live_syntax(command)
    if problem:
        return problem
    try:
        commands = simple_commands(command)
    except ValueError as exc:
        return 'cannot read the command (%s)' % exc
    cwd = None

    def outside(path):
        if any(c in path for c in '*?[$`~'):
            return 'a wildcard or variable in %s' % path
        if not path.startswith('/'):
            if cwd is None:
                return 'a relative path without a cd into our folders: %s' % path
            path = cwd + '/' + path
        if any(part in ('.', '..') for part in path.split('/')):
            return "'.' or '..' in %s" % path
        path = posixpath.normpath(path)
        if path in allowed_files:
            return None
        if not any(path == a or path.startswith(a + '/') for a in allowed):
            return 'outside our folders: %s' % path
        return None

    last = '&&'
    for words, targets, after in commands:
        if last != '&&':
            cwd = None                             # a cd holds only for what follows it with &&
        last = after
        for target in targets:
            if target == '/dev/null':
                continue
            problem = outside(target)
            if problem:
                return 'writes ' + problem
        if not words:
            continue
        verb, args = posixpath.basename(words[0]), [w for w in words[1:] if not w.startswith('-')]
        if verb not in CHANGES | READS | OTHERS:
            return 'a program the installer does not run: %s' % verb
        if verb == 'qdbc' and not (words[1:2] == ['-dmme'] and len(words) == 3 and words[2].startswith('SELECT ')
                                   and ';' not in words[2]):
            return 'not one SELECT on the media database: %s' % ' '.join(words)
        if verb == 'aps' and words[1:] != ['show', '-v']:
            return 'aps is only for showing: %s' % ' '.join(words)
        if verb == 'cd':
            problem = outside(args[0]) if args else 'cd without a folder'
            if problem:
                return problem
            cwd = posixpath.normpath(args[0] if args[0].startswith('/') else (cwd or '') + '/' + args[0])
        elif verb in CHANGES:
            if verb == 'chmod':
                args = args[1:]                    # the mode
            if not args:
                return '%s without a path' % verb
            for arg in args:
                if arg == '2':                     # the 2 of 2>/dev/null
                    continue
                problem = outside(arg)
                if problem:
                    return '%s: %s' % (verb, problem)
        elif verb == 'slay':
            names = [w for i, w in enumerate(words[1:], 1) if not w.startswith('-') and words[i - 1] != '-s']
            if not names or any(n not in OUR_PROGRAMS for n in names):
                return 'slay of a program that is not ours: %s' % ' '.join(words)
    return None


def reads_only(command):
    """True when every part of command only reads (the dry run sends these)."""
    try:
        commands = simple_commands(command)
    except ValueError:
        return False
    for words, targets, _ in commands:
        if any(t not in ('/dev/null',) for t in targets):
            return False
        if words and posixpath.basename(words[0]) not in READS:
            return False
    return True


def payload_dir():
    base = Path(getattr(sys, '_MEIPASS', Path(__file__).resolve().parent))
    return base / 'payload'


# --------------------------------------------------------------------------------------------------------------------
# texts
def _is_german():
    names = [os.environ.get(k, '') for k in ('LC_ALL', 'LC_MESSAGES', 'LANG')]
    try:
        names.append(locale.getlocale()[0] or '')
    except ValueError:
        pass
    if sys.platform == 'win32':
        try:
            if ctypes.windll.kernel32.GetUserDefaultUILanguage() & 0x3ff == 0x07:
                return True
        except Exception:
            pass
    return any(n.lower().startswith(('de', 'german')) for n in names)


GERMAN = _is_german()
T = {
    'intro_usb': ('USB-Stick einstecken und "USB-Update schreiben" klicken. SSH ist dafuer nicht noetig.',
                  'Plug in a USB stick and click "Write USB update". This way needs no SSH.'),
    'intro_ssh': ('ENET-Kabel an den Laptop, Zuendung an, SSH oeffnen, wenn es geschlossen ist, und das root-Passwort eingeben.',
                  'Plug the ENET cable into the laptop, ignition on, open SSH if it is closed, and enter the root password.'),
    'method_usb': ('USB-Stick', 'USB stick'),
    'method_ssh': ('Netzwerkkabel (SSH)', 'Network cable (SSH)'),
    'drive': ('USB-Stick oder Ordner', 'USB drive or folder'),
    'browse': ('Durchsuchen ...', 'Browse ...'),
    'host': ('IP-Adresse des NBT', 'NBT IP address'),
    'password': ('Passwort', 'Password'),
    'slot': ('Slot', 'Slot'),
    'slot_auto': ('der nicht laufende (Standard)', 'the one not running (default)'),
    'port': ('Port', 'Port'),
    'port_auto': ('automatisch', 'automatic'),
    'user': ('Benutzer', 'User'),
    'srm': ('Mit SRM installieren (ohne REMOTE_HMI-Codierung)', 'Install with SRM (without REMOTE_HMI coding)'),
    'more': ('Erweitert', 'Advanced'),
    'usb_write': ('USB-Update schreiben', 'Write USB update'),
    'install': ('Installieren / Aktualisieren', 'Install / Update'),
    'uninstall': ('Deinstallieren', 'Uninstall'),
    'logs': ('Diagnose-Logs speichern', 'Save diagnostic logs'),
    'reboot': ('Head Unit neu starten', 'Reboot head unit'),
    'ssh_check': ('SSH pruefen', 'Check SSH'),
    'ssh_open': ('SSH freischalten', 'Open SSH'),
    'ssh_close': ('SSH schliessen', 'Close SSH'),
    'confirm_ssh_open': ('SSH am NBT ueber ENET freischalten? Der urspruengliche Zustand wird vorher auf diesem PC '
                         'gespeichert. Nur ein original verriegeltes Geraet wird veraendert.',
                         'Open SSH on the NBT over ENET? The original state is saved on this PC first. Only an '
                         'original, locked unit is changed.'),
    'confirm_ssh_close': ('SSH am NBT wieder schliessen und den urspruenglichen Zustand wiederherstellen?',
                          'Close SSH on the NBT again and restore the original state?'),
    'car': ('Auto', 'Car'),
    'checking': ('wird geprueft ...', 'checking ...'),
    'car_found': ('verbunden', 'connected'),
    'car_none': ('nicht gefunden. ENET-Kabel eingesteckt, Zuendung an?', 'not found. ENET cable plugged in, ignition on?'),
    'car_log': ('Auto verbunden: Gateway %s, Head Unit %s, SSH %s (%s)', 'Car connected: gateway %s, head unit %s, SSH %s (%s)'),
    'open': ('offen', 'open'),
    'closed': ('geschlossen', 'closed'),
    'unknown': ('nicht bekannt', 'not known'),
    'need_ssh': ('SSH ist geschlossen. Zuerst auf "SSH freischalten" klicken.', 'SSH is closed. Click "Open SSH" first.'),
    'need_password': ('Zuerst das root-Passwort der Head Unit eingeben.', 'Enter the head unit\'s root password first.'),
    'details': ('Protokoll zeigen', 'Show log'),
    'ssh_state': ('SSH ist %s auf %s (Debug %s, Port 22 %s). Einheit: %s.', 'SSH is %s on %s (debug %s, port 22 %s). Unit: %s.'),
    'ssh_open_ok': ('SSH ist offen auf %s. Jetzt das root-Passwort eingeben und installieren.',
                    'SSH is open on %s. Now enter the root password and install.'),
    'ssh_open_already': ('SSH antwortet bereits auf %s; nichts gesendet.', 'SSH already answers on %s; nothing sent.'),
    'ssh_close_ok': ('SSH ist geschlossen auf %s (Port 22 abgewiesen).', 'SSH is closed on %s (port 22 refused).'),
    'ssh_saved': ('Urspruenglicher Zustand gespeichert: %s', 'Original state saved: %s'),
    'ssh_no_module': ('Das SSH-Modul (nbt_ssh_unlock.py) fehlt neben dem Installer.',
                      'The SSH module (nbt_ssh_unlock.py) is missing next to the installer.'),
    'confirm_format': ('%s\n\nDer Stick ist nicht FAT32, das braucht die Head Unit. Jetzt formatieren? ALLE Daten darauf '
                       'werden geloescht.',
                       '%s\n\nThis stick is not FAT32, which the head unit needs. Format it now? ALL DATA on it will be '
                       'erased.'),
    'confirm_uninstall': ('Android Auto wirklich vom NBT entfernen?', 'Really remove Android Auto from the NBT?'),
    'confirm_reboot': ('Head Unit jetzt neu starten? Das ENET-Kabel muss stecken und die Zuendung an sein. Nicht, solange '
                       'das Feld auf dem Bildschirm seine 2 Minuten herunterzaehlt.',
                       'Restart the head unit now? It needs the ENET cable and the ignition on. Not while the box on its '
                       'screen is counting down the 2 minutes.'),
    'ask_reboot': ('Fertig. Head Unit jetzt neu starten?', 'Done. Restart the head unit now?'),
    'ask_reboot_install': ('Fertig. Head Unit jetzt neu starten?\n\nDer Neustart wechselt auch auf den Slot mit der neuen Version.',
                           'Done. Restart the head unit now?\n\nThe restart also switches to the slot with the new version.'),
    'done_install': ('Fertig. Jetzt die Head Unit neu starten: Knopf "Head Unit neu starten", oder Auto abschliessen und '
                     'warten, bis der Start/Stop-Knopf dunkel ist (10 bis 30 Minuten). Der Neustart wechselt auf den Slot '
                     'mit der neuen Version. Danach die Zuendung 2 Minuten anlassen. BACK gedrueckt halten oeffnet CarPlay / Android Auto.',
                     'Done. Now restart the head unit: the "Reboot head unit" button, or lock the car and wait until the '
                     'Start/Stop button is dark (10 to 30 minutes). The restart switches to the slot with the new version. '
                     'Then leave the ignition on for 2 minutes. Hold BACK to open CarPlay / Android Auto.'),
    'done_uninstall': ('Deinstallation vorgemerkt. Nach dem naechsten iDrive-Neustart ist alles weg.',
                       'Uninstall queued. Everything is gone after the next iDrive restart.'),
    'done_uninstall_now': ('Entfernt. Jetzt das iDrive neu starten.', 'Removed. Now restart iDrive.'),
    'usb_done': ('Fertig. Im Auto:\n'
                 '  1. Stick einstecken, MENU > Einstellungen > Software-Update. Die Fehlermeldung danach ist normal.\n'
                 '  2. Stick abziehen und die Head Unit neu starten: Auto abschliessen und warten, bis der Start/Stop-Knopf '
                 'dunkel ist (10 bis 30 Minuten), oder mit ENET-Kabel der Knopf "Head Unit neu starten" hier.\n'
                 '  3. Zuendung an und 2 Minuten anlassen.',
                 'Done. In the car:\n'
                 '  1. Plug in the stick, MENU > Settings > Software update. The error message after it is normal.\n'
                 '  2. Take the stick out and restart the head unit: lock the car and wait until the Start/Stop button is '
                 'dark (10 to 30 minutes), or with an ENET cable click "Reboot head unit" here.\n'
                 '  3. Ignition on, and leave it on for 2 minutes.'),
    'usb_need_target': ('Bitte USB-Laufwerk oder Ordner waehlen.', 'Choose a USB drive or folder.'),
    'busy': ('Bitte warten ...', 'Please wait ...'),
    'rebooting': ('Starte die Head Unit neu (nbt_reset) ...', 'Rebooting the head unit (nbt_reset) ...'),
    'reboot_no_bin': ('nbt_reset ist auf der Head Unit noch nicht installiert, versuche direkten Reset ueber ENET ...',
                      'nbt_reset is not installed on the head unit yet, trying direct reset over ENET ...'),
    'gateway_searching': ('Suche das Gateway des Autos (HSFZ) ...', 'Searching for the car\'s gateway (HSFZ) ...'),
    'gateway_found': ('Gateway gefunden: %s', 'Gateway found: %s'),
    'gateway_none': ('Kein Gateway gefunden: ENET-Kabel und Zuendung pruefen und den Installer durch die Windows-Firewall '
                     'lassen.',
                     'No gateway found: check the ENET cable and the ignition, and let the installer through the Windows '
                     'firewall.'),
    'reboot_via_gateway': ('Sende den Reset ueber das Gateway %s (direkt vom Laptop) ...',
                           'Sending the reset through the gateway %s (directly from the laptop) ...'),
    'rebooted': ('Die Head Unit startet neu.', 'The head unit is rebooting.'),
    'no_paramiko': ('Das Python-Paket "paramiko" fehlt: pip install paramiko',
                    'The Python package "paramiko" is missing: pip install paramiko'),
    'error': ('Fehler', 'Error'),
    'lost': ('Die Head Unit antwortet nicht mehr (%s). Kabel und Zuendung pruefen, dann denselben Vorgang noch einmal '
             'starten. Eine nur teilweise installierte Version wird nicht gestartet.',
             'The head unit no longer answers (%s). Check the cable and the ignition, then start the same action again. '
             'A version that is only partly installed is not started.'),
    'slot_staged_auto': ('Paket vorgemerkt (Slot: der nicht laufende); wird beim naechsten Start installiert.',
                         'Update staged (slot not in use); applied on the next start.'),
    'slot_staged': ('Paket fuer Slot %s vorgemerkt; wird beim naechsten Start installiert.',
                    'Update staged for slot %s; applied on the next start.'),
    'logs_pending': ('Achtung: Version %s ist installiert, laeuft aber noch nicht, diese Logs sind von der alten. Erst '
                     'die Head Unit neu starten (Knopf "Head Unit neu starten"), dann die Logs erneut speichern.',
                     'Note: version %s is installed but not running yet, so these logs are of the old one. Reboot the '
                     'head unit first (the "Reboot head unit" button), then save the logs again.'),
    'privacy_done': ('Persoenliche Daten entfernt: %d Stellen, siehe privacy.txt im Zip. Bitte das Zip vor dem '
                     'Veroeffentlichen trotzdem durchsehen.',
                     'Personal data removed: %d places, see privacy.txt in the zip. Please still look through the zip '
                     'before posting it.'),
    'old_payload': ('Das Paket ist von vor den Slots (2026-12-06): mit make_payload.py neu bauen.',
                    'The package is from before the slots (2026-12-06): rebuild it with make_payload.py.'),
    'srm_none': ('Keine SRM-Dateien im Paket: Installer/Payload neu bauen.',
                 'No SRM files in this package: rebuild the installer/payload.'),
    'srm_done': ('SRM-Dateien installiert (Slot-Hook, /var/opt/sys/libnbt_aa_guard.so, srm.cfg)',
                 'SRM files installed (slot hook, /var/opt/sys/libnbt_aa_guard.so, srm.cfg)'),
}


def tr(key):
    return T[key][0 if GERMAN else 1]


class InstallError(Exception):
    pass


# --------------------------------------------------------------------------------------------------------------------
# SSH access (exec channels only: the NBT's sshd has no reliable SFTP)
class Nbt:
    def __init__(self, host, port, user, password=None, key_file=None, log=print, dry_run=False):
        self.log = log
        self.root = ''          # install / uninstall / save_logs set it (a test directory below which they work)
        self.dry_run = dry_run
        self.client = paramiko.SSHClient()
        # Lay users cannot verify host keys; the link is a direct cable to the car. The fingerprint is logged.
        self.client.set_missing_host_key_policy(paramiko.AutoAddPolicy())
        try:
            pkey = paramiko.RSAKey.from_private_key_file(key_file) if key_file else None
            self.client.connect(host, port=port, username=user, password=password, pkey=pkey,
                                disabled_algorithms={'pubkeys': ['rsa-sha2-512', 'rsa-sha2-256']} if pkey else None,
                                look_for_keys=False, allow_agent=False, timeout=20, banner_timeout=60,
                                auth_timeout=60)
        except paramiko.AuthenticationException:
            raise InstallError('Login failed: wrong user or password.' if not GERMAN else
                               'Anmeldung fehlgeschlagen: Benutzer oder Passwort falsch.')
        except paramiko.SSHException as exc:
            if 'host key' in str(exc).lower():
                raise InstallError('The NBT only offers ssh-rsa host keys, which paramiko %s no longer supports. '
                                   'Use paramiko 3.x: pip install "paramiko>=3.4,<4"' % paramiko.__version__)
            raise InstallError('SSH error: %s' % exc)
        except (socket.timeout, EOFError, OSError) as exc:
            raise InstallError(('No connection to %s:%d (%s). Cable, IP address and ignition?' if not GERMAN else
                                'Keine Verbindung zu %s:%d (%s). Kabel, IP-Adresse und Zuendung pruefen.')
                               % (host, port, str(exc) or type(exc).__name__))
        key = self.client.get_transport().get_remote_server_key()
        self.log('SSH %s@%s:%d  host key %s %s' % (user, host, port, key.get_name(),
                                                   hashlib.sha256(key.asbytes()).hexdigest()[:32]))
        self.client.get_transport().set_keepalive(15)

    def close(self):
        self.client.close()

    def run(self, command, stdin=b'', timeout=120, check=True):
        problem = refused(command, self.root)
        if problem:
            raise InstallError('Refused, nothing of it sent to the head unit (%s): %s' % (problem, command))
        if self.dry_run and not reads_only(command):
            self.log('  dry run, not sent: %s' % command)
            return 0, b'', b''
        try:
            return self.execute(command, stdin, timeout, check)
        except (paramiko.SSHException, EOFError, OSError) as exc:
            raise InstallError(tr('lost') % (str(exc) or type(exc).__name__))

    def execute(self, command, stdin, timeout, check):
        """The command over an exec channel (only through run, which checks it first)."""
        channel = self.client.get_transport().open_session(timeout=20)
        channel.settimeout(timeout)
        channel.exec_command(command)
        if stdin:
            view = memoryview(stdin)
            for offset in range(0, len(view), 32768):
                channel.sendall(view[offset:offset + 32768])
        channel.shutdown_write()
        out, err = bytearray(), bytearray()
        deadline = time.monotonic() + timeout
        while True:
            while channel.recv_ready():
                out.extend(channel.recv(65536))
            while channel.recv_stderr_ready():
                err.extend(channel.recv_stderr(65536))
            # done at EOF, not at the exit status: OpenSSH sends that as soon as the command exits, ahead of output
            # still in its buffer (session.c, session_exit_message), so a 1 MB read-back came back short whenever
            # the link was slower than the head unit (against a local OpenSSH behind 100 Mbit: every time)
            if (channel.eof_received or channel.closed) and channel.exit_status_ready() \
                    and not channel.recv_ready() and not channel.recv_stderr_ready():
                break
            if time.monotonic() > deadline:
                channel.close()
                raise socket.timeout('timeout: ' + command)
            time.sleep(0.02)
        code = channel.recv_exit_status()
        channel.close()
        if code == -1:
            # no exit status: the connection may be gone (paramiko closes the channels just before it says so). Also with
            # check=False: uninstall said "removed" and "Save diagnostic logs" "saved" when their last command was cut off
            self.client.get_transport().join(1)
            if not self.client.get_transport().is_active():
                raise EOFError('connection closed')
        if check and code != 0:
            raise InstallError('Command failed (%d): %s\n%s' % (code, command, (err or out).decode('utf-8', 'replace')))
        return code, bytes(out), bytes(err)

    def put(self, data, target, mode):
        """Write data to target atomically: target.tmp, read back, compare, chmod, rename."""
        tmp = target + '.tmp'
        if self.dry_run:
            problem = refused("cat > '%s'" % tmp, self.root)
            if problem:
                raise InstallError('Refused (%s): %s' % (problem, target))
            self.log('  dry run, not written: %s (%d bytes)' % (target, len(data)))
            return
        self.run("cat > '%s'" % tmp, stdin=data)
        _, back, _ = self.run("cat '%s'" % tmp)
        if back != data:
            self.run("rm -f '%s'" % tmp, check=False)
            raise InstallError('Read-back mismatch: %s (%d of %d bytes back)' % (target, len(back), len(data)))
        self.run("chmod %s '%s' && mv '%s' '%s'" % (mode, tmp, tmp, target))


# --------------------------------------------------------------------------------------------------------------------
def _crc_table():
    table = []
    for i in range(256):
        c = i << 24
        for _ in range(8):
            c = ((c << 1) ^ 0x04C11DB7) if c & 0x80000000 else (c << 1)
        table.append(c & 0xFFFFFFFF)
    return table


_CRC_TABLE = _crc_table()


def posix_cksum(data):
    """The POSIX cksum CRC (what `cksum` prints first): CRC-32/CKSUM over the data and its length."""
    crc = 0
    for b in data:
        crc = ((crc << 8) & 0xFFFFFFFF) ^ _CRC_TABLE[((crc >> 24) ^ b) & 0xFF]
    n = len(data)
    while n:
        crc = ((crc << 8) & 0xFFFFFFFF) ^ _CRC_TABLE[((crc >> 24) ^ (n & 0xFF)) & 0xFF]
        n >>= 8
    return (~crc) & 0xFFFFFFFF


def installed_sums(nbt, targets):
    """{target: (crc, size)} of the files already on the head unit, from one `cksum` call. Empty when the head unit has
    no cksum or its output is not the POSIX form: then every file is written, as before."""
    code, out, _ = nbt.run('cksum ' + ' '.join("'%s'" % t for t in targets) + ' 2>/dev/null', check=False)
    sums = {}
    for line in out.decode('utf-8', 'replace').splitlines():
        parts = line.split(None, 2)
        if len(parts) == 3 and parts[0].isdigit() and parts[1].isdigit():
            sums[parts[2]] = (int(parts[0]), int(parts[1]))
    return sums


def load_manifest():
    directory = payload_dir()
    manifest_path = directory / 'manifest.json'
    if not manifest_path.exists():
        raise InstallError('Payload missing: ' + str(manifest_path))
    manifest = json.loads(manifest_path.read_text(encoding='utf-8'))
    for entry in manifest['files']:
        data = (directory / entry['source']).read_bytes()
        if hashlib.sha256(data).hexdigest() != entry['sha256']:
            raise InstallError('Payload damaged: ' + entry['source'])
        entry['data'] = data
    return manifest


# --------------------------------------------------------------------------------------------------------------------
# USB SWIP updates: build the tar from the same payload and write it to a USB drive or folder
def staged_entries(manifest, slot, srm=False):
    """[(path under UPDATE_DIR, mode string, bytes)] for the boot service (slot/plugin/rt/sys)."""
    if slot not in ('a', 'b', 'auto'):
        raise InstallError('Install needs slot A, B or auto.')
    entries = []
    for entry in manifest['files']:
        target, mode, data = entry['target'], entry['mode'], entry['data']
        if target.startswith('{slot}/'):
            rel = 'slot/' + target[len('{slot}/'):]
        elif target.startswith(PLUGIN_DIR + '/'):
            rel = 'plugin/' + target[len(PLUGIN_DIR) + 1:]
        elif target.startswith(RT_DIR + '/'):
            rel = 'rt/' + target[len(RT_DIR) + 1:]
        elif target in SRM_FILES:
            if not srm:
                continue
            rel = 'sys/' + target.rsplit('/', 1)[1]
        else:
            raise InstallError('payload target not supported by the boot service: ' + target)
        entries.append((rel, mode, data))
    entries.append(('slot/version', '644', ('%s\n' % manifest.get('version', '?')).encode('ascii')))
    return entries


def bootstrap_entries(manifest, srm=False):
    """[(absolute target under /var, mode string, bytes)] written directly so the service can run next boot."""
    if srm:
        found = {e['target']: e for e in manifest['files'] if e['target'] in SRM_FILES}
        if any(target not in found for target in SRM_FILES):
            raise InstallError(tr('srm_none'))
        return [(target, found[target]['mode'], found[target]['data']) for target in SRM_FILES]
    plugin = [e for e in manifest['files'] if e['target'].startswith(PLUGIN_DIR + '/')]
    if not any(e['target'].endswith('/libNbtAndroidAuto.so') for e in plugin) or \
       not any(e['target'].endswith('/NbtAndroidAuto.manifest') for e in plugin):
        raise InstallError('payload is missing the loader or its manifest')
    return [(e['target'], e['mode'], e['data']) for e in plugin]


def build_swip_update(manifest, slot=None, srm=False, action='install'):
    """The SWIP tar: staged files under NbtAndroidAutoUpdate, bootstrap files, request last."""
    slot, files, request = slot or 'auto', [], 'uninstall\n'
    if action == 'install':
        files = [(UPDATE_DIR + '/' + rel, mode, data) for rel, mode, data in staged_entries(manifest, slot, srm)]
        files += bootstrap_entries(manifest, srm)
        request = 'install %s\n' % slot
    files.append((UPDATE_DIR + '/request', '644', request.encode('ascii')))
    out = io.BytesIO()
    with tarfile.open(fileobj=out, mode='w', format=tarfile.GNU_FORMAT) as tar:
        def add(name, mode, data=b'', link=''):
            info = tarfile.TarInfo(name)
            info.type, info.linkname = tarfile.SYMTYPE if link else tarfile.REGTYPE, link
            info.mode, info.size, info.mtime = mode, len(data), SWIP_MTIME
            info.uname = info.gname = 'root'
            tar.addfile(info, io.BytesIO(data))

        var = '%s/%s' % (SWIP_PREFIX, SWIP_IDENT)     # the link to /var, through which the head unit writes
        add(var, 0o777, link=SWIP_LINK_TARGET)
        add(SWIP_PREFIX, 0o644)
        for target, mode, data in files:
            add(var + target[len('/var'):], int(mode, 8), data)
    return out.getvalue()


def drive_root(target):
    """'E:\\' for a Windows drive however it is written (e:, E:/), None for a folder."""
    found = re.fullmatch(r'([A-Za-z]):[\\/]*', str(target)) if os.name == 'nt' else None
    return found and found.group(1).upper() + ':\\'


def usb_drive(root):
    """{root, label, fs, total} of a removable Windows drive, fs 'RAW' without a file system Windows knows; else None."""
    k32 = ctypes.windll.kernel32
    label, fs, total = ctypes.create_unicode_buffer(261), ctypes.create_unicode_buffer(261), ctypes.c_ulonglong()
    if k32.GetDriveTypeW(root) != DRIVE_REMOVABLE:
        return None
    if not k32.GetVolumeInformationW(root, label, 261, None, None, None, fs, 261):
        if ctypes.GetLastError() != 1005:             # ERROR_UNRECOGNIZED_VOLUME; else a card reader without a card
            return None
        fs.value = 'RAW'
    k32.GetDiskFreeSpaceExW(root, None, ctypes.byref(total), None)
    return {'root': root, 'label': label.value, 'fs': fs.value.upper(), 'total': total.value}


def usb_drives():
    """The USB sticks in this Windows PC, as usb_drive gives them."""
    if os.name != 'nt':
        return []
    ctypes.windll.kernel32.SetErrorMode(1)            # an empty card reader: no "insert a disk" window from Windows
    mask = ctypes.windll.kernel32.GetLogicalDrives()
    return [d for d in (usb_drive('%s:\\' % chr(65 + i)) for i in range(26) if mask >> i & 1) if d]


def format_fat32(target, log=print):
    """Format a removable Windows drive as FAT32 (PowerShell's Format-Volume, else format.com)."""
    root = drive_root(target)
    if not root or root == 'C:\\' or ctypes.windll.kernel32.GetDriveTypeW(root) != DRIVE_REMOVABLE:
        raise InstallError('refusing to format %s: only a removable Windows drive like E:' % target)
    over_32g = (usb_drive(root) or {'total': 0})['total'] > 32 * 1024 ** 3
    if over_32g and sys.getwindowsversion().build < 26100:
        raise InstallError('%s is larger than 32 GB; Windows before 11 24H2 only formats FAT32 up to 32 GB (use a smaller '
                           'stick or a third-party FAT32 formatter)' % root)
    log('formatting %s as FAT32 (all data on it will be erased)...' % root)
    commands = [['format.com', root[:2], '/FS:FAT32', '/Q', '/Y', '/V:NBT_AA']]
    if not over_32g:                                  # Format-Volume makes no larger FAT32
        commands.insert(0, ['powershell.exe', '-NoProfile', '-NonInteractive', '-Command',
                            "$ErrorActionPreference='Stop'; Format-Volume -DriveLetter '%s' -FileSystem FAT32 "
                            "-NewFileSystemLabel 'NBT_AA' -Confirm:$false -Force | Out-Null" % root[0]])
    errors = []
    for command in commands:
        try:
            r = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=300)
            if r.returncode == 0:
                break
            errors.append('%s: %s' % (command[0], r.stdout.decode('utf-8', 'replace').strip()[:300]))
        except (OSError, subprocess.SubprocessError) as exc:
            errors.append('%s: %s' % (command[0], exc))
    else:
        raise InstallError('could not format %s as FAT32 (run as administrator?): %s' % (root, '; '.join(errors)))
    for _ in range(20):
        if (usb_drive(root) or {'fs': ''})['fs'] == FAT32:
            log('formatted %s as FAT32' % root)
            return
        time.sleep(0.5)
    raise InstallError('could not verify FAT32 on %s after formatting' % root)


def write_usb_update(target, manifest, slot=None, srm=False, action='install', log=print, format_first=False,
                     dry_run=False):
    """Write the SWIP update as UPD12345.BIN to a USB drive or folder, read it back and compare."""
    data = build_swip_update(manifest, slot, srm, action)
    digest = hashlib.sha256(data).hexdigest()
    log('update file: %s (%d bytes, SHA-256 %s, version %s, %s)' % (
        USB_BIN, len(data), digest[:16], manifest.get('version', '?'),
        action if action == 'uninstall' else 'slot %s, %s SRM' % (slot or 'auto', 'with' if srm else 'without')))
    if dry_run:
        log('  dry run, not written to %s' % target)
        return None
    if format_first:
        format_fat32(target, log)
    root = drive_root(target)
    folder = Path(root or target)
    if not folder.is_dir():
        raise InstallError('%s does not exist or cannot be read' % folder)
    drive = root and usb_drive(root)
    if drive and drive['fs'] != FAT32:
        log('warning: %s is %s, not FAT32; the head unit may not read the update file' % (root, drive['fs']))
    destination, tmp = folder / USB_BIN, folder / (USB_BIN + '.tmp')
    with open(tmp, 'wb') as f:
        f.write(data)
        f.flush()
        os.fsync(f.fileno())
    os.replace(tmp, destination)
    if hashlib.sha256(destination.read_bytes()).hexdigest() != digest:
        raise InstallError('read-back of %s does not match what was written' % destination)
    log('verified %s' % destination)
    for old in USB_BIN_LEGACY:
        (folder / old).unlink(missing_ok=True)
    log(tr('usb_done'))
    return destination


def preflight(nbt, log, root):
    code, out, _ = nbt.run('uname -s; uname -m; uname -r', check=False)
    info = out.decode('utf-8', 'replace').split()
    log('System: ' + ' '.join(info))
    if not info or info[0] != 'QNX':
        raise InstallError('This is not a QNX head unit (uname: %s).' % ' '.join(info))
    checks = [
        ("test -d '%s/var/opt/hmi/data/rw'" % root, 'HMI data directory /var/opt/hmi/data/rw', True),
        ("test -x '%s/opt/mm/bin/NmeCmdLine'" % root, 'Cinemo NmeCmdLine (video decoder)', True),
        ("test -f '%s/opt/mm/lib/cinemo/cinemo_classes.xml'" % root, 'Cinemo configuration', True),
        ("test -f '%s/opt/sys/lib/libsys_dsi_colibry.so.3'" % root, 'DSI library (iDrive controller)', False),
        ("test -e '%s/dev/DisplayManager:0'" % root, 'DisplayManager', False),
    ]
    for command, what, required in checks:
        ok = nbt.run(command, check=False)[0] == 0
        log(('  ok      ' if ok else ('  MISSING ' if required else '  warning ')) + what)
        if required and not ok:
            raise InstallError('Unsupported head unit: %s not found. Only the original NBT is supported.' % what)
    if nbt.run('test -d /opt/hmi/ID5/data/ro/Plugins/NbtAad -o -d /var/opt/hmi/data/rw/Plugins/NbtAad',
               check=False)[0] == 0:
        log('  warning another Android Auto solution (NbtAad) is installed - do not run both at once')
    probe = root + RT_DIR + '/.write-test'
    nbt.run("mkdir -p '%s' '%s'" % (root + RT_DIR, root + PLUGIN_DIR))
    if nbt.run("touch '%s' && rm -f '%s'" % (probe, probe), check=False)[0] != 0:
        raise InstallError('The HMI data directory is read-only.')


def slot_state(nbt, root=''):
    """(running, selected): the slot the loader started at this boot ('a', 'b' or None, from its info file in RAM) and
    the one the slot file names ('a' when it is missing, as the loader reads it)."""
    running = None
    if not root:
        _, out, _ = nbt.run("cat '%s'" % SLOT_INFO, check=False)
        for line in out.decode('ascii', 'replace').splitlines():
            if line.startswith('running=') and line[8:9] in ('a', 'b'):
                running = line[8]
    _, out, _ = nbt.run("cat '%s'" % (root + SLOT_FILE), check=False)
    selected = 'b' if out.decode('ascii', 'replace').strip().lower().startswith('b') else 'a'
    return running, selected


def listing(nbt, folder):
    """The names in a folder on the head unit, without '.' and '..': its ls lists them for root (car 2026-12-07: the
    slot cleanup took them for old files, and 'rm -rf <slot>/.' removed the slot just written)."""
    _, out, _ = nbt.run("ls '%s'" % folder, check=False)
    return [n for n in out.decode('utf-8', 'replace').split() if n not in ('.', '..') and '/' not in n]


def write_files(nbt, log, entries, force):
    """entries with 'path' (where it goes): written unless the head unit has the same content (CRC and size as
    `cksum` reports; force writes everything)."""
    sums = {} if force else installed_sums(nbt, [e['path'] for e in entries])
    skipped = 0
    for entry in entries:
        name = entry['path'].split('/')[-1]
        if sums.get(entry['path']) == (posix_cksum(entry['data']), len(entry['data'])):
            nbt.run("chmod %s '%s'" % (entry['mode'], entry['path']))
            log('  same  %-46s %8d bytes' % (name, len(entry['data'])))
            skipped += 1
            continue
        log('  write %-46s %8d bytes' % (name, len(entry['data'])))
        nbt.put(entry['data'], entry['path'], entry['mode'])
    return skipped


def install_plugin_folder(nbt, log, root, entries, force):
    """Plugins/NbtAndroidAuto: the loader and the manifest, nothing else. Left alone when it holds exactly these with
    the same content; else both are written into NbtAndroidAutoRT/plugin.new and swapped in with one command (two
    renames), so iDrive finds the old pair, no folder (it loads nothing) or the new pair, never one of each."""
    folder = root + PLUGIN_DIR
    names = sorted(e['path'].split('/')[-1] for e in entries)
    present = listing(nbt, folder)
    sums = {} if force else installed_sums(nbt, [e['path'] for e in entries])
    if sorted(present) == names and all(
            sums.get(e['path']) == (posix_cksum(e['data']), len(e['data'])) for e in entries):
        for name in names:
            log('  same  %-46s' % name)
        return
    staging, old = root + RT_DIR + '/plugin.new', root + RT_DIR + '/plugin.old'
    nbt.run("rm -rf '%s' '%s' && mkdir -p '%s'" % (staging, old, staging))
    for entry in entries:
        name = entry['path'].split('/')[-1]
        log('  write %-46s %8d bytes' % (name, len(entry['data'])))
        nbt.put(entry['data'], staging + '/' + name, entry['mode'])
    # one command: the head unit finishes it even if the connection drops right after
    nbt.run("(test ! -d '%s' || mv '%s' '%s') && mv '%s' '%s' && rm -rf '%s'" % (folder, folder, old, staging, folder, old))
    log('  %s: the loader and the manifest swapped in' % PLUGIN_DIR)


def install_srm(nbt, log, root, entries, force):
    """Bootstrap the global SRM files (guard and srm.cfg) before the guard can run the service next boot."""
    if not entries:
        raise InstallError(tr('srm_none'))
    log('SRM support:')
    write_files(nbt, log, entries, force)
    nbt.run("rm -f '%s'" % (root + SRM_HOOK_LEGACY), check=False)
    log(tr('srm_done'))


def queue_request(nbt, log, root, text):
    base = root + UPDATE_DIR
    nbt.run("mkdir -p '%s'" % base)
    nbt.put(text.encode('ascii'), base + '/request', '644')


def install(nbt, log, root='', force=False, slot=None, srm=False):
    nbt.root = root
    manifest = load_manifest()
    if manifest.get('layout') != 'slots':
        raise InstallError(tr('old_payload'))
    if srm and not any(e['target'] in SRM_FILES for e in manifest['files']):
        raise InstallError(tr('srm_none'))
    log('Package %s, %d files' % (manifest.get('version', '?'), len(manifest['files'])))
    preflight(nbt, log, root)
    if srm and nbt.run("test -d '%s'" % (root + SRM_DIR), check=False)[0] != 0:
        raise InstallError('SRM directory %s not found on the head unit.' % (root + SRM_DIR))
    nbt.run("chmod 700 '%s'" % (root + RT_DIR))
    request_slot = slot or 'auto'
    if request_slot == 'auto' and not root:
        running, _ = slot_state(nbt, root)
        if running in ('a', 'b'):
            request_slot = 'b' if running == 'a' else 'a'
            log('Slot: %s (inactive; %s is running)' % (request_slot.upper(), running.upper()))
        else:
            log('Slot: ' + tr('slot_auto'))
    else:
        log('Slot: ' + (tr('slot_auto') if request_slot == 'auto' else request_slot.upper()))
    staged = staged_entries(manifest, request_slot, srm)
    # stage the complete package under UPDATE_DIR; the guard (SRM) or loader (normal) applies it before the
    # next start's plugin load. The request is written last; 'auto' is resolved there.
    base = root + UPDATE_DIR
    nbt.run("rm -r '%s'" % base, check=False)
    nbt.run("mkdir -p '%s'" % base)
    for directory in sorted({posixpath.dirname(posixpath.join(base, rel)) for rel, _, _ in staged}):
        nbt.run("mkdir -p '%s'" % directory)
    entries = [{'path': base + '/' + rel, 'mode': mode, 'data': data} for rel, mode, data in staged]
    write_files(nbt, log, entries, True)
    # bootstrap the files that have to exist before the service can run at the next boot
    boot_entries = [{'path': root + target, 'mode': mode, 'data': data}
                    for target, mode, data in bootstrap_entries(manifest, srm)]
    if srm:
        install_srm(nbt, log, root, boot_entries, force)
    else:
        install_plugin_folder(nbt, log, root, boot_entries, force)
    nbt.put(('install %s\n' % request_slot).encode('ascii'), base + '/request', '644')
    log(tr('slot_staged_auto') if request_slot == 'auto' else tr('slot_staged') % request_slot.upper())
    log(tr('done_install'))


def reads_requests(nbt, root=''):
    """The package on the head unit applies a queued request at its next start: the SRM guard is there, or the loader
    is one with the boot service (it names UPDATE_DIR; the loaders before it do not). The loader is read and looked
    through here: the head unit's own tools are not the same everywhere (the emulator's image has no grep)."""
    if nbt.run("test -f '%s'" % (root + SRM_GUARD), check=False)[0] == 0:
        return True
    code, data, _ = nbt.run("cat '%s/libNbtAndroidAuto.so'" % (root + PLUGIN_DIR), check=False)
    return code == 0 and posixpath.basename(UPDATE_DIR).encode('ascii') in data


def uninstall(nbt, log, root=''):
    nbt.root = root
    preflight_root = root + '/var/opt/hmi/data/rw'
    if nbt.run("test -d '%s'" % preflight_root, check=False)[0] != 0:
        raise InstallError('HMI data directory not found.')
    if not root:
        log('  stopping the Android Auto service')
        nbt.run('slay -f -Q -s TERM native_service', check=False)
        nbt.run('slay -f -Q -s TERM nbt_cluster', check=False)
        nbt.run('slay -f -Q -s TERM nbt_remote', check=False)
        time.sleep(3)
    if reads_requests(nbt, root):
        queue_request(nbt, log, root, 'uninstall\n')
        log(tr('done_uninstall'))
        return
    # a package from before the boot service (3e429a15, 2026-12): its loader reads no request (discussion 249: "it
    # says queued, you restart and nothing happens"). Removed here, as the installer of that time did.
    log('  a package from before the boot service: removed now')
    nbt.run("test -d '%s' && touch '%s/disabled'" % (root + RT_DIR, root + RT_DIR), check=False)
    if not root:
        nbt.run("rm -f '%s' '%s'" % (SLOT_LINK, SLOT_INFO), check=False)   # the loader's, in RAM
    for directory in (PLUGIN_DIR, RT_DIR, UPDATE_DIR):
        nbt.run("rm -r '%s'" % (root + directory), check=False)
        still = nbt.run("test -e '%s'" % (root + directory), check=False)[0] == 0
        log('  %s %s' % ('NOT removed' if still else 'removed', directory))
        if still:
            raise InstallError('Could not remove ' + directory)
    log(tr('done_uninstall_now'))

def pending_version(slot_info, slot_file, boot_log, slot_versions):
    """The version installed since this boot began, which only a reboot starts; None when the one running is the one
    installed. slot_info: the loader's file of this boot (running=, selected=; missing: no loader ran, as with a
    package from before the slots); slot_file: the slot file now; boot_log: boot.sh's log of this boot ("version V
    (slot-x)" at each start of it); slot_versions: the text of each slot's version file, by slot letter.
    (2026-12-13, issue 147 downstream: .31 installed without a reboot, so the saved logs were all of the old package.)"""
    info = dict(line.split('=', 1) for line in slot_info.splitlines() if '=' in line)
    now = 'b' if slot_file.strip().lower().startswith('b') else 'a'
    installed = (slot_versions.get(now) or '').strip().split('\n')[0].strip()
    if not installed:
        return None
    if 'running' not in info or info.get('selected') != now:
        return installed                 # no loader at this boot, or the slot file changed since: an install since
    started = [line.split()[1] for line in boot_log.splitlines() if line.startswith('version ') and len(line.split()) > 1]
    if info.get('running') == now and started and started[-1] != installed:
        return installed                 # the running slot was written again since
    return None                          # (running another slot than the selected one: the loader's fallback)


# What the saved zip should not carry, as it is made to be attached to a public report. Applied on the PC to every file of
# the zip; the head unit's own files stay as they are. The first rules and the idea are Kammelleon's (32909da). Shapes the
# logs have, no promise: privacy.txt in the zip names what was changed, and says to look through the rest.
# (what, pattern, replacement)
PRIVACY_RULES = [
    # the first three bytes stay: they name the maker
    ('device address', re.compile(rb'(?<![0-9A-Fa-f:-])((?:[0-9A-Fa-f]{2}[:-]){2}[0-9A-Fa-f]{2})(?:[:-][0-9A-Fa-f]{2}){3}'
                                  rb'(?![0-9A-Fa-f:-])'), rb'\1:xx:xx:xx'),
    # an IPv6 link-local address is made from the device address
    ('device address', re.compile(rb'(?i)(?<![0-9a-f:])fe80:[0-9a-f:]*[0-9a-f](?:%[0-9a-z]+)?'), rb'fe80::<removed>'),
    # aa_video_capture: [NAV] ... road='...' at the line's end; nbt_cluster: big arrow: ..., next: type 5 '...'. Its length
    # stays, for reports on names cut off in the cluster
    ('street name', re.compile(rb"(\[NAV\] [^\r\n]{0,300}? road=')([^\r\n]+)(')"), None),
    ('street name', re.compile(rb"(\[cluster\] big arrow: [^\r\n]{0,80}?, next: type -?[0-9]+ ')([^\r\n]+)(')"), None),
    # aa_wifi, nbt_wifi, nbt_carplay, cp_mdns; by default the name ends in the VIN's last 5
    ('Wi-Fi name', re.compile(rb'((?:\bssid=|\baccess point |\bwifi: |\bWi-Fi |\bmdns: |\bre-announced )")[^\r\n]+'
                              rb'("(?: ch=| up | on channel |, channel |, the head unit| \())'), rb'\1<removed>\2'),
    ("car's name with the VIN's last 5", re.compile(rb'(?<![A-Za-z0-9])BMW (?=[A-Z]{0,4}[0-9])[A-HJ-NPR-Z0-9]{5}'
                                                    rb'(?![A-Za-z0-9])'), rb'BMW xxxxx'),
    ('password', re.compile(rb'(?i)(?<![a-z])(passphrase|password|psk)("?[ \t]*[:=][ \t]*"?)[^\s",}]+'),
     rb'\1\2<removed>'),
    # a quotation mark in a name: up to the one with what follows a name in that line
    ('phone name', re.compile(rb'(?<![A-Za-z])name: "[^\r\n]*?"(?=, [A-Za-z]+: |[ \t]*[}\r\n]|$)'),
     rb'name: "<removed>"'),
    ('phone name', re.compile(rb'(?<![A-Za-z])iPhone "[^\r\n]*"(?= \()'), rb'iPhone "<removed>"'),
    # nbt_knob, the cluster's telephone lists: names and numbers
    ('telephone list', re.compile(rb'(\[Cluster\] (?:recent calls|favourites|incoming call|dialling|call|call ended) '
                                  rb'\([^)\r\n]*\), list [0-9A-Fa-f]{2}: )[^\r\n]*(?=; focus [0-9])'), rb'\1<removed>'),
    ('telephone number', re.compile(rb'(\[Cluster\] to the iPhone: dial )[^\r\n]*'), rb'\1<removed>'),
    ('telephone number', re.compile(rb'(\[Cluster\] push on "dial )[^\r\n]*(?=" \()'), rb'\1<removed>'),
    ('telephone number', re.compile(rb'(?i)(?<![a-z])(tel:)[+0-9(][0-9 ().%-]{3,}'), rb'\1<removed>'),
    ('telephone number', re.compile(rb'(?<![0-9A-Za-z])\+[0-9]{9,15}(?![0-9])'), rb'<number removed>'),
    ('pairing identifier', re.compile(rb'\bHostID [^\s)]+'), rb'HostID <removed>'),
    ('pairing identifier', re.compile(rb'(airplay: (?:new )?identity) [^\s,]+(?:, key [0-9A-Fa-f]+\.*)?'), rb'\1 <removed>'),
    ('pairing identifier', re.compile(rb'(pair-setup M5|pair-verify(?: done)?): iPhone [^\s,]+'), rb'\1: iPhone <removed>'),
    ('serial number', re.compile(rb'(?i)(?<![a-z])(serial(?:[ _]?number)?|udid|imei)("?[ \t]*[:=][ \t]*"?)[^\s",}]+'),
     rb'\1\2<removed>'),
    ('position', re.compile(rb'(?i)(?<![a-z])(lat(?:itude)?|lon(?:gitude)?|lng)("?[ \t]*[:=][ \t]*"?)-?[0-9]{1,3}\.'
                            rb'[0-9]{3,}'), rb'\1\2<removed>'),
    ('position', re.compile(rb'(\$G[A-Z](?:GGA|RMC|GLL),)[^\r\n]*'), rb'\1<removed>'),
    ('VIN', re.compile(rb'(?<![A-Za-z0-9])(?=[A-Z]*[0-9])(?=[0-9]*[A-Z])[A-HJ-NPR-Z0-9]{17}(?![A-Za-z0-9])'),
     rb'<VIN removed>'),
]


def scrub(data):
    """(data without what PRIVACY_RULES name, {what: how many places})"""
    counts = {}
    for what, pattern, replacement in PRIVACY_RULES:
        data, n = pattern.subn(replacement or (lambda found: b'%s<%d letters>%s' % (
            found.group(1), len(found.group(2).decode('utf-8', 'replace')), found.group(3))), data)
        if n:
            counts[what] = counts.get(what, 0) + n
    return data, counts


def save_logs(nbt, log, target_zip, root=''):
    nbt.root = root
    sources = []
    for directory in (root + RT_DIR + '/logs', root + RT_DIR + '/logs.prev', root + RT_DIR + '/snapshots'):
        if nbt.run("test -d '%s'" % directory, check=False)[0] == 0:
            sources += [directory + '/' + name for name in listing(nbt, directory)]
    sources += ['/fs/ram3/nbt-aa-plugin.log', '/fs/ram3/nbt-aa-boot.log', '/fs/ram3/nbt-aa-state', '/fs/ram3/nbt-cluster.log',
                NATIVE_DIR + '/native.log', NATIVE_DIR + '/wifi.log', NATIVE_DIR + '/wifi.log.1', NATIVE_DIR + '/iapgate.log', NATIVE_DIR + '/btlink.log', NATIVE_DIR + '/switch.log', '/fs/ram3/nbt-keygen.log', SLOT_INFO, SRM_MARK, SRM_LOG, root + SRM_CFG, root + SLOT_FILE, root + RT_DIR + '/slot-a/version',
                root + RT_DIR + '/slot-b/version', root + UPDATE_DIR + '/request', root + UPDATE_DIR + '/slot/version', root + RT_DIR + '/vid.dpi', '/fs/ram3/nbt-reboot.log']
    # this boot's session logs as they are now, from RAM (2026-12-13): logs/ has only the copy boot.sh makes when the
    # state changes (<kind>-last.log: not the end of a session still running, and of two sessions only the last), and
    # knob-tail.log 200 lines, often only MOST traffic. Every session's (until 2026-12-24 the two newest: the one
    # that dropped was gone; about 1 MB an hour) and the end of knob.log. (With persistent logging they are in logs/ and
    # none is in RAM.)
    if not root:
        sources += [NATIVE_DIR + '/' + name for name in listing(nbt, NATIVE_DIR)
                    if name.startswith(('carplay-', 'nbt_decoder-', 'capture-')) and name.endswith('.log')]
    # after a restart (car 2026-12-15: "no signal", then a restart, none of it in the zip), what stays on flash: the
    # watchdog's report (wd_err_*: CPU use and every thread) in /var/dump, whose cores overview.txt only lists, and the
    # first and last snapshot of gpu-watch.sh's newest freeze folder (the graphics hang)
    for folder in ('/var/dump', '/var/dump/save'):
        sources += [folder + '/' + name for name in listing(nbt, folder) if name.endswith('.log')]
    freezes = sorted(n for n in listing(nbt, root + RT_DIR) if n.startswith('freeze-'))
    if freezes:
        folder = root + RT_DIR + '/' + freezes[-1]
        snaps = sorted(listing(nbt, folder))
        for snap in sorted({snaps[0], snaps[-1]}) if snaps else []:
            sources += [folder + '/' + snap + '/' + name for name in listing(nbt, folder + '/' + snap)]
    count = 0
    texts = {}
    changed = []                         # (file in the zip, {what was removed: how many places})
    # under another name until it is complete (2026-12-17: two ZIPs were copied off while the last entries, knob.log
    # and slog.txt, were still being read from the car: no directory, "not a zipfile")
    with zipfile.ZipFile(target_zip + '.part', 'w', zipfile.ZIP_DEFLATED) as archive:
        def add(name, data):
            data, counts = scrub(data)
            if counts:
                changed.append((name, counts))
            archive.writestr(name, data)

        for path in sources:
            code, data, _ = nbt.run("cat '%s'" % path, check=False)
            if code == 0:
                add(path.lstrip('/'), data)
                texts[path] = data.decode('utf-8', 'replace')
                count += 1
        if not root:
            code, data, _ = nbt.run("tail -4000 '%s/knob.log'" % NATIVE_DIR, check=False)
            if code == 0 and data:
                add(NATIVE_DIR.lstrip('/') + '/knob.log', data)
                count += 1
        pending = None if root else pending_version(
            texts.get(SLOT_INFO, ''), texts.get(SLOT_FILE, ''), texts.get('/fs/ram3/nbt-aa-boot.log', ''),
            {s: texts.get(RT_DIR + '/slot-%s/version' % s, '') for s in 'ab'})
        if not root and not pending and texts.get(UPDATE_DIR + '/request', '').startswith('install '):
            staged_ver = texts.get(UPDATE_DIR + '/slot/version', '').strip().split('\n')[0].strip()
            # a stick left in is unpacked again at every start: the version this one runs, dropped at the next
            if staged_ver and 'version %s ' % staged_ver not in texts.get('/fs/ram3/nbt-aa-boot.log', ''):
                pending = staged_ver
        _, data, _ = nbt.run('uname -a; ls -l %s %s/slot-a %s/slot-b %s /var/dump /var/dump/save; pidin 2>&1 | '
                             'grep -e native_service -e nbt_ -e NmeCmdLine; pidin ttimes; '   # CPU time per thread
                             'aps show -v'                                # and of BMW's CPU budgets, over 0.1, 1, 10 s
                             % (root + RT_DIR, root + RT_DIR, root + RT_DIR, root + PLUGIN_DIR),
                             check=False)
        if pending:
            data = ('installed, not running yet: %s\n' % pending).encode() + data
        add('overview.txt', data)
        # the system log as it is now, unfiltered: logs/slog-tail.txt keeps only display and audio lines, so the USB
        # (io-usb, vdev-medialaunch) and camera lines (DECODER.md: "missed frame mode on" before "NEW STREAM") were
        # never in a ZIP
        _, data, _ = nbt.run('sloginfo 2>/dev/null | tail -3000', check=False)
        add('slog.txt', data)
        if not root:
            # why BMW's audio manager refuses F3 and F6 (ERROR 42): they are the online music sources, ready only when
            # the media database has the OnlineEntertainment slot; and which io-amp input each zone plays into
            try:
                _, data, err = nbt.run(
                    '; '.join('LD_LIBRARY_PATH=/lib:/usr/lib /bin/qdbc -dmme "%s"' % q for q in (
                        'SELECT * FROM slots', 'SELECT * FROM outputdevices', 'SELECT * FROM zoneoutputs',
                        'SELECT * FROM _custom_info_', "SELECT slotid, available, active FROM mediastores WHERE slotid "
                        "IN (SELECT slotid FROM slots WHERE name = 'OnlineEntertainment')"))
                    + '; ls -l /mnt/quota/mm/OnlineEntertainment', timeout=20, check=False)
            except InstallError as exc:            # the database busy: the other logs are still worth saving
                data, err = b'', str(exc).encode()
            add('media.txt', data + err)
        archive.writestr('privacy.txt', '\n'.join(
            ['Personal data removed from the files of this zip while saving (the head unit keeps its files as they are).',
             'Only known kinds are found, and nothing inside hex dumps: please look through the files before posting them.',
             ''] + (['%s: %s' % (name, ', '.join('%s x%d' % item for item in sorted(counts.items())))
                     for name, counts in changed] or ['nothing found'])) + '\n')
    os.replace(target_zip + '.part', target_zip)
    log('%d files saved: %s' % (count, target_zip))
    log(tr('privacy_done') % sum(sum(counts.values()) for _, counts in changed))
    if pending:
        log(tr('logs_pending') % pending)


def _enet_source(nbt_host):
    """Local 169.254.x.x address facing the NBT (None if the route points elsewhere, e.g. a VPN), so direct ENET
    packets leave through the ENET adapter rather than Wi-Fi."""
    try:
        probe = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        probe.connect((nbt_host, 9))
        ip = probe.getsockname()[0]
        probe.close()
        if ip.startswith('169.254.'):
            return ip
    except OSError:
        pass
    return None


def _discover_gateway(source, timeout=4.0):
    """HSFZ identification broadcast on UDP 6811 -> gateway IP, or None."""
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    if source:
        try:
            sock.bind((source, 0))
        except OSError:
            pass
    sock.settimeout(timeout)
    try:
        sock.sendto(struct.pack('>IH', 0, 0x0011), ('169.254.255.255', 6811))
        _, addr = sock.recvfrom(512)
        return addr[0]
    except OSError:
        return None
    finally:
        sock.close()


def _recv_exact(sock, n, deadline):
    data = b''
    while len(data) < n:
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            raise ConnectionError('timeout')
        sock.settimeout(remaining)
        try:
            chunk = sock.recv(n - len(data))
        except socket.timeout:
            raise ConnectionError('timeout')
        if not chunk:
            raise ConnectionError('the gateway closed the connection')
        data += chunk
    return data


def reset_from_laptop(host, log, kind=1, timeout=5.0):
    """Fallback reboot when SSH or nbt_reset is unavailable: discover the car's gateway via HSFZ 6811 broadcast and
    send UDS 11 01 (hardReset) for ECU 0x63 to port 6801, matching scripts/nbt_reset.py."""
    source = _enet_source(host)
    log(tr('gateway_searching'))
    gateway = _discover_gateway(source)
    if not gateway:
        raise InstallError(tr('gateway_none'))
    log(tr('gateway_found') % gateway)
    log(tr('reboot_via_gateway') % gateway)
    try:
        sock = socket.create_connection((gateway, 6801), timeout=timeout,
                                        source_address=(source, 0) if source else None)
    except OSError as exc:
        raise InstallError('cannot reach the gateway %s: %s' % (gateway, exc))
    try:
        payload = bytes([0xF4, 0x63, 0x11, kind])
        frame = struct.pack('>IH', len(payload), 0x0001) + payload
        sock.sendall(frame)
        retries = 0
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            try:
                hdr = _recv_exact(sock, 6, deadline)
                length, ctrl = struct.unpack('>IH', hdr)
                if length > 4096:
                    raise InstallError('invalid HSFZ frame length (%d)' % length)
                body = _recv_exact(sock, length, deadline)
            except ConnectionError:
                break
            if ctrl == 0x0002:                    # gateway ack of our request
                continue
            if ctrl == 0x0012:                    # alive check -> reply with our tester address
                sock.sendall(struct.pack('>IHB', 1, 0x0013, 0xF4))
                continue
            if ctrl != 0x0001 or len(body) < 2:
                continue
            uds = body[2:]
            if uds[:2] == bytes([0x51, kind]):
                log('the head unit accepted the reset (51 %02X), it is rebooting now' % kind)
                return
            if len(uds) >= 3 and uds[0] == 0x7F and uds[1] == 0x11:
                if uds[2] == 0x78:                # responsePending: wait longer
                    deadline = time.monotonic() + timeout
                    continue
                if uds[2] == 0x21 and retries < 3:  # busyRepeatRequest: retry shortly
                    retries += 1
                    time.sleep(0.25)
                    sock.sendall(frame)
                    deadline = time.monotonic() + timeout
                    continue
                raise InstallError('the head unit refused the reset (7F 11 %02X)' % uds[2])
            raise InstallError('unexpected answer from the gateway: %s' % uds.hex(' '))
        raise InstallError('no answer from the gateway')
    finally:
        sock.close()


def ssh_reset(nbt, log):
    """Reboot through nbt_reset on the head unit (UDS 11 01 to 127.0.0.1:6801, also clears the running slot's
    unproven mark). Returns True on success, False if nbt_reset is not installed yet (exit 127)."""
    log(tr('rebooting'))
    transport = nbt.client.get_transport()
    channel = transport.open_session(timeout=20)
    channel.exec_command("R='%s'; S='%s'; test -x $S/nbt_reset || S=$R/slot-`sed 1q $R/slot 2>/dev/null`; "
                         "test -x $S/nbt_reset || S=$R; test -x $S/nbt_reset || exit 127; "
                         "LD_LIBRARY_PATH=/opt/sys/lib:/lib:/usr/lib $S/nbt_reset"
                         % (RT_DIR, SLOT_LINK))
    deadline = time.monotonic() + 30
    while time.monotonic() < deadline:
        if channel.exit_status_ready():
            code = channel.recv_exit_status()
            if code == 127:
                return False
            if code != 0:
                err = channel.recv_stderr(65536) if channel.recv_stderr_ready() else b''
                out = channel.recv(65536) if channel.recv_ready() else b''
                raise InstallError('nbt_reset failed (%d): %s' % (code, (out + err).decode('utf-8', 'replace')))
            break
        if channel.closed or not transport.is_active():
            break
        time.sleep(0.1)
    return True


def reboot(nbt, log, host=DEFAULT_HOST):
    """Reboot the head unit. Preferred: nbt_reset on the head unit over SSH (talks to 127.0.0.1:6801 and clears the
    running slot's unproven mark). Fallback when nbt is None or nbt_reset is not installed yet: direct HSFZ UDS 11 01
    over ENET through the car's gateway."""
    if nbt is not None:
        if ssh_reset(nbt, log):
            log(tr('rebooted'))
            return
        log(tr('reboot_no_bin'))
    reset_from_laptop(host, log)
    log(tr('rebooted'))


# --------------------------------------------------------------------------------------------------------------------
SSH_PORTS = 22, 31, 8000      # 31: unlocked with HU Tool, 8000: Settings > System > Developer Options


def find_port(host):
    """The SSH port that answers."""
    for port in SSH_PORTS:
        try:
            socket.create_connection((host, port), timeout=3).close()
            return port
        except OSError:
            pass
    return 22


def ssh_target(args):
    """Resolve the SSH port and user, defaulting to admin on auto-detected port 8000 and root otherwise."""
    port = args.port or find_port(args.host)
    user = args.user
    if user is None:
        user = 'admin' if not args.port and port == 8000 else 'root'
    return port, user


def default_state_dir():
    """Where the original-state records for an SSH open are kept, so a later close can restore the exact unit."""
    return os.path.join(os.path.expanduser('~'), '.nbt-aacp', 'ssh-state')


def ssh_answer(state):
    """'open', 'closed' or 'unknown' from nbt_ssh_unlock's ssh_state: closed only when both of its signs say so."""
    return 'open' if state['port'] == 'open' else 'closed' if (state['debug'], state['port']) == (0, 'refused') else 'unknown'


def run_ssh(args, log):
    """Open, close or read the NBT's SSH state over ENET (nbt_ssh_unlock). No password, no SSH: raw diagnostics."""
    if ssh is None:
        raise InstallError(tr('ssh_no_module'))
    try:
        if args.cli == 'ssh-state' or args.dry_run:
            state = ssh.ssh_state(host=args.host, gateway_ip=args.gateway, log=log)
            log(tr('ssh_state') % (tr(ssh_answer(state)), state['hu_ip'], state['debug'], state['port'],
                                   ' / '.join(state['identity'][:2])))
            return state
        if args.cli == 'ssh-open':
            out = ssh.unlock_ssh(host=args.host, gateway_ip=args.gateway,
                                 state_dir=args.state_dir or default_state_dir(), log=log)
            if out.get('already_open'):
                log(tr('ssh_open_already') % out['hu_ip'])
            else:
                log(tr('ssh_saved') % out['state_file'])
                log(tr('ssh_open_ok') % out['hu_ip'])
            return out
        # ssh-close: restore the exact saved state when we have the record, else force the stock locked state
        if args.state_file:
            out = ssh.restore_ssh(host=args.host, gateway_ip=args.gateway, state_file=args.state_file, log=log)
        else:
            checked = ssh.ssh_state(host=args.host, gateway_ip=args.gateway, log=log)
            out = ssh.force_close_ssh(host=args.host, gateway_ip=args.gateway, expected=checked, log=log)
        log(tr('ssh_close_ok') % out['hu_ip'])
        return out
    except ssh.UnlockError as exc:
        error = InstallError(str(exc))
        error.recovery = getattr(exc, 'recovery', None)   # opened only half way: with the saved state it can still be closed
        raise error


def perform(args, log):
    """The action named in args.cli, for the window and the command line alike."""
    if args.cli in ('ssh-open', 'ssh-close', 'ssh-state'):
        return run_ssh(args, log)
    if args.method == 'usb' and args.cli in ('install', 'uninstall'):
        if not args.drive:
            raise InstallError(tr('usb_need_target'))
        write_usb_update(args.drive, load_manifest(), args.slot, args.srm, args.cli, log, args.format, args.dry_run)
        return
    if args.cli == 'reboot' and args.dry_run:
        log('  dry run, no reboot')
        return
    if args.cli == 'reboot' and (args.method == 'usb' or paramiko is None or not (args.password or args.key)):
        reboot(None, log, args.host)                  # over the ENET cable, without SSH
        return
    if paramiko is None:
        raise InstallError(tr('no_paramiko'))
    port, user = ssh_target(args)
    nbt = Nbt(args.host, port, user, args.password or None, args.key, log, args.dry_run)
    try:
        if args.dry_run:
            log('DRY RUN: only commands that read are sent; everything else is printed')
        if args.cli == 'logs':
            save_logs(nbt, log, args.output or 'nbt-aa-logs-%s.zip' % time.strftime('%Y%m%d-%H%M%S'), args.root)
        elif args.cli == 'install':
            install(nbt, log, args.root, args.force, args.slot, args.srm)
        elif args.cli == 'uninstall':
            uninstall(nbt, log, args.root)
        else:
            reboot(nbt, log, args.host)
    finally:
        nbt.close()


def car_status(args, known=None):
    """What the cable shows, changing nothing: {'gateway': IP or None, 'host': the head unit's IP, 'ssh': 'open', 'closed' or
    'unknown', 'offer': 'ssh-open', 'ssh-close' or None, 'why': what was read, or why not}. known, the answer before, stands
    while the same gateway answers: then only one UDP packet is sent."""
    status = {'gateway': None, 'host': args.host, 'ssh': 'unknown', 'offer': None, 'why': ''}
    if ssh is None:
        return dict(status, why=tr('ssh_no_module'))
    try:
        gateway = status['gateway'] = args.gateway or ssh.discover_gateway(ssh.enet_source(args.host))
        if not gateway:                               # it can stay silent while the head unit answers, and SSH needs only that
            # every port: Windows needs more than this second to say that one is closed
            if any(ssh.tcp_state(args.host, port, timeout=1) == 'open' for port in ([args.port] if args.port else SSH_PORTS)):
                status['ssh'] = 'open'
            return status
        if known and known['ssh'] != 'unknown' and known['gateway'] == gateway:
            return known
        state = run_ssh(argparse.Namespace(**{**vars(args), 'cli': 'ssh-state', 'gateway': gateway}), lambda line: None)
        status.update(host=state['hu_ip'], ssh=ssh_answer(state), why='debug %(debug)s, port 22 %(port)s' % state)
        if status['ssh'] == 'closed' and find_port(state['hu_ip']) != 22:
            status['ssh'] = 'open'                    # by another tool, on port 31 or 8000: not ours to close
        elif state['debug'] == 1 or status['ssh'] == 'closed':
            status['offer'] = 'ssh-close' if state['debug'] == 1 else 'ssh-open'
    except (InstallError, ssh.UnlockError, OSError) as exc:
        status['why'] = str(exc)
    return status


def run_gui(args):
    import tkinter as tk
    from tkinter import filedialog, messagebox, scrolledtext, ttk

    WHITE, TEXT, GREY, GREEN, RED = '#ffffff', '#1d1d1b', '#6b6b66', '#1e7b34', '#b3261e'
    if os.name == 'nt':
        try:                        # else Windows stretches the window at 125 or 150 %: blurred, and too tall for a laptop
            ctypes.windll.shcore.SetProcessDpiAwareness(1)
        except (AttributeError, OSError):
            pass
    window = tk.Tk()
    window.title('NBT CarPlay / Android Auto Installer')
    window.resizable(False, False)
    style = ttk.Style(window)                         # the system's own look
    if style.theme_use() == 'default':                # Linux has none
        style.theme_use('clam')
    style.configure('.', background=WHITE, font=('Segoe UI', 10))
    style.configure('Main.TButton', padding='6p 5p', font=('Segoe UI', 11, 'bold'))
    body = ttk.Frame(window, padding='16p 12p')
    body.pack()
    body.columnconfigure(0, minsize='96p')
    body.columnconfigure(1, weight=1)
    ttk.Frame(body, width='400p').grid(row=99, columnspan=3)      # the width stays, whatever the texts say

    slots, first_host = {tr('slot_auto'): 'auto', 'A': 'a', 'B': 'b'}, args.host
    fields = {key: tk.StringVar(value=value) for key, value in (
        ('method', args.method), ('drive', args.drive or ''), ('host', args.host), ('password', ''),
        ('slot', {v: k for k, v in slots.items()}[args.slot or 'auto']), ('port', args.port or tr('port_auto')),
        ('user', args.user))}
    srm, more, details = tk.BooleanVar(value=args.srm), tk.BooleanVar(), tk.BooleanVar()
    drives, car, car_logged, state_file, working, check_number, quiet_until = {}, None, None, args.state_file, False, 0, 0
    messages = queue.Queue()                          # from the threads: a line for the log, or a function to call
    cable = threading.Lock()                          # one at a time talks to the car
    rows, buttons = [], {}

    def usb():
        return fields['method'].get() == 'usb'

    def row(when, *cells):
        """The next row, there while when() is true; its last cell takes the columns that are left of 3."""
        for column, cell in enumerate(cells):
            cell.grid(row=len(rows), column=column, columnspan=4 - len(cells) if cell is cells[-1] else 1, sticky='ew',
                      pady='3p', padx=('8p' if column else 0, 0))
        rows.append((when, cells))

    def field(key, when, *button):
        if key in ('drive', 'slot'):
            cell = ttk.Combobox(body, textvariable=fields[key], values=list(slots) if key == 'slot' else [], state='readonly')
        else:
            cell = ttk.Entry(body, textvariable=fields[key], show='*' if key == 'password' else '')
        row(when, ttk.Label(body, text=tr(key)), cell, *button)
        return cell

    def side_by_side(*names):
        frame = ttk.Frame(body)
        for name in names:
            buttons[name] = ttk.Button(frame, text=tr(name.replace('-', '_')), command=lambda name=name: click(name))
            buttons[name].pack(side='left', expand=True, fill='x', padx=(0 if name == names[0] else '6p', 0))
        return frame

    def show():
        """Only the rows of use now, and nothing to click while something runs."""
        for when, cells in rows:
            for cell in cells:
                cell.grid() if when() else cell.grid_remove()
        for name, button in buttons.items():
            off = working or name == 'logs' and usb() or name == 'ssh-open' and not (car and car['offer'])
            button.state(['disabled' if off else '!disabled'])
        buttons['install'].configure(text=tr('usb_write' if usb() else 'install'))
        buttons['ssh-open'].configure(text=tr('ssh_close' if car and car['offer'] == 'ssh-close' else 'ssh_open'))

    def say(text, colour=GREY):
        result.configure(text=text, foreground=colour)

    def write(text, *tag):
        output.configure(state='normal')
        output.insert('end', text + '\n', *tag)
        output.see('end')
        output.configure(state='disabled')

    def pump():
        window.after(50, pump)
        while not messages.empty():
            item = messages.get()
            item() if callable(item) else write(item)

    def background(task, then):
        """then(task()), with task beside the window: the window never waits for the car or a stick."""
        def run():
            value = task()
            messages.put(lambda: then(value))
        threading.Thread(target=run, daemon=True).start()

    def chosen():
        say(tr('intro_' + fields['method'].get()))
        check_car(fresh=True)

    def look():
        """Every 2 s: is the car still there; a stick plugged in now is chosen by itself, the chosen one stays."""
        def update(sticks):
            nonlocal drives
            size = lambda d: '%.0f GB, ' % (d['total'] / 1e9) if d['total'] else ''      # none for a stick without a file system
            found = {'%s  %s  (%s%s)' % (d['root'], d['label'], size(d), d['fs']): d for d in sticks}
            chosen = fields['drive'].get()
            if found != drives:
                drive_box.configure(values=list(found))
                if chosen in drives or not chosen:
                    root = drives.get(chosen, {}).get('root')
                    fields['drive'].set(next((k for k, d in found.items() if d['root'] == root), next(iter(found), '')))
                drives = found
            window.after(2000, look)
        check_car()
        background(lambda: list(drives.values()) if working else usb_drives(), update)

    def check_car(fresh=False):
        """Is the car there, is SSH open. fresh: the head unit is read again; else, once known, only the gateway is asked."""
        nonlocal check_number
        if fresh:
            show_car(None)
        if usb() or working or time.monotonic() < quiet_until or cable.locked() and not fresh:
            return
        check_number += 1
        number, job, known = check_number, job_args('ssh-state'), car

        def read():
            with cable:
                return car_status(job, known)
        background(read, lambda status: show_car(status) if number == check_number else None)

    def show_car(status):
        """status: from car_status, None while it is being read."""
        nonlocal car, car_logged
        if status and status == car:
            return
        car = status
        there = car and (car['gateway'] or car['ssh'] == 'open' and '-')
        if car and car != car_logged:
            write('%s  %s' % (time.strftime('%H:%M:%S'), tr('car_log') % (there, car['host'], tr(car['ssh']), car['why'])
                              if there else tr('car') + ' ' + (car['why'] or tr('car_none'))))
            car_logged = car
        if car and fields['host'].get() == args.host:     # not one typed in: the NBT sometimes takes another after a restart,
            args.host = car['host'] if there else first_host      # and has another behind a wireless adapter than on the cable
            fields['host'].set(args.host)
        if not car:
            texts = (tr('checking'), GREY), (tr('checking'), GREY)
        elif not there:
            texts = (car['why'] or tr('car_none'), RED), (tr('unknown'), GREY)
        else:
            why = ' (%s)' % car['why'] if car['ssh'] == 'unknown' else ''
            texts = (tr('car_found'), GREEN), (tr(car['ssh']) + why, {'open': GREEN, 'closed': RED}.get(car['ssh'], GREY))
        for label, (text, colour) in zip((car_text, ssh_text), texts):
            label.configure(text='\u25cf ' + text[0].upper() + text[1:], foreground=colour)
        show()

    def job_args(action, **extra):
        values = {key: var.get().strip() if key != 'password' else var.get() for key, var in fields.items()}
        values.update(cli=action, srm=srm.get(), slot=slots[values['slot']], format=False, state_file=state_file,
                      port=int(values['port']) if values['port'].isdecimal() else None, user=values['user'] or None)
        return argparse.Namespace(**{**vars(args), **values, **extra})

    def click(action):
        closed, extra = not usb() and car and car['ssh'] == 'closed', {}
        if action == 'ssh-check':
            return check_car(fresh=True)
        if action == 'ssh-open':
            action = car['offer']
        elif not usb() and action != 'reboot':
            if closed:
                return say(tr('need_ssh'), RED)
            if not (fields['password'].get() or args.key):
                password.focus_set()
                return say(tr('need_password'), RED)
        question = 'confirm_' + action.replace('-', '_')
        if question in T and not messagebox.askyesno(APP_NAME, tr(question)):
            return
        if action == 'logs':
            extra['output'] = filedialog.asksaveasfilename(
                defaultextension='.zip', initialfile='nbt-aa-logs-%s.zip' % time.strftime('%Y%m%d-%H%M%S'))
            if not extra['output']:
                return
        if action == 'reboot' and closed:
            extra['password'] = None                  # over the ENET cable, which needs no SSH
        start(action, **extra)

    def start(action, **extra):
        nonlocal working
        job = job_args(action, **extra)
        stick = next((k for k, d in drives.items() if job.drive == k or drive_root(job.drive) == d['root']), None)
        if stick:                                     # from the list, or the same one with Browse
            job.drive = drives[stick]['root']
            if usb() and action in ('install', 'uninstall') and drives[stick]['fs'] != FAT32:
                job.format = messagebox.askyesno(APP_NAME, tr('confirm_format') % stick, icon='warning', default='no')
                if not job.format:
                    return
        title = buttons.get(action, buttons['ssh-open']).cget('text')
        write('\n%s  %s' % (time.strftime('%H:%M:%S'), title), 'head')
        say('%s: %s' % (title, tr('busy')), TEXT)
        working = True
        show()
        bar.start()

        def work():
            lines = ['']

            def line(text):
                lines.append(text)
                messages.put(text)
            try:
                with cable:
                    return True, perform(job, line), lines    # the last line says what was done and what comes next
            except InstallError as exc:
                return False, getattr(exc, 'recovery', None), [str(exc)]
            except Exception as exc:                  # unexpected: show it instead of dying silently
                return False, None, ['%s: %s' % (type(exc).__name__, exc)]
        background(work, lambda outcome: finished(job, *outcome))

    def finished(job, done, value, lines):
        nonlocal working, quiet_until, state_file
        working = False
        bar.stop()
        if done:
            say(lines[-1], GREEN)
        else:
            say('%s: %s' % (tr('error'), lines[-1]), RED)
            write('%s: %s' % (tr('error'), lines[-1]), 'bad')
        if value and job.cli in ('ssh-open', 'ssh-close'):
            state_file = value.get('state_file')      # Close restores the unit this window opened; else a forced close
        if done and job.cli == 'reboot':
            quiet_until = time.monotonic() + 30       # it answers for a moment longer, then not until it is up
        check_car(fresh=True)
        if done and job.method == 'ssh' and job.cli in ('install', 'uninstall') and \
                messagebox.askyesno(APP_NAME, tr('ask_reboot_install' if job.cli == 'install' else 'ask_reboot')):
            start('reboot')

    ways = ttk.Frame(body)
    for way in ('usb', 'ssh'):
        ttk.Radiobutton(ways, text=tr('method_' + way), variable=fields['method'], value=way,
                        command=chosen).pack(side='left', padx=(0, '16p'))
    row(lambda: True, ways)
    drive_box = field('drive', usb, ttk.Button(body, text=tr('browse'), command=lambda: fields['drive'].set(
        filedialog.askdirectory() or fields['drive'].get())))
    car_text, ssh_text = ttk.Label(body, wraplength='290p'), ttk.Label(body, wraplength='140p')
    row(lambda: not usb(), ttk.Label(body, text=tr('car')), car_text)
    row(lambda: not usb(), ttk.Label(body, text='SSH'), ssh_text, side_by_side('ssh-check', 'ssh-open'))
    password = field('password', lambda: not usb())
    row(lambda: True, ttk.Checkbutton(body, text=tr('srm'), variable=srm))
    row(lambda: True, ttk.Checkbutton(body, text=tr('more'), variable=more, command=show))
    field('slot', more.get)
    for key in ('host', 'port', 'user'):
        field(key, lambda: more.get() and not usb())
    buttons['install'] = ttk.Button(body, style='Main.TButton', default='active', command=lambda: click('install'))
    row(lambda: True, buttons['install'])
    row(lambda: True, side_by_side('uninstall', 'logs', 'reboot'))
    result, bar = ttk.Label(body, wraplength='400p'), ttk.Progressbar(body, mode='indeterminate')
    row(lambda: True, result)
    row(lambda: True, ttk.Checkbutton(body, text=tr('details'), variable=details, command=show), bar)
    rows.append((lambda: working, [bar]))
    output = scrolledtext.ScrolledText(body, state='disabled', wrap='word', font=('Consolas', 9), height=14, width=1,
                                       relief='flat', bg='#f6f6f4', fg=GREY)
    output.tag_configure('head', foreground=TEXT, font=('Consolas', 9, 'bold'))
    output.tag_configure('bad', foreground=RED)
    row(details.get, output)

    chosen()
    try:
        window.title('%s  %s' % (window.title(), json.loads(
            (payload_dir() / 'manifest.json').read_text(encoding='utf-8')).get('version', '?')))
    except Exception as exc:
        say('%s: %s' % (tr('error'), exc), RED)
    look()
    pump()
    window.mainloop()


def main():
    parser = argparse.ArgumentParser(description=APP_NAME)
    parser.add_argument('--cli', choices=['install', 'uninstall', 'logs', 'reboot', 'ssh-state', 'ssh-open',
                                           'ssh-close'], help='run without a window')
    parser.add_argument('--host', default=DEFAULT_HOST)
    parser.add_argument('--port', type=int, help='SSH port (default: the first of 22, 31 and 8000 that answers)')
    parser.add_argument('--user', help='SSH user (default: admin on auto-detected port 8000, otherwise root)')
    parser.add_argument('--output', help='logs: target zip file')
    parser.add_argument('--force', action='store_true', help='install: write every file, also the unchanged ones')
    parser.add_argument('--dry-run', action='store_true',
                        help='send only the commands that read; print the ones that would change something')
    parser.add_argument('--method', choices=['ssh', 'usb'],
                        help='ssh (head unit, default with --cli) or usb (write a SWIP update to --drive; reboot without SSH)')
    parser.add_argument('--slot', type=str.lower, choices=['a', 'b', 'auto'],
                        help='install: slot A, B or auto (the one not in use/default)')
    parser.add_argument('--srm', action='store_true',
                        help='install: also write the SRM support (/var/opt/sys/libnbt_aa_guard.so, srm.cfg; hook is in the slot)')
    parser.add_argument('--drive',
                        help='USB method: target drive root (E:) or folder to receive the generated update file')
    parser.add_argument('--format', action='store_true',
                        help='USB method: format the target drive as FAT32 first (erases it)')
    parser.add_argument('--gateway', help='SSH open/close: the ENET gateway IP (default: found by broadcast)')
    parser.add_argument('--state-dir', dest='state_dir',
                        help='SSH open: folder for the saved original-state record (default: ~/.nbt-aacp/ssh-state)')
    parser.add_argument('--state-file', dest='state_file',
                        help='SSH close: restore the exact unit from this saved original-state record')
    # development only: key login and installing below a test directory (e.g. in a QNX build VM)
    parser.add_argument('--key', help=argparse.SUPPRESS)
    parser.add_argument('--root', default='', help=argparse.SUPPRESS)
    args = parser.parse_args()
    args.password = None
    if not args.cli:
        args.method = args.method or 'usb'
        run_gui(args)
        return
    if args.cli == 'logs' or not args.method:
        args.method = 'ssh'
    try:
        no_password = args.cli in ('ssh-state', 'ssh-open', 'ssh-close') or (args.cli == 'reboot' and args.dry_run)
        if args.method == 'ssh' and paramiko and not args.key and not no_password:
            args.port, args.user = ssh_target(args)
            args.password = getpass.getpass('%s %s@%s: ' % (tr('password'), args.user, args.host))
        perform(args, print)
    except InstallError as exc:
        sys.exit('%s: %s' % (tr('error'), exc))


if __name__ == '__main__':
    main()
