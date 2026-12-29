# SPDX-License-Identifier: GPL-3.0-only
# Open and close the NBT's SSH service over ENET diagnostics, end to end: find the gateway, run the UDS
# security sequence, and prove the result on the real port 22. Never report success on a failed step.
#
# This is a Python port of the ENET SSH unlock in Kammelleon's myNBT-iD4-Apps (manager/src/nbt/enet/*.js,
# GPL-3.0-only). The unlock method and the embedded NBT key pair are the work of mmsa-tech (nbt-tool,
# https://github.com/mmsa-tech/nbt-tool); both are reimplemented here. Attribution is in installer/NOTICE.md.
# The seed->key result is verified byte-for-byte against a real ENET capture (see test_ssh_unlock_host.py).
#
# Pure standard library (socket, hashlib, json). No password and no shell: the port-22 check reads only the
# SSH banner. Opening is guarded like the reference tool: a unit that already answers on 22 is left untouched,
# a unit whose state is not a clean debug-off/port-22-refused is not changed, and the original state is written
# to a durable record before anything is opened so a later close can be bound to this exact vehicle.
import hashlib
import json
import os
import re
import socket
import struct
import time
import uuid

HU = 0x63                 # the NBT's diagnostic address behind the gateway
TESTER = 0xF4             # tester (diagnostic source) address
DIAG_PORT = 6801          # HSFZ diagnostics (TCP)
IDENT_PORT = 6811         # HSFZ identification (UDP)
NBT_BTLD = 0x00001275
PENDING_LIMIT = 30.0      # seconds allowed in total while an ECU keeps answering 7F xx 78

SVK_TYPES = {0x01: 'HWEL', 0x02: 'HWAP', 0x03: 'HWFR', 0x04: 'GWTB', 0x05: 'CAFD',
             0x06: 'BTLD', 0x07: 'FLSL', 0x08: 'SWFL', 0x09: 'SWFF', 0x0d: 'SWFK'}

SCHEMA = 'nbt-ssh-state-v1'
PHASES = ['opening', 'opened', 'closing', 'closed']
_VIN = re.compile(r'^[A-HJ-NPR-Z0-9]{17}$')
_IPV4 = re.compile(r'^\d{1,3}(\.\d{1,3}){3}$')
_BANNER = re.compile(r'^SSH-(?:2\.0|1\.99)-[\x21-\x7e]+(?: [\x20-\x7e]*)?$')


class UnlockError(Exception):
    """A step failed; nothing was assumed to have succeeded."""


class LinkError(UnlockError):
    """The ENET link itself is gone, distinct from a silent ECU."""


def _hex(data):
    return ' '.join('%02X' % b for b in bytes(data))


# ----------------------------------------------------------------------------------------- the security-access key
# 1024-bit NBT key pair (BTLD 00001275), big-endian, used as integers for m^EXP mod MOD.
_EXP = int(
    '998856008382ba602b6ca489a9d0778763472ed4924588b9cf551e80642c318e'
    '25833855b6f428d52056176617cbcfd522767d8acdf3e25c0e1ec51eabcffb31'
    '029dfae39af27f6f0dc26ada6cc870aa553c08c09d4e5cfc8d41cab301cca28a'
    'b1a31264e25160071bf038a921ee53599a5bf763dcad2f779809e8db6d2ed8eb', 16)
_MOD = int(
    'e64c8100c54417904122f6ce7eb8b34b14eac63edb684d16b6ffadc096424a55'
    '3844d480926e3d3fb081231923b1b7bfb3b1bc5034edd38a152e27ae01b7f8cb'
    '698f4b1452c247f6722ebcfa2a893294ae4ff2beb2258e9f97ba70b23f472447'
    'fec8233c76494f75dff577a3112f02d5a64bf7a08e9d1e1e4087f880cd835173', 16)


