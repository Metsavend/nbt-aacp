#!/usr/bin/env python3
"""Read the fault memory (DTCs) of the car's control units over ENET. READ ONLY: it sends nothing but UDS 19 02
(ReadDTCInformation, reportDTCByStatusMask) and, with --ident, 22 F1 90 (read VIN). It never clears codes, never changes
a diagnostic session and never writes anything. Python 3 standard library only.

    python read_dtc.py                    find the gateway (HSFZ 6811 broadcast), read the usual F-series units
    python read_dtc.py --host IP          skip discovery, use this gateway address
    python read_dtc.py --all              ask every address 0x00..0x7F (slower, finds units missing from the list)
    python read_dtc.py --ecu 12 60        only these addresses (hex)
    python read_dtc.py --out faults.txt   also write the result to a file
    python read_dtc.py --names names.csv  descriptions for known codes: lines "code;text" or "ecu;code;text" (hex)

Same HSFZ framing as scripts/nbt_reset.py:
    u32 payload length | u16 control (0x0001 diagnostic, 0x0002 ack) | u8 source | u8 target | UDS bytes
Run it with the car parked, ignition on (engine off is fine). The descriptions of BMW's codes are in BMW's own
databases and are not public: the script shows the code (e.g. 480A12) and its status, plus your own names file.
"""
import argparse
import socket
import struct
import sys
import time

TESTER = 0xF4
HSFZ_PORT = 6801
IDENT_PORT = 6811

# Usual diagnostic addresses in F-series cars (F10/F11 and relatives). Names are for orientation only: which units a
# car has depends on its equipment. --all asks every address instead.
KNOWN_ECUS = {
    0x01: "ACSM (airbags)",
    0x10: "ZGM (central gateway)",
    0x12: "DME (engine)",
    0x13: "DME2 (engine, 2nd bank)",
    0x18: "EGS (gearbox)",
    0x1C: "ICM (chassis management)",
    0x29: "DSC (stability control)",
    0x30: "EPS (steering)",
    0x3D: "HUD (head-up display)",
    0x40: "CAS (car access)",
    0x56: "FZD (roof functions)",
    0x5D: "KAFAS (camera)",
    0x60: "KOMBI (instrument cluster)",
    0x63: "NBT / CIC (head unit)",
    0x64: "PDC (park distance)",
    0x67: "ZBE (iDrive controller)",
    0x72: "FRM (footwell module)",
    0x73: "CID (central display)",
    0x78: "IHKA (climate)",
}

# ISO 14229 DTC status bits
STATUS_BITS = [
    (0x01, "testFailed"),            # failing right now
    (0x02, "failedThisCycle"),
    (0x04, "pending"),
    (0x08, "confirmed"),             # stored
    (0x10, "notCompletedSinceClear"),
    (0x20, "failedSinceClear"),
    (0x40, "notCompletedThisCycle"),
    (0x80, "warningLamp"),
]

NRC = {0x10: "general reject", 0x11: "service not supported", 0x12: "sub-function not supported",
       0x13: "wrong length", 0x22: "conditions not correct", 0x31: "request out of range",
       0x33: "security access denied", 0x7E: "not supported in this session", 0x7F: "not supported in this session"}


def enet_source():
    """Local 169.254.x.x address the ENET cable uses (None if the route points elsewhere, e.g. a VPN)."""
    try:
        probe = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        probe.connect(("169.254.1.1", 9))
        ip = probe.getsockname()[0]
        probe.close()
        if ip.startswith("169.254."):
            return ip
    except OSError:
        pass
    return None


def discover(src, timeout=4.0):
    """HSFZ identification broadcast -> (gateway IP, VIN) or (None, None)."""
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    if src:
        try:
            s.bind((src, 0))
        except OSError:
            pass
    s.settimeout(timeout)
    try:
        s.sendto(struct.pack(">IH", 0, 0x0011), ("169.254.255.255", IDENT_PORT))
        data, addr = s.recvfrom(512)
    except (socket.timeout, OSError):
        return None, None
    finally:
        s.close()
    ident = data[6:].decode("latin1", "replace")
    vin = ident.split("BMWVIN", 1)[1][:17] if "BMWVIN" in ident else "?"
    return addr[0], vin


class Hsfz:
    def __init__(self, host, src, timeout):
        self.timeout = timeout
        self.sock = socket.create_connection((host, HSFZ_PORT), timeout=timeout,
                                             source_address=(src, 0) if src else None)
        self.buf = b""

    def close(self):
        self.sock.close()

    def _frame(self, deadline):
        """One HSFZ frame (control, body) or None when the deadline passes."""
        while True:
            if len(self.buf) >= 6:
                length, ctrl = struct.unpack(">IH", self.buf[:6])
                if len(self.buf) >= 6 + length:
                    body = self.buf[6:6 + length]
                    self.buf = self.buf[6 + length:]
                    return ctrl, body
            left = deadline - time.time()
            if left <= 0:
                return None
            self.sock.settimeout(left)
            try:
                chunk = self.sock.recv(4096)
            except socket.timeout:
                return None
            if not chunk:
                raise ConnectionError("gateway closed the connection")
            self.buf += chunk

    def request(self, ecu, uds, wait=None):
        """Send one UDS request to ecu; returns the UDS answer bytes, or None (no unit / no answer)."""
        wait = wait or self.timeout
        payload = bytes([TESTER, ecu]) + bytes(uds)
        self.sock.sendall(struct.pack(">IH", len(payload), 0x0001) + payload)
        deadline = time.time() + wait
        while True:
            f = self._frame(deadline)
            if f is None:
                return None
            ctrl, body = f
            if ctrl == 0x0002:                      # the gateway's ack of our request
                continue
            if ctrl != 0x0001:                      # HSFZ error (e.g. unknown target): no such unit
                return None
            if len(body) < 3 or body[0] != ecu or body[1] != TESTER:
                continue                            # an answer of someone else (late answer of an earlier unit)
            ans = body[2:]
            if len(ans) >= 3 and ans[0] == 0x7F and ans[1] == uds[0] and ans[2] == 0x78:
                deadline = time.time() + max(wait, 5.0)   # responsePending: the unit needs longer
                continue
            return ans


