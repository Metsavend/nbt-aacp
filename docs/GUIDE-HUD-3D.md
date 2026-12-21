# Modern 3D Windscreen HUD & iDrive Menus

This build adds a full-colour **3D perspective Windscreen HUD** and cleanly organized iDrive settings menus, developed and car-tested on a BMW F11 LCI with `6WA + LCI HUD`.

## 5-Way Modern 3D HUD Mode

Open **hold BACK → OPTION → Settings → Features → Modern 3D HUD**:

| Mode | Behaviour |
| --- | --- |
| **Day** | Crisp white/blue 3D extruded maneuver & roundabout arrows with converging road lines |
| **Night** | BMW Amber (`#FF7A00`) night-friendly 3D theme matching OEM BMW cockpit lighting |
| **Auto** | Automatically switches between Day and BMW Amber Night with the car's headlights |
| **2D** | Classic flat BMW-style arrows |
| **Off** | Disables HUD navigation graphics |

### What's Drawn on the HUD
- **> 300 m to turn:** 3D perspective maneuver & roundabout arrows with 4 px extruded depth and converging road lines.
- **≤ 300 m to turn:** Switches to tall, full-height **lane guidance arrows** with dashed lane dividers and active lane(s) highlighted in BMW amber.
- **Native distance & countdown bar:** Uses BMW's native HUD distance field and shrinking progress bar.
- **Waze & Google Maps Speed Limits / Cameras:** Extracts speed limit signs (including Waze speed-camera / hazard badges and speeding pulse) from the video stream and renders an OEM-sized speed limit ring beside the HUD arrow (`0%` CPU when unticked).

## Live HUD Top-Line Selector

Switch what appears on the top line of the HUD directly in **Settings → Features → HUD top line**:
- **Street name** — next street / road name
- **ETA** — arrival time & remaining minutes (e.g. `18 min 08:14`)
- **Time + distance** — remaining time and total distance to destination (e.g. `18 min 8.6 km`)
- **Off** — clean minimal HUD

## 30-Second HUD Demo

Want to preview the 3D HUD, lane guidance, roundabouts, and speed signs while parked?
- Go to **Settings → Features → 30s HUD Demo** — plays a live 30-second sequence directly on your windscreen HUD!

## iDrive Controls Quick Reference

| Button | Action |
| --- | --- |
| **Hold BACK (0.7 s)** | Bring CarPlay / Android Auto to the front from any iDrive screen (or exit back to iDrive while inside) |
| **Short BACK** | Back inside CarPlay / Android Auto |
| **OPTION** | Open the CarPlay / Android Auto **Settings** panel |
| **MENU / NAV / MEDIA / COM** | Return to iDrive immediately |
| **Steering wheel roller** | Up = Next track, Down = Previous track, Push = Play/Pause (or Track List in CarPlay) |
| **Hold Voice button (0.75 s)** | Trigger Siri or Google Assistant |