def calculate_key(seed):
    """seed (8 bytes from 71 01 FD 2E) -> the 128-byte key for 31 01 FD 2F."""
    if len(seed) != 8:
        raise UnlockError('The head unit challenge must contain exactly eight seed bytes.')
    message = bytes.fromhex('ffffffff') + struct.pack('>I', NBT_BTLD) + bytes(seed)
    number = int.from_bytes(hashlib.md5(message).digest(), 'little')
    value = pow(number, _EXP, _MOD)
    try:
        result = value.to_bytes(128, 'big')
    except OverflowError:
        raise UnlockError('Security response did not fit the expected key length.')
    # the gateway reads the result as 32-bit words in reverse order; bytes within each word stay put
    return b''.join(result[i:i + 4] for i in range(124, -1, -4))


# ----------------------------------------------------------------------------------------------------- HSFZ framing
def _encode(control, body):
    return struct.pack('>IH', len(body), control) + bytes(body)


def _diag_request(target, uds):
    return _encode(0x0001, bytes([TESTER, target]) + bytes(uds))


# -------------------------------------------------------------------------------------------- gateway and transport
def enet_source(host):
    """Local 169.254.x.x address facing the NBT (None if the route points elsewhere), so packets leave on the
    ENET adapter rather than Wi-Fi."""
    try:
        probe = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        probe.connect((host, 9))
        ip = probe.getsockname()[0]
        probe.close()
        return ip if ip.startswith('169.254.') else None
    except OSError:
        return None


def discover_gateway(source, timeout=2.0):
    """HSFZ identification broadcast on UDP 6811 -> the gateway's IP (DIAGADR 10 only), or None. More than one
    distinct gateway answering is refused, so a cable on two vehicles cannot pick the wrong one (as the reference)."""
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    if source:
        try:
            sock.bind((source, 0))
        except OSError:
            pass
    deadline = time.monotonic() + timeout
    gateways = []
    sent = 0
    try:
        for target in ('255.255.255.255', '169.254.255.255'):
            try:
                sock.sendto(_encode(0x0011, b''), (target, IDENT_PORT))
                sent += 1
            except OSError:
                pass                      # no route on this adapter: the other target, or no gateway at all
        if not sent:
            return None
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                break
            sock.settimeout(remaining)
            try:
                message, addr = sock.recvfrom(1024)
            except socket.timeout:
                break
            if len(message) < 6 or struct.unpack('>H', message[4:6])[0] != 0x0011:
                continue
            if struct.unpack('>I', message[0:4])[0] != len(message) - 6:
                continue            # a malformed reply could otherwise inject a gateway
            text = message[6:].decode('latin1')
            at = text.find('DIAGADR')
            if at >= 0 and text[at + 7:at + 9] == '10' and addr[0] not in gateways:
                gateways.append(addr[0])
    finally:
        sock.close()
    if len(gateways) > 1:
        raise UnlockError('More than one ENET gateway answered (%s). Connect only the intended vehicle.'
                          % ', '.join(sorted(gateways)))
    return gateways[0] if gateways else None


