"""Publish the latest nbt-aa-update.zip + latest.json to the 1-commit `ota` branch on GitHub.

Because raw.githubusercontent.com sends `Access-Control-Allow-Origin: *`, the NBT web UI
(Updates tab -> Check GitHub for updates) can fetch `latest.json` and `nbt-aa-update.zip`
directly in the browser and load the package into the installer in 1 click.

Usage:
    python scripts/push_ota.py
    python scripts/push_ota.py --remote fork --branch ota --zip installer/dist/nbt-aa-update.zip
"""
import argparse
import hashlib
import json
import shutil
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def git(*args, cwd=ROOT):
    return subprocess.run(
        ["git", *args], cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=True
    ).stdout.decode("utf-8", errors="replace").strip()


def recent_changes(limit=8):
    log = git("log", f"-{limit}", "--format=%s")
    out = []
    for line in log.splitlines():
        line = line.strip()
        if line and not line.lower().startswith("merge "):
            out.append(line)
    return out


def main():
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--remote", default="fork", help="Git remote name (default: fork)")
    p.add_argument("--branch", default="ota", help="Target orphan branch (default: ota)")
    p.add_argument("--zip", dest="zip_path", default="installer/dist/nbt-aa-update.zip",
                   help="Path to nbt-aa-update.zip")
    p.add_argument("--version", default="", help="Override version string (default: installer/payload/version)")
    args = p.parse_args()

    zip_src = (ROOT / args.zip_path).resolve()
    if not zip_src.is_file():
        raise SystemExit(f"Update ZIP not found: {zip_src}")

    ver_file = ROOT / "installer/payload/version"
    version = args.version.strip() or (ver_file.read_text(encoding="utf-8").strip() if ver_file.is_file() else "")
    commit = git("rev-parse", "--short=8", "HEAD")
    date = git("log", "-1", "--format=%cs")
    if not version:
        version = f"{date.replace('-', '.')}-{commit}"
    version = version.replace("+DIRTY", "")

    data = zip_src.read_bytes()
    sha256 = hashlib.sha256(data).hexdigest()
    remote_url = git("remote", "get-url", args.remote)

    meta = {
        "version": version,
        "commit": commit,
        "date": date,
        "file": "nbt-aa-update.zip",
        "size": len(data),
        "sha256": sha256,
        "changes": recent_changes(8),
    }

    with tempfile.TemporaryDirectory(prefix="nbt-ota-") as tmp:
        td = Path(tmp)
        (td / "latest.json").write_text(json.dumps(meta, indent=2) + "\n", encoding="utf-8")
        shutil.copy2(zip_src, td / "nbt-aa-update.zip")
        git("init", "-q", cwd=td)
        git("checkout", "-q", "-b", args.branch, cwd=td)
        git("add", "latest.json", "nbt-aa-update.zip", cwd=td)
        git("commit", "-q", "-m", f"ota: {version}", cwd=td)
        git("remote", "add", "target", remote_url, cwd=td)
        subprocess.run(["git", "push", "--force", "target", args.branch], cwd=td, check=True)

    print(f"Published OTA {version} ({len(data)} bytes, sha256={sha256[:12]}...) -> {args.remote}/{args.branch}")


if __name__ == "__main__":
    main()
