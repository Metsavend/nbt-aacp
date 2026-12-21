# Troubleshooting & FAQ

## No Sound (Video Works, Audio Silent)
1. On iDrive, open **OPTION → Settings → Advanced → Audio source**.
2. Switch from **`F3`** to **`F6`** (some 2013–2014 NBTs don't route `F3` without Online Entertainment).
3. Reboot the head unit (**Settings → About → Restart system**).
4. Make sure the car's volume isn't muted and phone media volume is up.

## Wireless CarPlay Never Starts
1. Check **`BTAS_IAP = aktiv`** on `HU_NBT` (see [Coding Checklist](GUIDE-CODING.md)).
2. On the iPhone: **Forget** the BMW in Bluetooth settings, then **re-pair from iDrive**.
3. Verify **Settings → Features → Wireless: Android Auto instead of CarPlay** is **unticked**.
4. If using onboard Wi-Fi (no USB stick), tick **Settings → Features → Wireless: use the head unit's own Wi-Fi** and confirm a Wi-Fi antenna is connected to the NBT.
5. Open the CarPlay status page (**hold BACK**) — it displays the exact live connection stage where it stopped.

## Wireless Android Auto Doesn't Connect
1. Verify your USB Wi-Fi stick is a supported model: **TP-Link Archer T2U Nano (`2357:011e`)**, **T3U (`2357:012d`)**, **T3U Nano (`2357:012e`)**, or **Mercusys MA30N (`2c4e:010a`)**.
2. Confirm **Settings → Features → Wireless: Android Auto instead of CarPlay** is **ticked**.
3. Ensure your phone is paired to BMW Bluetooth and **Wireless Android Auto** is enabled in the phone's Android Auto settings.
4. Wait ~15 seconds after NBT boot for the Wi-Fi AP and BT RFCOMM service to come up.

## USB Update Says "No Update Found" or Aborts
1. Ensure the USB stick is formatted as **FAT32** (not exFAT or NTFS).
2. Place the `.zip` directly in the root of the stick (or in `aacp-update/`).
3. Make sure there isn't an old, half-extracted `aacp-update/` folder left over on the stick alongside a new `.zip` — delete any old `aacp-update/` folder and keep only the `.zip`.

## Waze / Google Maps Speed Sign Not Showing on HUD
1. Check **Settings → Features → Show Waze/Maps speed limit on HUD** is ticked.
2. Make sure you are on the latest release (`2026.12.21` or newer), which includes updated Waze speed sign & speeding-pulse detection.

## Head Unit Feels Stuck or Need to Disable Quickly
- **Soft reboot NBT anytime:** Hold the physical **volume knob** in for ~25–30 seconds until the screen goes black and restarts.
- **Emergency bypass without laptop:** Put an empty file named `disable_aacp.txt` on a FAT32 USB stick, plug it into the armrest USB port, and restart the NBT.

## How to Report a Bug
1. Connect via ENET and click **Save diagnostic logs** in the Windows installer (or download logs from `http://192.168.105.1:8000` over Wi-Fi).
2. Open a report in [GitHub Issues](https://github.com/Metsavend/nbt-aacp/issues) or [GitHub Discussions](https://github.com/Metsavend/nbt-aacp/discussions) and include:
   - Car model & year (e.g. `2014 F11`)
   - NBT software version (e.g. `NBT_O16255A`)
   - Phone model & OS version
   - The diagnostic log zip