class UdsClient:
    """One TCP/6801 session to the gateway. request() routes a UDS payload to an ECU by its target byte and
    waits for the final reply; a 7F xx 78 'response pending' extends the wait, a lost link is reported as such."""

    def __init__(self, gateway, source=None, timeout=6.0):
        try:
            self.sock = socket.create_connection((gateway, DIAG_PORT), timeout=timeout,
                                                 source_address=(source, 0) if source else None)
        except OSError as exc:
            raise LinkError('No ENET connection to %s:%d (%s).' % (gateway, DIAG_PORT, exc))
        self.gateway = gateway
        self.buffer = b''

    def close(self):
        try:
            self.sock.close()
        except OSError:
            pass

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()

    def _next_frame(self, deadline):
        while True:
            while len(self.buffer) >= 6:
                length = struct.unpack('>I', self.buffer[0:4])[0]
                if length > 65536:
                    raise UnlockError('Invalid HSFZ frame from the gateway.')
                if len(self.buffer) < 6 + length:
                    break
                control = struct.unpack('>H', self.buffer[4:6])[0]
                body = self.buffer[6:6 + length]
                self.buffer = self.buffer[6 + length:]
                return control, body
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                return None
            self.sock.settimeout(remaining)
            try:
                chunk = self.sock.recv(4096)
            except socket.timeout:
                return None
            except OSError as exc:
                raise LinkError('ENET link lost (%s).' % exc)
            if not chunk:
                raise LinkError('The gateway closed the ENET connection.')
            self.buffer += chunk

    def request(self, target, uds, p2=6.0):
        uds = bytes(uds)
        sid = uds[0]
        positive = (uds[0] + 0x40) & 0xff
        label = _hex(uds[:4]) + (' ...' if len(uds) > 4 else '')   # never the whole payload: the key stays out of logs
        self.buffer = b''                                          # anything buffered while idle is not this reply
        try:
            self.sock.sendall(_diag_request(target, uds))
        except OSError as exc:
            raise LinkError('ENET link lost (%s).' % exc)
        deadline = time.monotonic() + p2
        hard = time.monotonic() + max(p2, PENDING_LIMIT)
        while True:
            frame = self._next_frame(min(deadline, hard))
            if frame is None:
                raise UnlockError('No answer from ECU 0x%X to %s.' % (target, label))
            control, body = frame
            if 0x0040 <= control <= 0x00ff:
                raise UnlockError('Gateway HSFZ error 0x%04x for %s.' % (control, label))
            if control != 0x0001 or len(body) < 3 or body[0] != target or body[1] != TESTER:
                continue                                           # ack, status, or another ECU
            resp = body[2:]
            if resp == uds:
                continue                                           # echo of the request
            if time.monotonic() >= hard:
                raise UnlockError('No answer from ECU 0x%X to %s.' % (target, label))
            if len(resp) >= 3 and resp[0] == 0x7f and resp[1] == sid and resp[2] == 0x78:
                deadline = min(time.monotonic() + p2, hard)        # response pending
                continue
            if resp[0] != positive and not (len(resp) >= 2 and resp[0] == 0x7f and resp[1] == sid):
                continue                                           # a late answer to an earlier request
            return resp


# ------------------------------------------------------------------------------------------------- the UDS sequence
def _label(entry):
    kind, number, version = entry
    name = SVK_TYPES.get(kind, 'TYPE_%x' % kind)
    return '%s_%08x_%s' % (name, number, '_'.join(str(v) for v in version))


def parse_svk(response):
    """F101: a seven-byte header, optional padding, then count * eight-byte software records."""
    if len(response) < 3 or response[0] != 0x62 or response[1] != 0xf1 or response[2] != 0x01:
        raise UnlockError('Identification response is not DID F101.')
    body = response[3:]
    if len(body) < 7:
        raise UnlockError('Truncated identification (SVK) header.')
    count = struct.unpack('>H', body[2:4])[0]
    if count < 1 or count > 512 or len(body) < 7 + count * 8:
        raise UnlockError('Invalid identification record count.')
    start = len(body) - count * 8
    if start - 7 > 64:
        raise UnlockError('Unrecognized identification header length.')
    entries = []
    for offset in range(start, len(body), 8):
        item = body[offset:offset + 8]
        entries.append((item[0], struct.unpack('>I', item[1:5])[0], (item[5], item[6], item[7])))
    btld = [e for e in entries if e[0] == 0x06]
    if len(btld) != 1 or btld[0][1] != NBT_BTLD:
        raise UnlockError('Only the original NBT (BTLD 00001275) is supported; this unit is different.')
    if not any(e[0] == 0x01 for e in entries):
        raise UnlockError('Identification has no hardware record; the head unit cannot be verified.')
    return entries


def _same_identity(a, b):
    return len(a) == len(b) and all(_label(x) == _label(y) for x, y in zip(a, b))


def identify(client):
    return parse_svk(client.request(HU, [0x22, 0xf1, 0x01]))


def read_hu_ip(client, pc_addresses=()):
    response = client.request(HU, [0x22, 0x17, 0x2a])
    if len(response) < 8 or response[0] != 0x62 or response[1] != 0x17 or response[2] != 0x2a or response[3] != 0:
        raise UnlockError('Unrecognized head-unit IP response.')
    octets = [response[4], response[5], response[6], response[7]]
    ip = '.'.join(str(o) for o in octets)
    # the port-22 check must reach the head unit, never this machine or a broadcast
    if octets[0] in (0, 127) or octets[0] >= 224 or all(o == 255 for o in octets):
        raise UnlockError('The head unit reported a non-routable IP (%s).' % ip)
    if ip in pc_addresses:
        raise UnlockError("The head unit reported this PC's own address (%s); the port check would not reach "
                          'the vehicle.' % ip)
    return ip


