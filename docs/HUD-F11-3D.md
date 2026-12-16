# BMW F11 / F15 Full-Colour Windscreen HUD & iDrive Tools

Documentation of the car-verified full-colour Windscreen HUD, speed-limit/alert detector, car GPS forwarding, and iDrive diagnostic screens added in this fork (`Metsavend/nbt-aacp`, tested on a **2013 pre-LCI BMW F11** with **pre-LCI 6WA cluster + LCI full-colour windscreen HUD + NBT + KAFAS**).

> **Licence:** All original code remains under the upstream `valinet/nbt-aacp` licence (PolyForm Noncommercial 1.0.0 + GPL-3.0). All additions in this fork are dual-licensed under **PolyForm Noncommercial 1.0.0** and **MIT** so upstream maintainers are welcome to merge anything useful.

---

## 1. Full-Colour 3D Windscreen HUD (`nbt_cluster`)

### Hardware Findings (F11 6WA + LCI Full-Colour HUD, MOST `82/00`)

| Instance / Slot | Function | Notes |
|---|---|---|
| `0x01` | Main HUD navigation container | `visible(0x01, true/false)` |
| `0x04` / `0x05` | Double-buffered vector graphics plane | Strictly **`x = 24..144`, `y = 0..120`** (`120 × 120 px`) verified via `--bounds` grid test; filled polygons (`type = 3`) render cleanly without flicker |
| `0x0C` | Top text line (UTF-16BE) | Shows street name, ETA (`18 min  08:14`), ETA + remaining distance (`18 min  8.6 km`), or hidden |
| `0x10` / `0x0D` | Native distance number & unit | Large crisp native HUD digits + unit (`m`, `km`, `mi`, `ft`, `yd`) |
| `0x13` / `0x14` | Vertical turn countdown bar (`fkt 0x227`) | Shrinks smoothly during the final `300 m` |
| `0x15` / `0x16` | `286 × 150` bitmap probe (`ImageGetSize`) | Answers `C04` and accepts `C05` bitmaps (`op D`), but does **not** project bitmaps onto the F11 6WA windscreen; used reliably for auto-detecting a full-colour windscreen HUD |

### Car-Verified 16-Colour Vector Palette (`0x04 / 0x05`)

| Index | Colour on F11 Windscreen | Used For |
|---|---|---|
| `0x04` | Pure Bright White | 3D maneuver arrow top face, speed sign disc, alert triangle interior |
| `0x02` | Vivid BMW Amber-Orange | Active lane(s) to take, BMW Amber Night theme arrow |
| `0x05` | Bright Traffic Red | Speed limit outer ring, speed-camera warning triangle border |
| `0x0D` | Soft Cool Slate-Grey | 3D arrow extruded thickness wall, perspective road edges, inactive lanes & dashed dividers |
| `0x09` | Opaque Jet-Black | Digits inside speed limit sign, speed-camera icon inside alert triangle |

### Layout & Features

- **3D Perspective Maneuver Arrows (`> 300 m` or no lane data):** Tilted road-plane projection (`proj3d`) with converging road edges, 4 px extruded 3D thickness walls (`0x0D`), 3D foreshortened oval roundabouts with side exits, and U-turns (`src/android_auto/knob/nbt_cluster.cpp`, `src/android_auto/knob/hud_rgb_renderer.hpp`).
- **Full-Height Lane Guidance (`≤ 300 m`):** Within the final 300 m (when lane data is provided by Google Maps / Waze / Apple Maps), replaces the maneuver arrow with tall, full-height lane arrows (`y = 16..110`) separated by dashed grey dividers, with active lane(s) highlighted in vivid BMW amber (`0x02`).
- **Dynamic OEM-Sized Speed Limit & Camera Alert Badges:** Placed cleanly in the right column (`x = 104..142`) next to navigation, scaling up dynamically when only one badge is active, and up to full OEM KAFAS size (`r = 27`) when cruising without an active route.
- **Live Top-Line Selector (`0x0C`):**
  - `Street name` (default — prefers actual street names over bare road numbers like `Road 45`)
  - `ETA (min + time)` (e.g. `18 min  08:14`, parsed directly from Android Auto `NavigationCurrentPosition` `0x8007` field `2`)
  - `ETA + distance` (e.g. `18 min  8.6 km`)
  - `Off` (arrows, meters, and signs only)
- **Maneuver Type Fix:** Fixed Android Auto maneuver type `29` (`MERGE_SIDE_UNSPECIFIED`) being rendered as a roundabout (roundabouts begin at `32`).

