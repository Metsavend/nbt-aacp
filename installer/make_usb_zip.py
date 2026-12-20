"""Package installer/payload/ into a FAT32 USB-stick update ZIP (aacp-update/ at the archive root).

SPDX-License-Identifier: GPL-3.0-only

Usage:
    python installer/make_usb_zip.py [--out installer/dist/...]

Unzip onto a FAT32 USB stick so that `aacp-update/manifest.json` sits at the root of the stick,
then open iDrive -> Settings -> Advanced -> Update from USB.
"""
import argparse
import hashlib
import json
import zipfile
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
PAYLOAD = REPO / "installer" / "payload"
DIST = REPO / "installer" / "dist"


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--out", type=Path, help="Output ZIP path")
    args = ap.parse_args()

    mf_path = PAYLOAD / "manifest.json"
    if not mf_path.is_file():
        raise SystemExit(f"Missing {mf_path} — run scripts/build_all.py first.")
    manifest = json.loads(mf_path.read_text(encoding="utf-8"))
    version = manifest.get("version", "unknown").replace("+", "-")

    DIST.mkdir(parents=True, exist_ok=True)
    out = args.out or (DIST / f"NBT-AndroidAuto-USB-Update-{version}.zip")

    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as zf:
        for p in sorted(PAYLOAD.rglob("*")):
            if p.is_file():
                rel = p.relative_to(PAYLOAD).as_posix()
                zf.write(p, f"aacp-update/{rel}")

    sha = hashlib.sha256(out.read_bytes()).hexdigest()
    print(f"USB update ZIP: {out} ({out.stat().st_size} bytes)")
    print(f"SHA-256:        {sha}")


if __name__ == "__main__":
    main()