def read_vin(client):
    response = client.request(HU, [0x22, 0xf1, 0x90])
    if len(response) < 3 or response[0] != 0x62 or response[1] != 0xf1 or response[2] != 0x90:
        raise UnlockError('VIN response is not DID F190.')
    vin = response[3:].decode('latin1')
    if not _VIN.match(vin):
        raise UnlockError('Unrecognized VIN response.')
    return vin


def read_debug_state(client):
    """0 = debug package off (SSH closed), 1 = on (SSH open), 0xFF = undefined."""
    response = client.request(HU, [0x31, 0x03, 0xa0, 0xb0])
    if (len(response) != 5 or response[0] != 0x71 or response[1] != 0x03 or response[2] != 0xa0 or
            response[3] != 0xb0 or response[4] not in (0x00, 0x01, 0xff)):
        raise UnlockError('Unrecognized debug-state response: ' + _hex(response))
    return response[4]


def _expect_routine(response, routine):
    want = bytes([0x71, 0x01, routine >> 8, routine & 0xff])
    if response != want:
        raise UnlockError('Routine %X did not confirm; no success assumed: %s' % (routine, _hex(response)))


def _extended_session(client):
    session = client.request(HU, [0x10, 0x03])
    if session[0] != 0x50 or session[1] != 0x03 or len(session) not in (2, 6):
        raise UnlockError('The head unit refused the extended diagnostic session.')


def open_ssh(client, expected, log=lambda _m: None):
    """FD2E challenge -> seed -> key -> FD2F response -> FDAC open. Identity is re-read and must not have moved.
    A positive reply to FDAC is not an open port: the caller must still verify a real SSH banner."""
    for _ in range(2):
        if not _same_identity(identify(client), expected):
            raise UnlockError('The head unit identity changed; the unlock was not started.')
    _extended_session(client)
    challenge = client.request(HU, [0x31, 0x01, 0xfd, 0x2e, 0xff, 0xff, 0xff, 0xff])
    if (len(challenge) != 12 or challenge[0] != 0x71 or challenge[1] != 0x01 or
            challenge[2] != 0xfd or challenge[3] != 0x2e):
        raise UnlockError('Unexpected challenge layout; no security response was sent.')
    seed = challenge[4:]
    log('Seed received; computing the security response.')
    key = calculate_key(seed)
    submit = bytes([0x31, 0x01, 0xfd, 0x2f, 0x00, 0x00, 0x00, 0x20]) + key
    _expect_routine(client.request(HU, submit), 0xfd2f)
    log('Security response accepted; opening the SSH service.')
    _expect_routine(client.request(HU, [0x31, 0x01, 0xfd, 0xac]), 0xfdac)


def close_ssh(client):
    """Restore the service to off; the caller verifies debug=0 and a refused port 22 afterwards."""
    _extended_session(client)
    _expect_routine(client.request(HU, [0x31, 0x01, 0xa0, 0xb0]), 0xa0b0)


# -------------------------------------------------------------------------------------------- the real port-22 check
def tcp_state(host, port=22, source=None, timeout=3.0, _connect=socket.create_connection):
    """'open' | 'refused' | 'unknown' -- only an explicit refusal proves there is no listener."""
    try:
        sock = _connect((host, port), timeout=timeout, source_address=(source, 0) if source else None)
        sock.close()
        return 'open'
    except ConnectionRefusedError:
        return 'refused'
    except OSError:
        return 'unknown'


