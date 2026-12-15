#!/usr/bin/env python3
"""Upload the latest built nbt_cluster to /fs/ram3/nbt_cluster_test over SSH, run HUD scan + live HUD demo tests,
stream all output live to the console, and save a full copy to hud-test-output.txt for easy copy-pasting."""
import getpass
import os
import sys
import time
from pathlib import Path

try:
    import paramiko
except ImportError:
    raise SystemExit('paramiko is missing: run  python -m pip install "paramiko>=3.4,<4"')

ROOT = Path(__file__).resolve().parents[1]
OUT_LOG = ROOT / "hud-test-output.txt"
PASS_FILE = ROOT / "local" / "password.txt"


def find_newest_cluster():
    builds = sorted(ROOT.glob("build/qnx-build-*"), reverse=True)
    for b in builds:
        p = b / "programs" / "nbt_cluster"
        if p.is_file():
            return p
    p_payload = ROOT / "installer" / "payload" / "slot" / "nbt_cluster"
    if p_payload.is_file():
        return p_payload
    raise SystemExit("No built nbt_cluster found! Run: python scripts/build_all.py")


def get_password():
    if os.environ.get("NBT_PASS"):
        return os.environ["NBT_PASS"]
    if PASS_FILE.is_file():
        lines = PASS_FILE.read_text(encoding="utf-8-sig").splitlines()
        if lines and lines[0].strip():
            return lines[0].strip()
    return getpass.getpass("NBT root password: ")


def exec_stream(client, command, log_fp, stdin_bytes=b"", timeout=180):
    transport = client.get_transport()
    chan = transport.open_session(timeout=20)
    chan.settimeout(timeout)
    chan.exec_command(command)
    if stdin_bytes:
        view = memoryview(stdin_bytes)
        for off in range(0, len(view), 32768):
            chan.sendall(view[off:off + 32768])
    chan.shutdown_write()

    buf = ""
    deadline = time.monotonic() + timeout
    while True:
        got = False
        while chan.recv_ready():
            chunk = chan.recv(16384).decode("utf-8", "replace")
            got = True
            sys.stdout.write(chunk)
            sys.stdout.flush()
            log_fp.write(chunk)
            log_fp.flush()
            buf += chunk
        while chan.recv_stderr_ready():
            chunk = chan.recv_stderr(16384).decode("utf-8", "replace")
            got = True
            sys.stdout.write(chunk)
            sys.stdout.flush()
            log_fp.write(chunk)
            log_fp.flush()
            buf += chunk
        if chan.exit_status_ready() and not chan.recv_ready() and not chan.recv_stderr_ready():
            break
        if time.monotonic() > deadline:
            chan.close()
            raise SystemExit("Command timed out on head unit: " + command)
        if not got:
            time.sleep(0.04)
    rc = chan.recv_exit_status()
    chan.close()
    return rc, buf


def tee(msg, log_fp):
    print(msg)
    log_fp.write(msg + "\n")
    log_fp.flush()


