# Turn-by-turn in the instrument cluster and the head-up display

What the phone's navigation shows outside the main screen, per display, as of release 2026.12.14.44. The research
behind the 6WB is in [CLUSTER-HUDTERMINAL.md](CLUSTER-HUDTERMINAL.md) (German); the cluster's lists (calls, tracks) are
in [CLUSTER-LISTS.md](CLUSTER-LISTS.md).

## What each display shows

| Display | Shows | How to get it | Driven in |
|---|---|---|---|
| **6WB** cluster (the whole cluster is one display) | Arrow or roundabout with its exits, street, distance, a bar that counts down the last 300 m, the lane row, the road number as a sign (A blue, B yellow) | On by itself | F10, F07 |
| **6WA** cluster (a display between the dials) | Arrow or roundabout, distance and unit. The 6WA has no place for a street, lanes or a bar | On by itself | F10, F31 |
| **Head-up display with a 6WA**, F10 / F31 | The arrow, with the distance, unit and street next to it (those tried on an F10, [#53](https://github.com/valinet/nbt-aacp/pull/53)). With iDrive's "HUD navigation" setting on it is in the HUD, off in the cluster, like BMW's own navigation | `hud-6wa` (below) | F31, F10 |
| **6WA whose BMW navigation uses other areas** (some F10, F11, F15) | Arrow, distance, unit, street and bar, in the cluster or the colour head-up display depending on the car. Without the setting: only every second arrow and no texts (F15), or no distance (F10 2012, [discussion 40](https://github.com/valinet/nbt-aacp/discussions/40)) | Features > "6WA: layout with distance and street" (not in a release yet) | F11 (its head-up display) |
| **Head-up display with a 6WB** | Nothing yet | - | - |

The arrows were redrawn in 2026.12.13.43 and the distance bar changed in 2026.12.14.44. Both were checked on a PC
against every maneuver type and roundabout angle, and have not been driven yet: if an arrow looks wrong in your car, a
photo and what the phone showed is all we need.

## Which apps send turns

| Phone | Sends turns | Does not |
|---|---|---|
| iPhone (CarPlay) | Apple Maps, Google Maps | Waze |
| Android (Android Auto) | Google Maps | |

Waze on the iPhone: Features > "Show Waze arrows from the CarPlay picture" (off by default, experimental) reads the
turn card off the CarPlay picture, the arrow and the distance, as long as Waze is on screen (full screen or the
Dashboard card). Apple Maps and Google Maps always come first. A card whose distance does not change while the car drives on
(150 m; 300 m with 0.1 km steps) is not used: Waze has hung on the phone (car 2026-12-15).

The phone sends the maneuver, its distance and the street, nothing else. There is no speed limit in it, so the
cluster's speed limit display cannot be fed from the phone.

## When it shows and when it steps aside

- It shows while the phone guides, and goes when the route ends, the phone is unplugged or the phone sends nothing new
  for 15 s.
- While iDrive's own navigation guides, it draws into the same places. The plug-in sees that and leaves the cluster to
  iDrive for the next 20 s, again and again while iDrive draws.
- A Check Control message can take over the head-up display for a few seconds. Afterwards the arrow comes back with
  the next maneuver.

## 6WA or 6WB: how the plug-in tells

At each start `nbt_cluster` asks the cluster two questions (`src/android_auto/knob/cluster_detect.hpp`) and writes the
result to `/fs/ram3/nbt-cluster.log`:

```
[cluster] detected 6WA (FktIDs=1 C01=1 C04(17)=0, its op 15, after 3027 ms)
```

A 6WA answers the question about the 6WB's navigation area with an error (after up to 3.3 s); a 6WB answers with the
area's size, or not at all. If the line is wrong for your car, decide it yourself.

## Options

Files in `/var/opt/hmi/data/rw/NbtAndroidAutoRT/`, read at the start of the service. Create one over SSH with `touch`,
remove it with `rm`, then restart the head unit.

| File | Effect |
|---|---|
| `cluster-6wa` | The cluster is a 6WA, don't ask |
| `cluster-6wb` | The cluster is a 6WB, don't ask |
| `cluster-off` | No turn-by-turn in the cluster or the HUD (the cluster's call and track lists stay) |
| `hud-6wa` | 6WA with a head-up display: the arrow, distance, unit and street also go into the HUD, again every 5 s (after a Check Control the HUD showed "0" until the next turn). One line `0.63,60,51` in the file (scale, centre x, centre y) sizes and moves it; empty means those values |
| `hud-6wa-05` | A 6WA whose HUD shows the cluster's own arrow (an F34 and an F25 X3, discussions [67](https://github.com/valinet/nbt-aacp/discussions/67) / [69](https://github.com/valinet/nbt-aacp/discussions/69)), for iDrive's HUD navigation kept on: the arrow is drawn at the HUD's size, as BMW does there with HUD navigation on (the F34's trace: BMW's straight arrow x 43..75, y 23..68 there). A line `S,CX,CY` in the file places it as in `hud-6wa`; `0.66,58,45` puts our straight arrow (x 68..104, y 39..107 in the cluster) at x 46..70, y 23..68. With HUD navigation off the cluster then shows the small arrow |
| `guidance-active` | A 6WA (with or without a HUD) that shows nothing of ours while BMW's navigation is off: at each show the plug-in sends the cluster BMW's "route guidance active" (NavStd 52/00 fkt 276, Status 01), at each hide 00, as BMW's navigation does at a route's start and end. BainHAMMER's F34 6WA + HUD (discussion [69](https://github.com/valinet/nbt-aacp/discussions/69)): 01 opened the HUD's guidance (iDrive's HUD navigation on) or the cluster's (off), parked; not driven yet. Read at each show, empty file |
| `hud.on` | 6WB with a head-up display (Advanced "Show navigation in the 6WB Head-Up Display"): the guidance also goes to the HUD. One line `0101 02 0 both` (device, instance, road sign pictures 0 / 1, `both` / `hud` = the HUD only / `auto` = the HUD while it is switched on, then the arrow's scale in percent and its move in x and y) changes it; empty means those values. Nothing on a 6WA |

## Reporting a problem

Say which cluster and HUD the car has, the phone and the app, and attach a photo plus the zip from **Save diagnostic
logs** in the installer, taken while the route is still running.

## For developers

All of it is the cluster's own drawing terminal on MOST: device 0x0101, FBlock 0x82, instance 00
(`src/android_auto/knob/nbt_cluster.cpp`). The shapes are one design for every display, fitted into each display's box
(`cluster_arrows.hpp`, host test `test_cluster_arrows_host.cpp`).

| Display | Arrow | Texts | Other |
|---|---|---|---|
| 6WB | Plane 0x1F, outline, box x 50..182, y 8..148 | Street 0x1A, distance 0x1B, unit 0x1C | Area 0x17, bar 0x35 (fkt 227, 255 = full), lanes 0x23, road sign 0x18 / 0x19 |
| 6WB HUD (opt-in, `hud.on`) | The HUD terminal 82/02 (instance 02) with the cluster's instance numbers: plane 0x1F, the 6WB's arrow mapped into the lower 72 % of the HUD's plane (176 x 116), filled in colour 4 (the route colour, white by day and orange at night) and drawn while the plane is hidden, as the HUD shows each polygon as it comes (PCichowczyc, discussion 47) | As the 6WB, but the street up to 24 characters (a road's number kept in it), in the layout C07 0x17 0x17 3 sent at each show (the iDrive navigation's: the street beside the bar, about 26 characters; PCichowczyc, discussion 47) | Everything on tx 0 (on tx 4 the answers came in batches up to 3.3 s late; PCichowczyc, discussion 47); lanes 0x23 fitted to its 208 x 32; road sign areas 0x18 / 0x19 hidden at each show and shown only with bitmaps 1, as they hold the iDrive navigation's last street and arrow, a "ghost arrow" (PCichowczyc); the phone map's speed limit on the plane left of the arrow (`decoder.speedlimit`, below) (superfun2k26's mirror; the owner's F10, 2026-12-14) |
| 6WA | Buffers 0x05 / 0x06 swapped with fkt 20E, filled, box x 48..124, y 37..107 | Distance 0x03, unit 0x04 | Area 0x01; with `hud-lanes` (opt-in) the lane row in the same buffers, y 98..112, the arrow above it (also in the HUD buffers below; on the colour HUD y 96..117) |
| 6WA HUD, F10 / F31 | Buffers 0x07 / 0x08, the 6WA arrow scaled 0.63 around 60,51 | Street 0x0C (21 characters), distance 0x10, unit 0x0D (#53) | Area 0x01 gates the HUD too |
| 6WA, other areas: some F10, F11, F15 (opt-in, `cluster-f15-hud`) | Buffers 0x04 / 0x05, filled polygons only, the 6WA's box | Street 0x0C (22 characters) in UTF-16; distance 0x10, unit 0x0D in UTF-16 and Latin-1 | Bar 0x13, full beyond 300 m; distance, unit and bar only while 0x09 0x0A 0x0B 0x0F 0x11 0x13 0x14 are visible (#10; discussions 55 and 56) |

The F15 / F11 row is from two owners' reports and one owner's test of #10, not from a release.

With `nav-street-name` (opt-in, Advanced "Prefer street names to road numbers"; Rainer Tok's, discussion 56) the Android
Auto session appends a step's cue to its road in `nav.state` ("Road 45 / Pärnu mnt") and the street lines show the first
part that is more than a road number (`ctext::preferStreet` in `cluster_text.hpp`).

With `decoder.speedlimit` (opt-in, Features "Phone map speed limit": Off / Cluster and HUD / Cluster only / HUD only, the
file's word `both` / `cluster` / `hud`, an empty file is both; Rainer Tok's, discussion 56) nbt_decoder writes the speed
limit sign and alert badge it reads off Waze's map to `/fs/ram3/nbt-aa-speedlimit`, and while the Waze reader guides
(`src=screen`) they show where the word says. Waze's only: with the Waze arrows on, never for Apple Maps or Google Maps. In the cluster: on a 6WB in the road sign picture 0x18 / 0x19 after the shield; on a 6WA as
filled polygons after the arrow in its buffers, the sign at 119,36 (radius 26) and the alert at 119,77 (the arrow's box
then ends at x 90). In the HUD: on a 6WB's (`hud.on`) as filled polygons after the arrow on its plane, the sign left of the arrow's
box and the alert under it (x 9..45, y 34..98 of 176 x 116); in a 6WA's at 18,49 and 102,49 (also with `hud-6wa-05`), on
the colour HUD at the bottom left (ring and triangle colour 0x02, digits 0x04). The 6WA's places are his; none of the
places is car-tested yet.