def probe_ssh(host, port=22, source=None, timeout=3.0, _connect=socket.create_connection):
    """Read the server identification line only; reject anything that is not a valid SSH banner. No password."""
    try:
        sock = _connect((host, port), timeout=timeout, source_address=(source, 0) if source else None)
    except OSError as exc:
        raise UnlockError('SSH %s:%d unavailable (%s).' % (host, port, exc))
    data = b''
    deadline = time.monotonic() + timeout
    try:
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise UnlockError('SSH identification timed out at %s:%d.' % (host, port))
            sock.settimeout(remaining)
            try:
                chunk = sock.recv(4096)
            except socket.timeout:
                raise UnlockError('SSH identification timed out at %s:%d.' % (host, port))
            if not chunk:
                raise UnlockError('The connection to %s:%d closed before an SSH banner.' % (host, port))
            data += chunk
            while True:
                end = data.find(b'\n')
                if end == -1:
                    if len(data) > 8192:
                        raise UnlockError('Oversized SSH identification from %s.' % host)
                    break
                if end > 254:                              # RFC 4253: line <= 255 with CRLF
                    raise UnlockError('Invalid SSH identification from %s.' % host)
                line = data[:end].decode('latin1').rstrip('\r')
                data = data[end + 1:]
                if not line.startswith('SSH-'):
                    continue                               # a pre-identification line
                if not _BANNER.match(line):
                    raise UnlockError('Invalid SSH identification from %s.' % host)
                return line
    finally:
        try:
            sock.close()
        except OSError:
            pass


def wait_for_ssh(host, wait=30.0, timeout=3.0, source=None, _connect=socket.create_connection):
    deadline = time.monotonic() + wait
    last = 'no attempt'
    while True:
        try:
            step = min(timeout, max(0.05, deadline - time.monotonic()))
            return probe_ssh(host, source=source, timeout=step, _connect=_connect)
        except UnlockError as exc:
            last = str(exc)
        if time.monotonic() >= deadline:
            raise UnlockError('SSH did not come up: ' + last)
        time.sleep(0.5)


# -------------------------------------------------------------------------- the durable original-state record (PC)
def state_path(folder, now=None):
    now = now or (lambda: time.gmtime())
    stamp = time.strftime('%Y%m%dT%H%M%SZ', now())
    return os.path.join(folder, '%s_%s.json' % (stamp, uuid.uuid4().hex))


def valid_record(record):
    return (isinstance(record, dict) and record.get('schema') == SCHEMA and record.get('debug_initial') == 0 and
            record.get('ssh_tcp_initial') == 'refused' and record.get('phase') in PHASES and
            isinstance(record.get('identity'), list) and len(record['identity']) > 0 and
            all(isinstance(x, str) and x for x in record['identity']) and
            isinstance(record.get('vin'), str) and bool(_VIN.match(record['vin'])) and
            isinstance(record.get('hu_ip'), str) and bool(_IPV4.match(record['hu_ip'])))


def _persisted_phase(path):
    try:
        with open(path, 'r', encoding='utf-8') as handle:
            text = handle.read()
    except FileNotFoundError:
        return None
    except OSError as exc:
        raise UnlockError('Could not read the existing SSH state record: %s' % exc)
    try:
        phase = json.loads(text).get('phase')
    except ValueError:
        return None
    return PHASES.index(phase) if phase in PHASES else None


def save_state(path, record, create=False, advance_only=False):
    """create=True refuses to overwrite the original-state file (written exactly once); create=False atomically
    replaces it for a later phase. A phase update never moves the record backward."""
    folder = os.path.dirname(path) or '.'
    if not create:
        already = _persisted_phase(path)
        if already is not None:
            target = PHASES.index(record['phase'])
            if advance_only and target <= already:
                return
            if target < already:
                raise UnlockError('A newer SSH state (%s) is already recorded; not moving it back to %s.'
                                  % (PHASES[already], record['phase']))
    try:
        os.makedirs(folder, exist_ok=True)
    except OSError as exc:
        raise UnlockError('Could not write the SSH state record on the PC: %s' % exc)
    blob = (json.dumps(record, indent=2) + '\n').encode('utf-8')
    if create:
        try:
            fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        except FileExistsError:
            raise UnlockError('An original-state file already exists; it will not be overwritten.')
        except OSError as exc:
            raise UnlockError('Could not write the SSH state record on the PC: %s' % exc)
        with os.fdopen(fd, 'wb') as handle:
            handle.write(blob)
        return
    temp = os.path.join(folder, uuid.uuid4().hex + '.tmp')
    try:
        with open(temp, 'wb') as handle:
            handle.write(blob)
        os.replace(temp, path)
    except OSError as exc:
        try:
            os.unlink(temp)
        except OSError:
            pass
        raise UnlockError('Could not write the SSH state record on the PC: %s' % exc)


