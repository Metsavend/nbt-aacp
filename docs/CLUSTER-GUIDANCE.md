# Turn-by-turn in the instrument cluster and the head-up display

What the phone's navigation shows outside the main screen, per display, as of release 2026.12.14.44. The research
behind the 6WB is in [CLUSTER-HUDTERMINAL.md](CLUSTER-HUDTERMINAL.md) (German); the cluster's lists (calls, tracks) are
in [CLUSTER-LISTS.md](CLUSTER-LISTS.md).

## Yandex Navigator and Yandex Maps over CarPlay

On a 2014 X5 F15, Yandex supplied the street in the manoeuvre title when the road field was empty. The road
field still takes priority. At a roundabout, an exit number without an angle is shown inside the ring, without
an arrow pointing straight ahead. When the phone supplies an angle, it still determines the direction.
Extra sign destinations visible on the phone were missing from the guidance data in the routes tested.

## What each display shows

| Display | Shows | How to get it | Driven in |
|---|---|---|---|
| **6WB** cluster (the whole cluster is one display) | Arrow or roundabout with its exits, street, distance, a bar that counts down the last 300 m, the lane row, the road number as a sign (A blue, B yellow) | On by itself | F10, F07 |
| **6WA** cluster (a display between the dials) | Arrow or roundabout, distance and unit. With BMW's shapes on the head unit (most cars): BMW's pictures, its lane row, the street (18 characters), BMW's bar from 320 m | On by itself | F10, F31; the big area on one 6WA |
| **Head-up display with a 6WA**, F10 / F31 | The arrow, with the distance, unit and street next to it (those tried on an F10, [#53](https://github.com/valinet/nbt-aacp/pull/53)). With iDrive's "HUD navigation" setting on it is in the HUD, off in the cluster, like BMW's own navigation | `hud-6wa` (below) | F31, F10 |
| **6WA whose BMW navigation uses other areas** (some F10, F11, F15) | Arrow, distance, unit, street and bar, in the cluster or the colour head-up display depending on the car. Without the setting: only every second arrow and no texts (F15), or no distance (F10 2012, [discussion 40](https://github.com/valinet/nbt-aacp/discussions/40)) | Features > "6WA: layout with distance and street" (not in a release yet) | F11 (its head-up display) |
| **Head-up display with a 6WB** | The 6WB's picture (with BMW's shapes: BMW's own HUD views), the street, distance and bar, the lane row | Settings > "Show navigation in the 6WB Head-Up Display" (`hud.on`), details in the table below | F10, F11, F06, F16 |

The arrows were redrawn in 2026.12.13.43 and the distance bar changed in 2026.12.14.44. Both were checked on a PC
against every maneuver type and roundabout angle, and have not been driven yet: if an arrow looks wrong in your car, a
photo and what the phone showed is all we need.

## Which apps send turns

| Phone | Sends turns | Does not |
|---|---|---|
| iPhone (CarPlay) | Apple Maps, Google Maps | Waze |
| Android (Android Auto) | Google Maps | |

Waze on the iPhone: Features > "Show Waze arrows from the CarPlay picture" (off by default, experimental). With it
on, nbt_carplay gives the iPhone a second screen, CarPlay's instrument-cluster screen (the "AltScreen", 1280 x 200), and
asks for the turn card alone there (`src/carplay/cp_alt.c`). The navigation app draws on it the same card at every
turn, whatever the main screen shows (another app, the CarPlay home, iDrive's own pages): the arrow, or the
roundabout's ring with the exit's number; the distance; the street, with its Romanian letters, not cut off; and on a
bar under it the lanes (white: the lanes to take) or the next turn. nbt_carplay decodes it on the CPU (it is small, and
the iPhone sends a picture only when something changes) and reads it (`src/carplay/cp_alt_card.h`, templates recorded
off Waze's card) into `nav.state`. A reading counts once it stood 300 ms: a card sliding in or out is not read half.
While Waze computes its route again (it shows "Rerouting", then "Proceed to route", between the old route's card and
the new one's) the card shown stays, for as long as it does; an empty AltScreen (the navigation ended) clears it.
Apple Maps and Google Maps send their own guidance and always come first. Ticked while the iPhone is connected, it
starts with the next connection. Without the second screen (an iPhone that does not offer it) nothing is shown.
Before 2026-12-19 the card was read off the main CarPlay picture, only while Waze was on screen.

Waze joins several streets with " • " ("Bd. Iuliu Maniu • DN7"): the cluster shows the first; a file
`nav-street-segment` in `NbtAndroidAutoRT` holding a number (2, 3, ...) shows that one instead (the last if there are
fewer; 0 all of them; read once, at the first street after nbt_cluster starts).

The lanes are drawn as BMW's lane row (BMW's own shapes from its guidance files: the lanes to take marked, at most 8
lanes, a window of 8 round the ones to take when there are more); in a plain 6WA's wide area the row ends at x 196, where
BMW's bar starts, and 7 or 8 lanes are made smaller to fit x 0..196 (owner 2026-12-19). A roundabout far away is BMW's far view, its arrow with the
small roundabout on top, the exit number (Waze's ring, Android Auto's maneuver, the iPhone's route guidance: nav.state's
`exitno=`) beside it; near (from 320 m), our own roundabout: the far view's small one drawn large, three grey arcs with
arrowheads the way the traffic goes round (radius 42 at 86,64), the number in its middle; straight on near, BMW's near
view's straight arrow alone (BMW keeps its far view there) (owner 2026-12-19). The destination is our own chequered flag, as Waze shows it (BMW's: an arrow to a dot). The speed
sign goes last, over everything, in a 3.5 px black outline, the alert before it; sharp turns' near views at 95 % (owner
2026-12-19).

Streets: as many words as fit, then the next one cut with a point if 3 of its letters fit ("Str. Iuliu Hatieg." in a
6WA's 18 characters); symbols the cluster cannot show (" • ", », arrows) are left out, the words after them kept.

### Trying a plain 6WA's layout parked

The web page's Cluster tab (Advanced > Enable web server, `nbt_remote`):

- What the cluster shows: the phone's guidance; Demo (our scenes, 6 s each: a right turn with lanes, a left turn, two
  roundabouts with their numbers, a U-turn, straight on, speed signs, the alert, long streets with " • " and »); or
  Manual, exactly what is set: the turn, a roundabout's exit number, the distance as written ("200 m", "1.2 km",
  "0.3 mi", "500 ft"), the street, up to 8 lanes (each its direction and whether to take it), the speed limit and the
  alert. Kept in RAM (`/fs/ram3/nbt-cluster-demo`): after a restart the phone's guidance again.
- The layout of a 6WA's drawing: the picture's move and size (the lane row stays where BMW puts it), the speed sign's
  and the alert's centre and radius (radius 0 hides one). Kept in the package folder (`cluster-6wa-tune`) when a slider is let go; "Revert to defaults" removes it and
  nbt_cluster uses its built-in values again. The page shows what nbt_cluster uses (`/fs/ram3/nbt-cluster-layout`).

nbt_cluster reads both every 100 ms while the demo is on, else every 2 s; its log says `[cluster] 6WA layout: ...` and
`[cluster] demo: ...`.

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
| 6WB | Plane 0x1F, outline, box x 50..182, y 8..148 | Street 0x1A, distance 0x1B, unit 0x1C | Area 0x17, bar 0x35 (fkt 227, 255 = full), lanes 0x23, road sign 0x18 / 0x19; tx 0 after the start-up questions, as the HUD's (on tx 4 an F10's cluster ran behind its HUD) |
| 6WB HUD (opt-in, `hud.on`) | The HUD terminal 82/02 (instance 02) with the cluster's instance numbers: plane 0x1F, the 6WB's arrow mapped into the lower 72 % of the HUD's plane (176 x 116), filled in colour 4 (the route colour, white by day and orange at night) and drawn while the plane is hidden, as the HUD shows each polygon as it comes (PCichowczyc, discussion 47) | As the 6WB, but the street up to 24 characters (a road's number kept in it), in the layout C07 0x17 0x17 3 sent at each show (the iDrive navigation's: the street beside the bar, about 26 characters; PCichowczyc, discussion 47) | Everything on tx 0 (on tx 4 the answers came in batches up to 3.3 s late; PCichowczyc, discussion 47); lanes 0x23 fitted to its 208 x 32; road sign areas 0x18 / 0x19 hidden at each show and shown only with bitmaps 1, as they hold the iDrive navigation's last street and arrow, a "ghost arrow" (PCichowczyc); the phone map's speed limit on the plane left of the arrow (`decoder.speedlimit`, below) (superfun2k26's mirror; the owner's F10, 2026-12-14) |
| 6WA with BMW's shapes (plain layout) | Buffers 0x09 / 0x0A (227 x 161) swapped with fkt 20E: BMW's pictures where BMW puts them (x -1..225, y 0..160), its lane row at y 128..160; lines and circles as filled polygons | Street 0x02 (18 capitals, Latin-1), distance 0x03, unit 0x04 | Bar 0x16 from 320 m; 0x05..0x30 but those switched off at each show; palette: 0x04 white, 0x0A black, 0x0B red, 0x02 very light, 0x03 dark grey, 0x08 grey, 0x0C and up nothing |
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
(`src=screen`) they show where the word says. The alert: Waze's amber badge in the top left, its report card (a pothole,
police, a hazard: the vivid blue of its "Still there" button, a fifth of the picture wide, 20 rows or more, in the left
half below the turn card; the owner's screenshot, 2026-12-19), and Waze's pulse of a new limit, held 4 s after the last
read of it (so the driver notices the new limit). The sign and the pulse are looked for only in the top half of the
picture, all its width (Waze's sign: top right on the map, elsewhere on CarPlay's home screen): the whole picture was
searched, and red with white digits low on the map read as a limit (car log 2026-12-19: 90 read as 50 and 5 right
after recalculations). Waze's only: with the Waze arrows on, never for Apple Maps or Google Maps. In the cluster: on a 6WB in the road sign picture 0x18 / 0x19 after the shield; on a 6WA as
filled polygons after the arrow in its buffers, the sign at 119,36 (radius 26) and the alert at 119,77 (the arrow's box
then ends at x 90). In the HUD: on a 6WB's (`hud.on`) as filled polygons after the arrow on its plane, the sign left of the arrow's
box and the alert under it (x 9..45, y 34..98 of 176 x 116); in a 6WA's at 18,49 and 102,49 (also with `hud-6wa-05`), on
the colour HUD at the bottom left (ring and triangle colour 0x02, digits 0x04). The 6WA's places are his; none of the
places is car-tested yet. A 6WA drawing into 0x09 / 0x0A (BMW's shapes) has the sign at 175,34 (radius 25, 64 sides: a
white disc, a red ring 0x0B, black digits 0x0A) and the alert at 175,88, right of BMW's pictures and left of its bar: car.

Test options of `nbt_cluster` (stop the running one first: both would use the same link; each logs every answer):
`--fill X,Y,W,H [--inst HEX] [--colour HEX]` a rectangle into an area (without `--inst` a 6WA's arrow pair);
`--palette` the colours 0x00..0x1F as squares; `--text STRING --inst HEX` a text into an area; `--hide 02-08,0A-30`
areas switched off first; `--sizes` every area's ImageGetSize (a 6WA answers 05 to each); `--boxes` how big BMW's
pictures get, and their colours, from the head unit's files alone; `--gvprog VIEW,PROGRAM,OUTDIR` one of BMW's
programs drawn into 0x09. All with `--6wa` on a 6WA and `--seconds N`.
