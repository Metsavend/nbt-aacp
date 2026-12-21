# BMW NBT Coding Checklist

Use **BimmerCode (Expert Mode)** or **E-Sys** on ECU **`HU_NBT`**.

## Required Coding

| ECU | Parameter | Value | Why it's needed |
| --- | --- | --- | --- |
| `HU_NBT` | `REMOTE_HMI` | `aktiv` | Required for iDrive to load the CarPlay / Android Auto RHMI plugin page. |
| `HU_NBT` | `TERMINAL_UI` | *(not required)* | No longer needed on current builds — leave untouched (enabling it caused a black screen on some 2015 X6 units). |
| `HU_NBT` | `BTAS_IAP` | `aktiv` | **Required for Wireless CarPlay.** Without it, the iPhone never triggers wireless CarPlay over Bluetooth. *(Remember to forget & re-pair the iPhone from iDrive after coding!)* |

## Optional / Situational Settings (In iDrive — No Coding Needed)

These are configured directly inside **OPTION → Settings** on iDrive:

| Issue / Preference | iDrive Setting | Notes |
| --- | --- | --- |
| **No sound on 2013–2014 NBT** | **Settings → Advanced → Audio source** → switch `F3` to `F6` (then reboot) | Default `F3` (Online Entertainment 1) works on most cars (including Rear-Seat Entertainment); some early 2014 NBTs need `F6`. |
| **Volume bar style** | **Settings → Features → Volume display** | Choose `BMW`, `Compact`, or `Off`. |
| **Headlights / Night mode** | **Settings → Advanced → Color scheme** | `Automatic` follows headlights, or force `Day` / `Night`. |
| **Use car's GPS for Android Auto** | **Settings → Features → Use car GPS (Android Auto)** | Feeds the BMW's own roof-antenna GPS into Android Auto for faster lock and better tunnel accuracy. |

## Cluster & Windscreen HUD Notes

- **6WA + LCI HUD (e.g. F10 / F11 / F15):** Works out of the box — select **Modern 3D HUD** in **Settings → Features** (see [Modern 3D HUD Guide](GUIDE-HUD-3D.md)).
- **6WB Digital Cluster:** Supported via cluster mode `Auto` or `6WB`.
- Make sure BMW's native iDrive setting **Settings → Head-Up Display → Displayed information → Navigation** is ticked so the windscreen HUD displays navigation graphics.