def status_text(st):
    words = [name for bit, name in STATUS_BITS if st & bit]
    state = "ACTIVE" if st & 0x01 else ("stored" if st & 0x08 else ("pending" if st & 0x04 else "inactive"))
    return state, ",".join(words) or "-"


def load_names(path):
    names = {}
    if not path:
        return names
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            parts = [p.strip() for p in line.split(";")]
            try:
                if len(parts) >= 3:
                    names[(int(parts[0], 16), parts[1].upper())] = parts[2]
                elif len(parts) == 2:
                    names[(None, parts[0].upper())] = parts[1]
            except ValueError:
                pass
    return names


def read_unit(hs, ecu, wait):
    """-> ("none", None) | ("error", text) | ("ok", [(code, status), ...])"""
    ans = hs.request(ecu, [0x19, 0x02, 0xFF], wait)
    if ans is None:
        return "none", None
    if ans[0] == 0x7F:
        nrc = ans[2] if len(ans) > 2 else 0
        return "error", "refused: 7F 19 %02X (%s)" % (nrc, NRC.get(nrc, "?"))
    if len(ans) < 3 or ans[0] != 0x59 or ans[1] != 0x02:
        return "error", "unexpected answer: %s" % ans.hex(" ")
    recs = ans[3:]
    out = []
    for i in range(0, len(recs) - 3, 4):
        code = recs[i:i + 3].hex().upper()
        out.append((code, recs[i + 3]))
    return "ok", out


def main():
    ap = argparse.ArgumentParser(description="Read the fault memory of the car's control units (read only).")
    ap.add_argument("--host", help="gateway IP (default: discover with the 6811 broadcast)")
    ap.add_argument("--src", help="local ENET address to send from (default: found automatically)")
    ap.add_argument("--all", action="store_true", help="ask every address 0x00..0x7F instead of the usual list")
    ap.add_argument("--ecu", nargs="+", help="only these addresses (hex), e.g. --ecu 12 60")
    ap.add_argument("--timeout", type=float, default=1.5, help="seconds to wait for each unit (default 1.5)")
    ap.add_argument("--ident", action="store_true", help="also read each unit's VIN (22 F1 90)")
    ap.add_argument("--out", help="also write the result to this text file")
    ap.add_argument("--names", help="CSV with descriptions: 'code;text' or 'ecu;code;text' (hex)")
    a = ap.parse_args()

    names = load_names(a.names)
    src = a.src or enet_source()
    host, vin = a.host, None
    if not host:
        host, vin = discover(src)
        if not host:
            print("no gateway found: check the ENET cable and ignition, or pass --host with the gateway IP")
            return 1
    if a.ecu:
        units = [int(x, 16) for x in a.ecu]
    elif a.all:
        units = list(range(0x00, 0x80))
    else:
        units = sorted(KNOWN_ECUS)

    lines = []

    def say(s=""):
        print(s)
        lines.append(s)

    say("gateway %s%s, %s" % (host, (", VIN " + vin) if vin else "", time.strftime("%Y-%m-%d %H:%M:%S")))
    print("connecting from %s" % (src or "the default route"))
    hs = Hsfz(host, src, a.timeout)
    found = with_faults = total = 0
    try:
        for ecu in units:
            name = KNOWN_ECUS.get(ecu, "unit")
            sys.stdout.write("  %02X %-28s ... " % (ecu, name))
            sys.stdout.flush()
            kind, res = read_unit(hs, ecu, a.timeout)
            if kind == "none":
                print("no answer")
                continue
            found += 1
            extra = ""
            if a.ident:
                v = hs.request(ecu, [0x22, 0xF1, 0x90], a.timeout)
                if v and v[:3] == bytes([0x62, 0xF1, 0x90]):
                    extra = "  VIN " + v[3:].decode("latin1", "replace").strip()
            sys.stdout.write("\r")
            if kind == "error":
                say("  %02X %-28s %s%s" % (ecu, name, res, extra))
                continue
            if not res:
                say("  %02X %-28s no faults%s" % (ecu, name, extra))
                continue
            with_faults += 1
            total += len(res)
            say("  %02X %-28s %d fault(s)%s" % (ecu, name, len(res), extra))
            for code, st in res:
                state, words = status_text(st)
                desc = names.get((ecu, code)) or names.get((None, code)) or ""
                say("        %s  %-8s status %02X (%s)%s" % (code, state, st, words, ("  " + desc) if desc else ""))
    finally:
        hs.close()
    say()
    say("%d unit(s) answered, %d with faults, %d fault(s) in total" % (found, with_faults, total))
    if a.out:
        with open(a.out, "w", encoding="utf-8") as f:
            f.write("\n".join(lines) + "\n")
        print("written to %s" % a.out)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        print("\nstopped")
        sys.exit(130)
    except (OSError, ConnectionError) as e:
        print("connection problem: %s" % e)
        sys.exit(2)