def main():
    args = sys.argv[1:]
    default_ip = "192.168.16.100"
    if len(args) >= 2 and args[0] == "--ip":
        default_ip = args[1]
        args = args[2:]
    host = os.environ.get("NBT_IP", default_ip).strip() or default_ip
    cluster_bin = find_newest_cluster()
    data = cluster_bin.read_bytes()
    password = get_password()
    custom_args = args

    client = paramiko.SSHClient()
    client.set_missing_host_key_policy(paramiko.AutoAddPolicy())
    print(f"Connecting to root@{host}:22 ...")
    client.connect(host, port=22, username="root", password=password,
                   look_for_keys=False, allow_agent=False, timeout=20, banner_timeout=60, auth_timeout=60)
    client.get_transport().set_keepalive(15)

    with OUT_LOG.open("w", encoding="utf-8") as log_fp:
        tee(f"=== NBT HUD Test ({time.strftime('%Y-%m-%d %H:%M:%S')}) ===", log_fp)
        tee(f"Binary: {cluster_bin} ({len(data)} bytes) -> root@{host}", log_fp)

        exec_stream(client, "cat > /fs/ram3/nbt_cluster_test && chmod 700 /fs/ram3/nbt_cluster_test",
                    log_fp, stdin_bytes=data, timeout=60)
        exec_stream(client, "slay nbt_cluster >/dev/null 2>&1; sleep 1; slay -f nbt_cluster >/dev/null 2>&1; "
                            "ls -l /fs/ram3/nbt_cluster_test", log_fp, timeout=20)

        env_cmd = "cd /fs/ram3 && LD_LIBRARY_PATH=/opt/sys/lib:/lib:/usr/lib ./nbt_cluster_test"

        if custom_args == ["--rgb"]:
            tee("\n--- Full-RGB 286x150 Modern F11 HUD Demo (0x15/0x16, 24 s) ---", log_fp)
            tee(">>> Watch windscreen HUD: Pärnu mnt + 300 m + sculpted 3D arrow + 4 lanes + red (50) + camera /!\\ (Day -> Night) <<<", log_fp)
            exec_stream(client, f"{env_cmd} --demo-rgb --seconds 24 2>&1", log_fp, timeout=60)
        elif custom_args == ["--bounds"]:
            tee("\n--- F11 HUD Canvas Bounds & Coordinate Grid Test (0x04, 20 s) ---", log_fp)
            tee(">>> Watch windscreen HUD: Amber=144x120, White=180x150, Red=220x180 + X/Y rulers <<<", log_fp)
            exec_stream(client, f"{env_cmd} --bounds --seconds 20 2>&1", log_fp, timeout=60)
        elif custom_args == ["--slots"]:
            tee("\n--- F11 HUD Secondary Graphic Slot Scan (0x06..0x14, ~27 s) ---", log_fp)
            tee(">>> Watch area directly below '300m': top street line shows which ID is being tested (TEST ID 06..14) <<<", log_fp)
            exec_stream(client, f"{env_cmd} --scan-slots 2>&1", log_fp, timeout=60)
        elif custom_args == ["--dtc"]:
            dtc_bin = cluster_bin.parent / "nbt_dtc"
            if not dtc_bin.is_file():
                raise SystemExit("No built nbt_dtc found! Run: python scripts/build_all.py")
            tee("\n--- Checking NBT network interfaces, ARP table, routes & ZGW nbt_dtc ---", log_fp)
            exec_stream(client, "PATH=/sbin:/usr/sbin:/bin:/usr/bin; ifconfig -a 2>/dev/null; echo '--- ARP ---'; arp -an 2>/dev/null; echo '--- ROUTES ---'; netstat -rn 2>/dev/null", log_fp, timeout=15)
            exec_stream(client, "cat > /fs/ram3/nbt_dtc_test && chmod 700 /fs/ram3/nbt_dtc_test",
                        log_fp, stdin_bytes=dtc_bin.read_bytes(), timeout=30)
            exec_stream(client, "LD_LIBRARY_PATH=/lib:/opt/sys/lib:/boot/lib:/opt/hmi/lib /fs/ram3/nbt_dtc_test 2>&1", log_fp, timeout=60)
        elif custom_args:
            arg_str = " ".join(custom_args)
            tee(f"\n--- Running custom arguments: {arg_str} ---", log_fp)
            exec_stream(client, f"{env_cmd} {arg_str} 2>&1", log_fp, timeout=240)
        else:
            tee("\n--- [1/2] Auto-detect + Spacious Multi-Colour F11 HUD demo (30 s) ---", log_fp)
            tee(">>> Watch windscreen HUD now: Street on top, orange/white (50) & /!\\, arrow, wider lanes, and '800 m' counting down at bottom! <<<", log_fp)
            exec_stream(client, f"{env_cmd} --layout auto --demo --seconds 30 2>&1", log_fp, timeout=60)

            dtc_bin = cluster_bin.parent / "nbt_dtc"
            if dtc_bin.is_file():
                tee("\n--- [2/2] Checking internal ZGW network & nbt_dtc reachability ---", log_fp)
                exec_stream(client, "PATH=/sbin:/usr/sbin:/bin:/usr/bin; ifconfig -a 2>/dev/null; echo '--- ARP ---'; arp -an 2>/dev/null", log_fp, timeout=15)
                exec_stream(client, "cat > /fs/ram3/nbt_dtc_test && chmod 700 /fs/ram3/nbt_dtc_test",
                            log_fp, stdin_bytes=dtc_bin.read_bytes(), timeout=30)
                exec_stream(client, "LD_LIBRARY_PATH=/lib:/opt/sys/lib:/boot/lib:/opt/hmi/lib /fs/ram3/nbt_dtc_test -c 2>&1", log_fp, timeout=60)

        tee("\n--- Restarting installed background nbt_cluster (if present) ---", log_fp)
        restart_cmd = (
            "P=/var/opt/hmi/data/rw/NbtAndroidAutoRT; "
            "S=''; test -f /fs/ram3/nbt-aa-slot/nbt_cluster && S=/fs/ram3/nbt-aa-slot/nbt_cluster; "
            "if test -z \"$S\" -a -f $P/slot; then read SL _ < $P/slot; "
            "test -f $P/slot-$SL/nbt_cluster && S=$P/slot-$SL/nbt_cluster; fi; "
            "if test -n \"$S\"; then "
            "L=auto; if test -f $P/cluster-layout; then read L _ < $P/cluster-layout; fi; "
            "LD_LIBRARY_PATH=/opt/sys/lib:/lib:/usr/lib \"$S\" --layout $L >/fs/ram3/nbt-cluster.log 2>&1 & "
            "echo \"Background nbt_cluster restarted ($S --layout $L)\"; "
            "else echo \"No installed slot nbt_cluster yet (RAM-only test finished)\"; fi"
        )
        exec_stream(client, restart_cmd, log_fp, timeout=20)
        tee(f"\n=== Done! Full log saved to: {OUT_LOG} ===", log_fp)

    client.close()


if __name__ == "__main__":
    main()
