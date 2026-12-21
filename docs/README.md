# NBT CarPlay & Android Auto — Metsavend Build

Native **Apple CarPlay** and **Android Auto** for the original **BMW NBT (iDrive 4, F-series 2013–2016)**, based on [valinet/nbt-aacp](https://github.com/valinet/nbt-aacp) (`test/next`) with extra features car-tested on a BMW F11 LCI (`NBT_O16255A`, 6WA + LCI HUD).

<img src="images/carplay-on-nbt.jpg" width="680" alt="CarPlay on the BMW NBT screen">

> **Only for original `HU_NBT` (iDrive 4, NEXT maps).** Not compatible with CIC, EntryNav, or NBT Evo (iDrive 5/6).

## What's Added in This Build

| Feature | Summary | Guide |
| --- | --- | --- |
| **Zero-Config Wireless Android Auto** | Automatic Bluetooth RFCOMM auto-start — just get in the car and Android Auto launches automatically (no Head Unit Server needed) | [Wireless Guide](GUIDE-WIRELESS.md) |
| **Wireless CarPlay** | Works with a **TP-Link Archer T2U Nano / T3U** USB stick or the **head unit's own Wi-Fi** (with antenna) | [Wireless Guide](GUIDE-WIRELESS.md) |
| **Modern 3D Windscreen HUD** | 5-way 3D HUD (`Day` / `Night` / `Auto` / `2D` / `Off`), live top-line selector (`Street` / `ETA` / `Time + distance` / `Off`), and Waze / Google Maps speed-limit signs | [3D HUD Guide](GUIDE-HUD-3D.md) |
| **FAT32 USB `.zip` Updater** | Drop a release `.zip` on any FAT32 USB stick and update directly from iDrive (`Settings > Advanced > Update from USB`) with SHA-256 verification and A/B slot safety | [Install & Updates](GUIDE-INSTALL.md) |
| **Phone Wi-Fi OTA Updates** | Upload a `.zip` or `.exe` straight from your phone's browser at `http://192.168.105.1:8000` over the car's Wireless AA / CarPlay Wi-Fi | [Install & Updates](GUIDE-INSTALL.md) |
| **Clean Grouped Settings** | Organized `Features`, `Advanced`, and `About` menus plus live `Volume display` (`BMW` / `Compact` / `Off`) | [3D HUD Guide](GUIDE-HUD-3D.md) |

## Quick Links

- **Download latest release:** [GitHub Releases](https://github.com/Metsavend/nbt-aacp/releases)
- **Ask questions / share feedback:** [GitHub Discussions](https://github.com/Metsavend/nbt-aacp/discussions)
- **Report a bug:** [GitHub Issues](https://github.com/Metsavend/nbt-aacp/issues)
- **Upstream project:** [valinet/nbt-aacp](https://github.com/valinet/nbt-aacp)

## Licence

All original code remains under the upstream `valinet/nbt-aacp` licence (**PolyForm Noncommercial 1.0.0** + **GPL-3.0** — free software, non-commercial use only). Fork additions are dual-licensed under the upstream licence and **MIT**.
