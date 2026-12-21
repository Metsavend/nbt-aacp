# Installation & Updates

> **Compatibility Check First:** On iDrive go to **MENU → Navigation → press OPTION → scroll to bottom → Navigation system version**. The map name **must contain `NEXT`** (e.g. `Road Map EUROPE EAST NEXT 2025`) and the ECU must be **`HU_NBT`**. CIC, EntryNav, and NBT Evo (iDrive 5/6) are **not** supported.

## Prerequisites (First-Time Install)

1. **SSH root access unlocked on `HU_NBT`** (via FeatureInstaller / FC, OBD SSH unlock script, or [serial debug port](SSH-ACCESS-SERIAL.md)).
2. **ENET cable** (OBD2 to RJ45) + a Windows laptop (or macOS/Linux with Python 3).
3. **Basic NBT coding** — see [BMW NBT Coding Checklist](GUIDE-CODING.md).
4. **Car ignition ON** and battery well charged.

---

## Method 1 — First Install (Windows `.exe` over ENET)

1. Download **`NBT-AndroidAuto-Installer-....exe`** from [GitHub Releases](https://github.com/Metsavend/nbt-aacp/releases).
2. Connect the ENET cable to the car's OBD port and turn ignition **ON**.
3. Run the installer:
   - **Don't have SSH unlocked yet?** Click **`Unlock SSH (ENET)`** first (original `HU_NBT` / `BTLD 00001275` only; opens temporary SSH on port `22` in ~15 seconds without a reboot, powered by [mmsa-tech/nbt-tool](https://github.com/mmsa-tech/nbt-tool)).
   - Default NBT IP: `169.254.199.99` (the installer can also auto-discover it).
   - Default SSH port: `22` (use `31` if you unlocked SSH with HU Tool USB).
   - Enter your NBT SSH root password.
4. Click **Install / Update** and wait until it finishes.
5. Click **Reboot head unit**.
6. After reboot, wait **2 minutes** while the red *"Checking new version for stability..."* banner counts down and turns green — do not turn off the car during this 2-minute check so the new A/B slot is marked `proven`.

> **macOS / Linux users:** Download the `-python.zip` archive from Releases, run `pip3 install -r requirements.txt`, and run `python3 nbt_aa_installer.py` (or `--cli install`). To use `Unlock SSH (ENET)` on macOS/Linux, place `app/nbt_ssh_open.py` from [mmsa-tech/nbt-tool](https://github.com/mmsa-tech/nbt-tool) next to `nbt_aa_installer.py` and run `--cli unlock-ssh`.

---

## Method 2 — Update via FAT32 USB Stick (No Laptop Needed!)

Once this build is installed, future updates take ~15 seconds from a regular USB stick:

1. Format a USB stick as **FAT32** (exFAT / NTFS are not mounted by BMW NBT).
2. Download **`NBT-AndroidAuto-Update-....zip`** from [GitHub Releases](https://github.com/Metsavend/nbt-aacp/releases).
3. Copy the `.zip` file directly to the **root of the USB stick** (or inside an `aacp-update/` folder — no need to unzip it!).
4. Plug the USB stick into the car's armrest USB port.
5. On iDrive, open CarPlay/AA settings (**hold BACK**, then **OPTION → Settings → Advanced → Update from USB**).
6. Select **Install update & reboot**.
   - Every file is verified with **SHA-256** against `manifest.json` before anything is touched.
   - Files are written strictly to the **inactive A/B slot** (`slot-a` or `slot-b`), then the unit reboots cleanly via UDS `11 01`.

---

## Method 3 — Update Over Phone Wi-Fi (OTA)

If you already have Wireless Android Auto or Wireless CarPlay connected (and **Settings → Advanced → Enable web server** is ticked):

1. Download **`NBT-AndroidAuto-Update-....zip`** (or the `.exe`) directly onto your phone.
2. While your phone is connected to the car's Wi-Fi (`BMW ...`), open your phone browser and go to:
   ```text
   http://192.168.105.1:8000
   ```
3. Open the **Update** tab, pick the `.zip` (or `.exe`) file, and tap **Upload & Install**.
4. The NBT installs into the inactive A/B slot and reboots automatically.

---

## A/B Slot Safety & Rollback

Every install or update writes to the **inactive slot** (`slot-a` / `slot-b`), leaving your previous working version completely untouched:

- **Automatic rollback:** If a new version crashes or fails to finish its 2-minute stability check, the loader automatically falls back to the previous proven slot on the next boot.
- **Manual rollback from iDrive:** Go to **Settings → About → Reboot and use slot A/B**.
- **Emergency disable (USB bypass):** Create an empty file named `disable_aacp.txt` on the root of any FAT32 USB stick and plug it into the car's USB port before starting the car. The loader skips starting the plugin completely while the stick is plugged in.