def load_state(path):
    try:
        with open(path, 'r', encoding='utf-8') as handle:
            record = json.loads(handle.read())
    except (OSError, ValueError):
        raise UnlockError('Cannot read the original-state record; a restore is blocked.')
    if not valid_record(record):
        raise UnlockError('No eligible original-state record from this application; a restore is blocked.')
    return record


# ------------------------------------------------------------------------------------------------- the operations
def _pc_addresses(given):
    if given is not None:
        return list(given)
    out = []
    try:
        for info in socket.getaddrinfo(socket.gethostname(), None, socket.AF_INET):
            out.append(info[4][0])
    except OSError:
        pass
    return out


def _with_gateway(gateway_ip, source, log, use, discover=discover_gateway, connect=None):
    link = source
    ip = gateway_ip
    if not ip:
        log('Looking for the ENET gateway...')
        ip = discover(source)
        if not ip:
            raise UnlockError('No ENET gateway (DIAGADR 10) answered. Cable connected and ignition on?')
        log('Gateway found at %s%s.' % (ip, ' via ' + link if link else ''))
    client = (connect(ip, link) if connect else UdsClient(ip, link))
    try:
        return use(client, ip, link)
    finally:
        client.close()


def ssh_state(host=None, gateway_ip=None, source=None, log=lambda _m: None,
              pc_addresses=None, tcp=tcp_state, discover=discover_gateway, connect=None):
    """Read what the unit is and whether SSH is already up, changing nothing."""
    source = source if source is not None else (enet_source(host) if host else None)

    def use(client, ip, link):
        identity = identify(client)
        hu_ip = read_hu_ip(client, _pc_addresses(pc_addresses))
        vin = read_vin(client)
        debug = read_debug_state(client)
        port = tcp(hu_ip, source=link)
        return {'hu_ip': hu_ip, 'vin': vin, 'debug': debug, 'port': port,
                'identity': [_label(e) for e in identity], 'gateway': ip, 'link': link}

    return _with_gateway(gateway_ip, source, log, use, discover, connect)


def unlock_ssh(host=None, gateway_ip=None, source=None, state_dir=None, state_file=None, log=lambda _m: None,
               pc_addresses=None, tcp=tcp_state, probe=probe_ssh, verify=wait_for_ssh,
               persist=save_state, discover=discover_gateway, connect=None, now=None):
    """Open SSH, then verify a real SSH banner answers on the head-unit IP."""
    source = source if source is not None else (enet_source(host) if host else None)
    now = now or (lambda: time.gmtime())
    stamp = lambda: time.strftime('%Y-%m-%dT%H:%M:%SZ', now())

    def record_path():
        if state_file:
            return state_file
        if state_dir:
            return state_path(state_dir, now)
        raise UnlockError('A state directory is required to open SSH so the original state can be restored.')

    def use(client, ip, link):
        identity = identify(client)
        labels = [_label(e) for e in identity]
        hu_ip = read_hu_ip(client, _pc_addresses(pc_addresses))
        # a unit that already serves SSH is left untouched; an open port that is not SSH is reported, not changed
        port = tcp(hu_ip, source=link)
        if port == 'open':
            try:
                banner = probe(hu_ip, source=link)
            except UnlockError as exc:
                raise UnlockError('Port 22 on %s accepts connections but did not present an SSH banner; this '
                                  'unit was not changed. %s' % (hu_ip, exc))
            log('SSH already answers on %s; no unlock commands were sent.' % hu_ip)
            return {'hu_ip': hu_ip, 'identity': labels, 'already_open': True, 'banner': banner}
        vin = read_vin(client)
        debug = read_debug_state(client)
        if debug != 0x00 or port != 'refused':
            raise UnlockError('Opening blocked: the unit must start from debug off (00) and port 22 explicitly '
                              'refused; a pre-existing or unknown state is not changed (debug=%x, port=%s).'
                              % (debug, port))
        path = record_path()
        record = {'schema': SCHEMA, 'created_utc': stamp(), 'vin': vin, 'identity': labels, 'gateway': ip,
                  'hu_ip': hu_ip, 'debug_initial': 0, 'ssh_tcp_initial': 'refused', 'phase': 'opening'}
        persist(path, record, create=True)                 # written before opening; refuses to overwrite
        log('Original state saved before opening: ' + path)
        try:
            open_ssh(client, identity, log)
        except UnlockError as exc:
            fail = UnlockError('The open sequence failed after it began, so SSH may now be open on %s. Run Check '
                               'SSH, then Close SSH to close the unit if needed. %s' % (hu_ip, exc))
            fail.recovery = {'hu_ip': hu_ip, 'vin': vin, 'identity': labels, 'state_file': path}
            raise fail
        return {'hu_ip': hu_ip, 'vin': vin, 'identity': labels, 'already_open': False,
                'link': link, 'path': path, 'record': record}

    outcome = _with_gateway(gateway_ip, source, log, use, discover, connect)
    if outcome.get('already_open'):
        return {'hu_ip': outcome['hu_ip'], 'identity': outcome['identity'], 'already_open': True,
                'banner': outcome['banner']}
    log('UDS reported the service open; verifying port 22...')
    try:
        banner = verify(outcome['hu_ip'], source=outcome['link'])
    except UnlockError as exc:
        fail = UnlockError('The unit accepted the open sequence but SSH was not confirmed on %s; it may still be '
                           'coming up. %s' % (outcome['hu_ip'], exc))
        fail.recovery = {'hu_ip': outcome['hu_ip'], 'vin': outcome['vin'],
                         'identity': outcome['identity'], 'state_file': outcome['path']}
        raise fail
    try:                                                   # a failed phase write must not undo a real open
        updated = dict(outcome['record'], phase='opened', opened_utc=stamp())
        persist(outcome['path'], updated)
    except UnlockError as exc:
        log('Warning: SSH is open but the saved state could not be updated: %s' % exc)
    log('SSH is up: ' + banner)
    return {'hu_ip': outcome['hu_ip'], 'vin': outcome['vin'], 'identity': outcome['identity'],
            'banner': banner, 'state_file': outcome['path']}


