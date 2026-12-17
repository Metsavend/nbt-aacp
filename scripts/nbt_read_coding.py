#!/usr/bin/env python3
"""Read the NBT head unit's Bluetooth audio coding over ENET, read only: UDS ReadDataByIdentifier (22) of the coding
blocks 3000 and 3003, in the default session. Nothing else is sent: no session change, no security access, no write.
Python 3 standard library only. Needed for wireless CarPlay over the car's own Bluetooth (docs/WIRELESS-LOCAL-WIFI.md):
BTAS_IAP has to be aktiv.

    python scripts/nbt_read_coding.py                 find the gateway with the HSFZ 6811 broadcast, then read
    python scripts/nbt_read_coding.py --host IP       skip discovery, use this gateway address
    python scripts/nbt_read_coding.py --save F        also write both blocks (hex) to file F

The bits come from HmiMain3D's coding table (entries: name, block, byte, mask, value for aktiv / nicht_aktiv):
    BTAS_IAP           block 3003, byte 0x13, mask 0x01
    BTAS_METADATA      block 3003, byte 0x13, mask 0x04
    BTAS_BROWSING      block 3003, byte 0x13, mask 0x08
    BTAS_IAP_COVERART  block 3000, byte 0x09, mask 0x04
Byte offsets are counted from the first data byte after the identifier in the 62 response (the table gives no base;
car 2026-12-15: BTAS_IAP read nicht_aktiv there, and iAP over Bluetooth started once it was coded aktiv). The bytes
around each one are printed too.
HSFZ framing and gateway discovery as in scripts/nbt_reset.py.
"""
import argparse
import socket
import struct
import sys
import time

from nbt_reset import HSFZ_PORT, HU, IDENT_PORT, TESTER, enet_source, read_exact

BLOCKS = (0x3000, 0x3003)
BITS = (  # name, block, byte, mask
    ("BTAS_IAP", 0x3003, 0x13, 0x01),
    ("BTAS_METADATA", 0x3003, 0x13, 0x04),
    ("BTAS_BROWSING", 0x3003, 0x13, 0x08),
    ("BTAS_IAP_COVERART", 0x3000, 0x09, 0x04),
)
NRC = {0x10: "generalReject", 0x11: "serviceNotSupported", 0x12: "subFunctionNotSupported",
       0x13: "incorrectMessageLength", 0x14: "responseTooLong", 0x22: "conditionsNotCorrect",
       0x31: "requestOutOfRange", 0x33: "securityAccessDenied", 0x7F: "serviceNotSupportedInActiveSession"}


def discover(src, timeout=4.0):
    """HSFZ identification broadcast -> gateway IP (or None). The answer also carries the VIN; it is not printed."""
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
        _, addr = s.recvfrom(512)
    except socket.timeout:
        return None
    finally:
        s.close()
    print("gateway %s" % addr[0])
    return addr[0]


def read_did(sock, did, timeout):
    """One 22 <did> to the head unit -> data bytes after the identifier; raises RuntimeError on a refusal."""
    payload = bytes([TESTER, HU, 0x22, did >> 8, did & 0xFF])
    sock.sendall(struct.pack(">IH", len(payload), 0x0001) + payload)
    deadline = time.time() + timeout
    while time.time() < deadline:
        length, ctrl = struct.unpack(">IH", read_exact(sock, 6))
        body = read_exact(sock, length)
        if ctrl == 0x0002:                      # the gateway's ack of our request
            continue
        if ctrl != 0x0001:
            raise RuntimeError("gateway answered with control word %04X: %s" % (ctrl, body.hex(" ")))
        if len(body) < 3 or body[0] != HU or body[1] != TESTER:
            continue                            # not the head unit's answer to us
        uds = body[2:]
        if uds[:3] == bytes([0x62, did >> 8, did & 0xFF]):
            return uds[3:]
        if len(uds) >= 3 and uds[0] == 0x7F and uds[1] == 0x22:
            if uds[2] == 0x78:                  # responsePending: wait longer
                deadline = time.time() + timeout
                continue
            raise RuntimeError("head unit refused 22 %04X: 7F 22 %02X (%s)" % (did, uds[2], NRC.get(uds[2], "?")))
        print("unexpected answer: %s" % uds.hex(" "))
    raise RuntimeError("no answer to 22 %04X within %.0f s" % (did, timeout))


def hexdump(data):
    return "\n".join("    %04X: %s" % (i, data[i:i + 16].hex(" ")) for i in range(0, len(data), 16))


def report(blocks):
    """blocks: {did: data bytes} -> printed decode of the BTAS bits; returns 0 if all could be decoded."""
    for did in BLOCKS:
        if did in blocks:
            print("block %04X, %d bytes:\n%s" % (did, len(blocks[did]), hexdump(blocks[did])))
    rc = 0
    for name, did, byte, mask in BITS:
        data = blocks.get(did)
        if data is None or byte >= len(data):
            print("%-18s block %04X byte 0x%02X: not in the answer" % (name, did, byte))
            rc = 4
            continue
        around = data[max(0, byte - 1):byte + 2].hex(" ")
        value = data[byte] & mask
        print("%-18s block %04X byte 0x%02X = %02X (bytes 0x%02X..: %s), mask %02X -> %s"
              % (name, did, byte, data[byte], max(0, byte - 1), around, mask, "aktiv" if value else "nicht_aktiv"))
    return rc


def main():
    ap = argparse.ArgumentParser(description="Read the NBT's BTAS coding bits (UDS 22 3000 / 22 3003 over ENET).")
    ap.add_argument("--host", help="gateway IP (default: discover with the 6811 broadcast)")
    ap.add_argument("--src", help="local ENET address to send from (default: found automatically)")
    ap.add_argument("--save", help="also write both blocks as hex lines to this file")
    ap.add_argument("--timeout", type=float, default=5.0)
    a = ap.parse_args()
    src = a.src or enet_source()
    host = a.host or discover(src)
    if not host:
        print("no gateway found: check the ENET cable, or pass --host with the gateway IP")
        return 1
    print("connecting to %s:%d from %s" % (host, HSFZ_PORT, src or "the default route"))
    sock = socket.create_connection((host, HSFZ_PORT), timeout=a.timeout, source_address=(src, 0) if src else None)
    blocks = {}
    try:
        for did in BLOCKS:
            try:
                blocks[did] = read_did(sock, did, a.timeout)
            except RuntimeError as e:
                print(e)
    finally:
        sock.close()
    if a.save and blocks:
        with open(a.save, "w") as f:
            for did in BLOCKS:
                if did in blocks:
                    f.write("%04X %s\n" % (did, blocks[did].hex()))
        print("saved to %s" % a.save)
    return report(blocks) if blocks else 2


if __name__ == "__main__":
    sys.exit(main())
