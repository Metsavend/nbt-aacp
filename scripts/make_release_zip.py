"""Create cross-platform release .zip archives in installer/dist/ for GitHub Releases (Linux / macOS / Windows).

Creates two .zip files in installer/dist/:
  1. NBT-AndroidAuto-Installer-<date>-HUD-python.zip
     Cross-platform Python installer + compiled QNX payload (same layout as official valinet/nbt-aacp releases).
     Linux / macOS users unpack it and run:
       pip3 install "paramiko>=3.4,<4"
       python3 nbt_aa_installer.py
  2. nbt-aacp-hud-src.zip
     Clean source-only .zip (replaces src.rar for Linux users; excludes local/, password.txt, build/, dist/).
"""
import datetime
import shutil
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
INSTALLER = ROOT / "installer"
PAYLOAD = INSTALLER / "payload"
DIST = INSTALLER / "dist"


def newest_mtime(folder, suffixes=None):
    latest = 0.0
    for p in folder.rglob("*"):
        if p.is_file() and (suffixes is None or p.suffix in suffixes):
            mt = p.stat().st_mtime
            if mt > latest:
                latest = mt
    return latest


def build_python_installer_zip(date_tag):
    manifest = PAYLOAD / "manifest.json"
    if not manifest.is_file():
        raise SystemExit("ERROR: installer/payload/manifest.json is missing. Run 'python scripts/build_all.py' first!")

    src_mtime = newest_mtime(ROOT / "src", (".c", ".cpp", ".h", ".hpp", ".xml"))
    pay_mtime = manifest.stat().st_mtime
    if src_mtime > pay_mtime + 2:
        print("WARNING: Some files in src/ are newer than installer/payload/!")
        print("         Run 'python scripts/build_all.py' first if you want the latest code edits inside the payload.")
        print()

    DIST.mkdir(parents=True, exist_ok=True)
    top = f"NBT-AndroidAuto-Installer-{date_tag}-HUD-python"
    out_zip = DIST / f"{top}.zip"
    if out_zip.exists():
        out_zip.unlink()

    with zipfile.ZipFile(out_zip, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
        for name in ("nbt_aa_installer.py", "requirements.txt", "README.md"):
            src = INSTALLER / name
            if src.is_file():
                zf.write(src, f"{top}/{name}")
        for path in sorted(PAYLOAD.rglob("*")):
            if path.is_file():
                rel = path.relative_to(PAYLOAD).as_posix()
                zf.write(path, f"{top}/payload/{rel}")

    return out_zip


def build_clean_source_zip(date_tag):
    DIST.mkdir(parents=True, exist_ok=True)
    top = f"nbt-aacp-hud-source-{date_tag}"
    out_zip = DIST / f"{top}.zip"
    if out_zip.exists():
        out_zip.unlink()

    include_dirs = ("src", "scripts", "patches", "docs")
    installer_files = (
        "nbt_aa_installer.py",
        "make_payload.py",
        "requirements.txt",
        "README.md",
        "build_windows.ps1",
        "build_mac.sh",
        "test_installer_guard.py",
    )
    root_files = ("README.md", "LICENSE", "CONTRIBUTING.md", "hud-test.cmd", "make-zip.cmd")

    with zipfile.ZipFile(out_zip, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
        for name in root_files:
            p = ROOT / name
            if p.is_file():
                zf.write(p, f"{top}/{name}")
        for d in include_dirs:
            folder = ROOT / d
            if not folder.is_dir():
                continue
            for path in sorted(folder.rglob("*")):
                if not path.is_file():
                    continue
                if "__pycache__" in path.parts or path.suffix in (".pyc", ".pyo"):
                    continue
                rel = path.relative_to(ROOT).as_posix()
                zf.write(path, f"{top}/{rel}")
        for name in installer_files:
            p = INSTALLER / name
            if p.is_file():
                zf.write(p, f"{top}/installer/{name}")

    return out_zip


def main():
    date_tag = datetime.date.today().strftime("%Y.%m.%d")
    py_zip = build_python_installer_zip(date_tag)
    src_zip = build_clean_source_zip(date_tag)
    print(f"Created Linux/macOS/Python installer ZIP ({py_zip.stat().st_size / (1024 * 1024):.1f} MB):")
    print(f"  {py_zip}")
    print(f"Created clean source code ZIP ({src_zip.stat().st_size / 1024:.0f} KB):")
    print(f"  {src_zip}")


if __name__ == "__main__":
    main()