def restore_ssh(host=None, gateway_ip=None, source=None, state_file=None, log=lambda _m: None,
                pc_addresses=None, tcp=tcp_state, persist=save_state, load=load_state,
                discover=discover_gateway, connect=None, now=None):
    """Close SSH and verify debug=0 with a refused port 22, bound to the saved original-state record."""
    source = source if source is not None else (enet_source(host) if host else None)
    now = now or (lambda: time.gmtime())
    stamp = lambda: time.strftime('%Y-%m-%dT%H:%M:%SZ', now())
    if not state_file:
        raise UnlockError('Restoring SSH needs the saved original-state record file of the unit that was opened.')
    record = load(state_file)
    reached = [False]

    def use(client, ip, link):
        identity = [_label(e) for e in identify(client)]
        vin = read_vin(client)
        if record['vin'] != vin or record['identity'] != identity:
            raise UnlockError('The connected head unit does not match the one that was opened.')
        reached[0] = True
        hu_ip = read_hu_ip(client, _pc_addresses(pc_addresses))   # not the record's: the NBT can take another after a restart
        current = read_debug_state(client)
        if current == 0xff:
            raise UnlockError('The head unit reports an undefined debug state; no close was sent.')
        if record['phase'] == 'closed' and current != 0x00:
            raise UnlockError('This record was already restored; a later activation is not owned by this operation.')
        changed = False
        try:
            if current == 0x01:
                persist(state_file, dict(record, phase='closing'))
                log('Closing the SSH service...')
                changed = True
                close_ssh(client)
            if read_debug_state(client) != 0x00:
                raise UnlockError('The head unit did not report SSH as closed.')
            port = tcp(hu_ip, source=link)
            if port != 'refused':
                raise UnlockError('Port 22 still accepts connections after closing; SSH is not confirmed closed.'
                                  if port == 'open' else 'Could not confirm port 22 is refused (state: %s).' % port)
            if read_vin(client) != vin or [_label(e) for e in identify(client)] != identity:
                raise UnlockError('The head unit changed during the close; the result is not trusted.')
            log('SSH is closed (port 22 refused).')
            return {'hu_ip': hu_ip, 'vin': vin, 'port': port, 'identity': identity}
        except UnlockError as exc:
            if changed or record['phase'] == 'closing':
                raise UnlockError('The close attempt could not be verified, so SSH may still be open on %s. Check '
                                  'again before trusting it. %s' % (hu_ip, exc))
            raise

    try:
        result = _with_gateway(gateway_ip, source, log, use, discover, connect)
    except UnlockError as exc:
        if record['phase'] == 'closing' and 'may still be open' not in str(exc).lower():
            raise UnlockError('A previous close of this unit was never confirmed, so SSH may still be open; %s%s'
                              % ('the unit was reached but the close could not be confirmed. ' if reached[0]
                                 else 'the unit could not be reached to check again. ', exc))
        raise
    if record['phase'] != 'closed':
        try:
            persist(state_file, dict(record, phase='closed', closed_utc=record.get('closed_utc') or stamp()),
                    advance_only=True)
        except UnlockError as exc:
            raise UnlockError('SSH is closed and verified on this unit, but the state record could not be updated, '
                              'so it still reads an unfinished state. The close is complete; fix the PC-side '
                              'record. %s' % exc)
    return result