---

## 2. Background Waze / Google Maps Speed Limit & Alert Detector (`nbt_sli.h`)

- Runs in a detached, lower-priority (`sched_priority - 2`) background thread in `nbt_decoder` (`src/android_auto/decoder/nbt_sli.h`), writing `/fs/ram3/nbt-aa-speedlimit` atomically for `nbt_cluster`.
- **Fast response (`~0.7 s`):** Scans decoded YUV frames every `350 ms` with a 2-hit anti-flicker confirmation filter (~0.5% extra CPU).
- **Zero CPU when disabled:** Unticking **Show Waze/Maps speed limit on HUD** creates `hud-speed-off`, completely disabling packet copying, background decoding, and scanning (`0% CPU`).
- **Google Maps & Waze accuracy fixes:**
  - Tuned thin red-ring detection (`v >= 144`, `v - u >= 26`, `y += 2` scan step) to reliably detect Google Maps' small bottom-right `(90)` pill under H.264 4:2:0 subsampling.
  - Added 1-px inner-rim step and stray left-rim speck rejection to eliminate false `140 km/h` reads on `60`/`70 km/h` signs.
  - Detects Waze camera / police / hazard alert cards without triggering on overspeeding colour changes.
- *(Note: Direct `NVVAVideoSurfaceGetBits` readback from `nbt_decoder` was car-tested and caused an NBT GPU watchdog reboot even when serialized with `VideoRenderFrame`, so it is intentionally not used.)*

---

## 3. Car GPS Forwarding for Android Auto (`aa_entry_plugin.cpp`, `aa_video_capture.cpp`, `patches/nbt-aad-zz-sensor-gps.patch`)

- Optional live setting (**Use car GPS (Android Auto)**, off by default, file `car-gps-on`).
- Subscribes to BMW CDS `navigation.GPSPosition` and `navigation.GPSExtendedInfo` (no raw coordinates logged) and writes `/fs/ram3/nbt-aa-gps`.
- Streams the car's own GPS fix over Android Auto's sensor channel (`SENSOR_LOCATION`) while the fix is under 30 s old.

---

## 4. iDrive Settings & Diagnostic Tools (`aa_entry_plugin.cpp`, `NbtAndroidAuto.xml`)

### Settings Page
- **Cluster: Auto / 6WA / 6WB / HUD F15 / HUD F11** (`cluster-layout`) — switches layout live without rebooting.
- **Test HUD demo (30 s)** — runs an on-car HUD preview directly from iDrive.
- **Fault codes** (page 60) — runs `nbt_dtc` (read-only UDS `19 02 FF`) and displays scrollable fault codes in iDrive.
- **Scan HUD IDs** (page 61) — probes `82/00` `0x01..0x40` and displays responding areas in iDrive.

### Settings → Advanced
- `[ ] Use car GPS (Android Auto)` (`car-gps-on`)
- `[x] Show lane guidance on HUD` (`hud-lanes-off` when unticked, live)
- `[x] Show Waze/Maps speed limit on HUD` (`hud-speed-off` when unticked, live)
- `HUD top line: Street name / ETA (min + time) / ETA + distance / Off` (`hud-top-mode`, live)

---

## 5. Developer Test & Packaging Tools

Run from the repository root on Windows (PowerShell):

- **Build all QNX binaries & payload:** `python scripts/build_all.py`
- **Install / Update car over SSH:** `python installer/nbt_aa_installer.py`
- **Live HUD tests over SSH (uploads directly to `/fs/ram3/nbt_cluster_test`, no install/reboot needed):**
  - `.\hud-test.cmd --rgb` — 24 s 3D HUD showcase (`> 300 m` 3D arrow, `≤ 300 m` full-height lanes, roundabout, Day + Night themes)
  - `.\hud-test.cmd --bounds` — `0x04` coordinate ruler & clipping boxes (`144×120`, `180×150`, `220×180`)
  - `.\hud-test.cmd --slots` — scans secondary `82/00` vector slots `0x06..0x14`
  - `.\hud-test.cmd --dtc` — runs `nbt_dtc` over SSH
- **Build dated Windows `.exe` installer:**
  ```powershell
  python -m PyInstaller --onefile --windowed --name "NBT-AA-Installer-$(Get-Date -Format 'yyyy-MM-dd')" --add-data "installer\payload;payload" installer\nbt_aa_installer.py
  ```
- **Build cross-platform Linux / macOS `.zip` installer:** `.\make-zip.cmd`