def force_close_ssh(host=None, gateway_ip=None, source=None, expected=None, log=lambda _m: None,
                    pc_addresses=None, tcp=tcp_state, probe=probe_ssh, discover=discover_gateway, connect=None):
    """Close SSH on a unit this application did not open: no saved state, so force only the stock locked state
    (debug off, port 22 refused). Acts only on a cleanly open unit; re-verifies gateway, link and unit first."""
    source = source if source is not None else (enet_source(host) if host else None)
    expected = expected or {}

    def use(client, ip, link):
        if expected.get('gateway') and ip != expected['gateway']:
            raise UnlockError('The ENET gateway changed since the check; no close was sent.')
        if expected.get('link') and link != expected['link']:
            raise UnlockError('The network adapter changed since the check; no close was sent.')
        identity = [_label(e) for e in identify(client)]
        vin = read_vin(client)
        hu_ip = read_hu_ip(client, _pc_addresses(pc_addresses))
        if vin != expected.get('vin') or hu_ip != expected.get('hu_ip') or identity != expected.get('identity'):
            raise UnlockError('The connected head unit does not match the one that was checked; no close was sent.')
        debug = read_debug_state(client)
        if debug == 0xff:
            raise UnlockError('The head unit reports an undefined debug state; no close was sent.')
        port = tcp(hu_ip, source=link)
        if debug == 0x00 and port == 'refused':
            log('SSH is already closed on %s (debug off, port 22 refused); nothing was sent.' % hu_ip)
            return {'hu_ip': hu_ip, 'vin': vin, 'identity': identity, 'port': port, 'already_closed': True}
        if debug != 0x01 or port != 'open':
            raise UnlockError('The unit is not in a clean open state (debug=%x, port=%s); no close was sent.'
                              % (debug, port))
        try:
            probe(hu_ip, source=link)
        except UnlockError as exc:
            raise UnlockError('Port 22 on %s accepts connections but did not present an SSH banner; this unit was '
                              'not changed. %s' % (hu_ip, exc))
        log('Forcing the SSH service off...')
        try:
            close_ssh(client)
            if read_debug_state(client) != 0x00:
                raise UnlockError('The head unit did not report SSH as closed.')
            after = tcp(hu_ip, source=link)
            if after != 'refused':
                raise UnlockError('Port 22 still accepts connections after closing; SSH is not confirmed closed.'
                                  if after == 'open' else 'Could not confirm port 22 is refused (state: %s).' % after)
            if (read_vin(client) != vin or [_label(e) for e in identify(client)] != identity or
                    read_hu_ip(client, _pc_addresses(pc_addresses)) != hu_ip):
                raise UnlockError('The head unit changed during the close; the result is not trusted.')
            log('SSH is closed (port 22 refused).')
            return {'hu_ip': hu_ip, 'vin': vin, 'identity': identity, 'port': after}
        except UnlockError as exc:
            raise UnlockError('The forced close could not be confirmed, so SSH may still be open on %s. Run Check '
                              'SSH before trusting it. %s' % (hu_ip, exc))

    return _with_gateway(gateway_ip, source, log, use, discover, connect)
