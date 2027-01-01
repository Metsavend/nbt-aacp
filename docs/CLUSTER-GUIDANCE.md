# Turn-by-turn in the instrument cluster and the head-up display

What the phone's navigation shows outside the main screen, per display, as of release 2026.12.24.150. The research
behind the 6WB is in [CLUSTER-HUDTERMINAL.md](CLUSTER-HUDTERMINAL.md) (German); the cluster's lists (calls, tracks) are
in [CLUSTER-LISTS.md](CLUSTER-LISTS.md).

## Yandex Navigator and Yandex Maps over CarPlay

On a 2014 X5 F15, Yandex supplied the street in the manoeuvre title when the road field was empty. The road
field still takes priority. At a roundabout, an exit number without an angle is shown inside the ring, without
an arrow pointing straight ahead (6WA); a 6WB shows exits 1 to 4 as BMW's symbol to the right, straight on, left and
back, any other as a small ring. When the phone supplies an angle, it still determines the direction.
Extra sign destinations visible on the phone were missing from the guidance data in the routes tested.

## What each display shows

The clusters' names, with a picture of each: [Which cluster do I have?](../README.md#clusters)

| Display | Shows | How to get it | Driven in |
|---|---|---|---|
| **Basic** cluster (a small display low between the dials) | No turn arrows from the phone yet | | |
| **6WA-extended** cluster (the display is in the right half, under the rev counter) | BMW's pictures, its lane row, the street (18 characters), distance and unit, BMW's bar from 320 m; ours there: the destination's chequered flag, a near roundabout's ring with the exit number | On by itself | F10, F31; the big area on one 6WA |
| **6WA-full** cluster (the display goes all the way across, under both dials; F10, F11, F15, F25) | Arrow, distance, unit, street and bar, in the cluster or the colour head-up display depending on the car | By itself: the cluster says so when asked (area 0x15 is 286 x 150); `cluster-f15-hud` forces it | F11 (its head-up display) |
| **6WB** cluster (the whole cluster is one display) | BMW's own arrow and manoeuvre symbol, its bigger pictures near the turn, street, distance, BMW's bar from 320 m, BMW's lane row, the road number as a sign (A blue, B yellow) | On by itself | F10, F07 |
| **Head-up display with a 6WA-extended** that shows the cluster's own arrow (F34, F25) | The 6WA's picture at the HUD's size, with iDrive's "HUD navigation" on | `hud-6wa-05` (below) | F34 (our own arrows, until 2026-12-21) |
| **Head-up display with a 6WB** | BMW's HUD arrow and symbol, street, distance, bar, lanes; the cluster shows the same | By itself once the HUD's terminal answers; `hud.on` (below) to choose where it goes | F10, F11 |

Every arrow is the navigation's own shape, read from the head unit's guidance files (`/fs/sda0/opt/nav/<region>/bin/
gvStyleDB`) or, where the head unit has none, from a copy built into nbt_cluster (docs/DEVELOPMENT.md, `arrows\`).
With neither there is no arrow: the distance, the street, the bar and the speed sign stay. Until 2026-12-21 a set of
our own arrows was drawn then.

## Which apps send turns

| Phone | Sends turns | Read off its picture |
|---|---|---|
| iPhone (CarPlay) | Apple Maps, Google Maps, Yandex | Waze (below) |
| Android (Android Auto) | Google Maps, Waze | |

Waze on the iPhone (always on since 2026-12-21, an option until then): nbt_carplay gives the iPhone a second screen,
CarPlay's instrument-cluster screen (the "AltScreen", 1280 x 240), and
asks for the turn card alone there (`src/carplay/cp_alt.c`). The navigation app draws on it the same card at every
turn, whatever the main screen shows (another app, the CarPlay home, iDrive's own pages): the arrow, or the
roundabout's ring with the exit's number; the distance; the street, not cut off; and on a
bar under it the lanes (white: the lanes to take) or the next turn. nbt_carplay decodes it on the CPU (it is small, and
the iPhone sends a picture only when something changes) and reads it (`src/carplay/cp_alt_card.h`, templates recorded
off Waze's card) into `nav.state`. Letters with marks are read as their letter and the mark over or under it
(Lithuanian, Latvian, Polish, Romanian, Czech, ...); ß æ ø đ are not known yet and left out. Two letters that touch are
read as two. While something moves the
iPhone sends up to 30 pictures a second, more than the head unit can read: only the newest is read. A reading counts
once it stood 300 ms (a new distance alone 100 ms): a card sliding in or out is not read half.
While Waze computes its route again (it shows "Rerouting", then "Proceed to route", between the old route's card and
the new one's) the card shown stays, for as long as it does; with those words in another language, or anything else
that is no card, for 8 s; an empty AltScreen (the navigation ended) clears it after 1 s.
Apple Maps and Google Maps send their own guidance and always come first.
Without the second screen (an iPhone that does not offer it) nothing is shown.
Before 2026-12-19 the card was read off the main CarPlay picture, only while Waze was on screen.

Waze joins several streets with " • " ("Bd. Iuliu Maniu • DN7"): the mark is left out and as much of the line as fits
is shown.

The lanes are drawn as BMW's lane row (BMW's own shapes from its guidance files: the lanes to take marked, at most 8
lanes, a window of 8 round the ones to take when there are more); in a 6WA-extended's picture area the row ends at x 196, where
BMW's bar starts, and 7 or 8 lanes are made smaller to fit x 0..196 (owner 2026-12-19). A roundabout far away is BMW's far view, its arrow with the
small roundabout on top, the exit number (Waze's ring, Android Auto's maneuver, the iPhone's route guidance: nav.state's
`exitno=`) beside it; near (from 320 m), our own roundabout: the far view's small one drawn large, three grey arcs with
arrowheads the way the traffic goes round (radius 42 at 86,64), the number in its middle; a roundabout that comes with its way out and no number (Waze's picture of a ring with its arrow) is BMW's near view whole, its arrow through the ring to that exit (owner 2026-12-23); straight on near, BMW's near
view's straight arrow alone (BMW keeps its far view there) (owner 2026-12-19). The destination is our own chequered flag, as Waze shows it (BMW's: an arrow to a dot). The speed
sign goes last, over everything, in a 3.5 px black outline, the alert before it; sharp turns' near views at 95 % (owner
2026-12-19).

Streets: as many words as fit, then the next one cut with a point if 3 of its letters fit ("Str. Iuliu Hatieg." in a
6WA's 18 characters); symbols the cluster cannot show (" • ", », arrows) are left out, the words after them kept.
A letter and a combining accent (Google Maps sends ć as c + U+0301) go as one letter; an accent that makes
none is left out.
On a 6WB "fit" is in pixels, with the letter widths of the cluster's own font (`ctext::px6wb`): 298, or 205 beside a road
sign or speed limit picture. The HUD gets the cluster's words at the same moment: its font is narrower by more than its
field, so what fits the cluster fits it too. BMW's own HUD keeps the last turn's street until 700 m before the next one;
ours did so until 2026-12-22, and showed another street than the cluster.

### Trying a 6WA-extended's layout parked

The web page's Cluster tab (System > Developer Options > Enable web interface on port 8000, `nbt_remote`):

- What the cluster shows: the phone's guidance; Demo (our scenes, 6 s each: a right turn with lanes, a left turn, two
  roundabouts with their numbers, a U-turn, straight on, speed signs, the alert, long streets with " • " and »); or
  Manual, exactly what is set: the turn, a roundabout's exit number, the distance as written ("200 m", "1.2 km",
  "0.3 mi", "500 ft"), the street, up to 8 lanes (each its direction and whether to take it), the speed limit and the
  alert. Kept in RAM (`/fs/ram3/nbt-cluster-demo`): after a restart the phone's guidance again.
- The layout of a 6WA-extended's drawing: the picture's move and size (the lane row stays where BMW puts it), the speed sign's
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

## What it finds out by itself

Seen in the logs and traces of the discussions, simulated on a PC (`test_cluster_stream_host.cpp`), not car-tested yet:

- Which cluster it is, by the end of its function list (the `FktIDs answer` line in `/fs/ram3/nbt-cluster.log`; ghreyy59,
  PR 304). The same at every start in every log so far:

  | Ends in | Cluster | Head-up display | Seen on |
  |---|---|---|---|
  | no answer | Basic | - | a MINI F56, an i3 and one more car. `nbt-cluster.log` says 6WB then, which is wrong; `knob.log` says `base cluster (KOMBI low)` |
  | `03 C0 A0` | 6WA-extended | no | an F31 and one more car |
  | `00 C0 70` | 6WA-full | the list doesn't tell | F10, F11, F15, F25 |
  | `01 C0 A0` | 6WB | the list doesn't tell | every one that answered. Area 0x17 tells it apart from a 6WA-extended |
  | `01 C0 A0` | 6WA-extended | yes | F30, F31, F34, F36, F82 |

- A cluster that answers nothing at the start is asked again, up to nine times (287).
- A 6WA whose list is not known and that refuses area 0x15 with an ErrorAck is asked again while a phone is connected (102). One that refuses the
  6WA-extended's own fields gets the 6WA-full's layout (102, 287): no 6WA-extended refused them in any log.
- With `cluster-6wa` a cluster is asked for a 6WB's area 0x17 as well, in turns with 0x15, until it answers (every 5 s for two
  minutes, then every 30 s, while a phone is connected): r56jar's F11 refused every area at one start and answered 0x17 at another
  (383). Its answer puts the arrow into 0x05 / 0x06. Not asked again when the function list names a 6WA.
- A 6WB in a car whose head unit is coded for a 6WA (a retrofit; HU_NBT 3000 `KOMBI_AUFLOESUNG` not active) shows only a 6WA's
  areas, in BMW's own navigation too (156, 301). The plug-in reads that value and the arrow goes into 0x05 / 0x06 at its full
  size, as with `cluster-6wa`. Some of these clusters answer for a head-up display without having one, with the cluster's own
  size for 0x17 (5yjd48s9v2-commits' F11, 156; Ayhan5818's car, 301): they count as without.
- For BMW's 6WB layout and ours on such a retrofit, two codings are needed, in the head unit and in the cluster (Ayhan5818's
  car, 301). Back up both first:
  - Head unit: HU_NBT 3000 `KOMBI_AUFLOESUNG` to active.
  - Cluster: KOMBI 3000 `NAVI_NBT_ENABLE` to "NBT display". It turns one layout on and the other off, never both (ghreyy59,
    301). The plug-in doesn't read this one: with only the head unit coded there can be no arrows at all.
  - No `cluster-6wa` file then.
- A 6WA-extended with a head-up display: the cluster tells the navigation the size of the drawing area (52/00 fkt CFF), 184 x
  94 on the HUD, 226 x 160 in the cluster. The picture follows it, and is drawn again when the guidance moves (268).
  That size only comes with a move. At the start the cluster's state word tells instead (82/00 C01, asked for once):
  `5C78` the guidance is on the HUD, `5C7C` the HUD is on but the guidance is in the cluster (F82).
  With `5C7C` the picture goes into 0x05 / 0x06 at its full size, as BMW's own navigation sends it on an F34 (69): the cluster
  shows nothing of 0x09 / 0x0A there (F82, 268): car (F82). With the HUD off it stays in 0x09 / 0x0A (F33).
  An F33 names a new size at each move but never sends the word (268), so whichever changed last counts, and the word is
  asked for again after a new size: car (F33).
  The HUD's size is then `0.66,58,45`, which fits on an F34, an F82 and two F32s (69, 70, 240, 45).
  `hud-6wa-05` still forces the HUD's size and place.
- A 6WA-extended gets "route guidance active" without the file `guidance-active`; `guidance-active-off` keeps it away.
- The cluster's MOST address is the one that answers (`0101` in most cars, `0102` in T3GGS' F26 and GeorJon4's F25).
- `cluster-f15-hud-off` keeps a 6WA on the 6WA-extended's layout, whatever its list and answers say; `cluster-f15-hud` wins over it.

## Options

Files in `/var/opt/hmi/data/rw/NbtAndroidAutoRT/`, read at the start of the service. Create one over SSH with `touch`,
remove it with `rm`, then restart the head unit.

| File | Effect |
|---|---|
| `cluster-6wa` | The cluster is a 6WA, don't ask |
| `cluster-6wb` | The cluster is a 6WB, don't ask |
| `cluster-off` | No turn-by-turn in the cluster or the HUD (the cluster's call and track lists stay) |
| `hud-6wa-05` | A 6WA-extended whose HUD shows the cluster's own arrow (an F34 and an F25 X3, discussions [67](https://github.com/valinet/nbt-aacp/discussions/67) / [69](https://github.com/valinet/nbt-aacp/discussions/69)), for iDrive's HUD navigation kept on: the 6WA's picture (BMW's arrow and symbol, our flag and ring, the lane row) is drawn into 0x05 / 0x06 at the HUD's size, as BMW does there with HUD navigation on (the F34's trace: BMW's straight arrow x 43..75, y 23..68 there). A line `S,CX,CY` in the file (scale, where the picture's point 86,72 goes) places it; empty means `0.63,60,51`, which puts BMW's arrow at x 44..78. With HUD navigation off the cluster then shows the small picture. BMW's shapes there since 2026-12-21, not car-tested (our own arrows until then) |
| `guidance-active` | Only for a 6WA-full: a 6WA-extended gets this signal without the file. A 6WA (with or without a HUD) that shows nothing of ours while BMW's navigation is off: at each show the plug-in sends the cluster BMW's "route guidance active" (NavStd 52/00 fkt 276, Status 01), at each hide 00, as BMW's navigation does at a route's start and end. BainHAMMER's F34 6WA + HUD (discussion [69](https://github.com/valinet/nbt-aacp/discussions/69)): 01 opened the HUD's guidance (iDrive's HUD navigation on) or the cluster's (off), parked; not driven yet. Read at each show, empty file |
| `guidance-active-off` | A 6WA-extended never gets that signal |
| `cluster-f15-hud` | The 6WA-full's layout, without asking the cluster (it is taken by itself when the cluster answers 286 x 150 for area 0x15) |
| `cluster-f15-hud-off` | A 6WA stays on the 6WA-extended's layout, whatever its function list and answers say (`cluster-f15-hud` wins over it) |
| `hud.on` | 6WB with a head-up display: without the file the guidance goes to the cluster and the HUD once the HUD's terminal answers (asked at the start, 3 s and 10 s later). One line `0101 02 0 both` (device, instance, road sign pictures 0 / 1, `both` / `hud` = the HUD only / `auto` = the HUD while it is switched on, then the arrow's scale in percent and its move in x and y) changes it; empty means those values. Nothing on a 6WA |

## Reporting a problem

Say which cluster and HUD the car has, the phone and the app, and attach a photo plus the zip from **Save diagnostic
logs** in the installer, taken while the route is still running.

## For developers

All of it is the cluster's own drawing terminal on MOST: device 0x0101, FBlock 0x82, instance 00
(`src/android_auto/knob/nbt_cluster.cpp`). One drawing path: BMW's items (`gv_shapes.hpp`) for every manoeuvre, ours
among them where they stay (`cluster_arrows.hpp`: the flag). A refactoring is checked with
`test_cluster_stream_host.cpp`, which runs the whole program on a PC and writes out every message it sends.

| Display | Arrow | Texts | Other |
|---|---|---|---|
| Basic | None yet | None yet | Doesn't answer at device 0x0101 (stanislavnastasiu-dev and kaiserdj, PR 251) |
| 6WA-extended | Buffers 0x09 / 0x0A (227 x 161) swapped with fkt 20E: BMW's pictures where BMW puts them (x -1..225, y 0..160), its lane row at y 128..160; lines and circles as filled polygons | Street 0x02 (18 capitals, Latin-1), distance 0x03, unit 0x04 | Bar 0x16 from 320 m; 0x05..0x30 but those switched off at each show; palette: 0x04 white, 0x0A black, 0x0B red, 0x02 very light, 0x03 dark grey, 0x08 grey, 0x0C and up nothing |
| 6WA-full (found by its function list or area 0x15's size, or `cluster-f15-hud`) | Buffers 0x04 / 0x05, filled polygons only: BMW's far view, or near view with its guiding arrow; BMW's own pair for that arrow, 0x08 / 0x09, stays hidden, as its background is black; a roundabout as our ring in small pieces, near (radius 36 at 90,66) with the exit number, as a one-point line and black on white come out filled; the lane row in 0x0A / 0x0B, shown only with lanes in it | Street 0x0C (22 characters) in UTF-16; distance 0x10, unit 0x0D in UTF-16 and Latin-1 | Bar 0x13: BMW's, from 320 m, hidden before; 0x0F 0x11 0x14 are kept visible for the distance and unit (#10; discussions 55 and 56), which stay without 0x08..0x0B and 0x13 (discussions 102 and 341) |
| 6WB | BMW's direction arrow in plane 0x1F, the small symbol in 0x1D, near views in 0x1F / 0x21 | Street 0x1A, distance 0x1B, unit 0x1C | Area 0x17, bar 0x35 (fkt 227, 255 = full), lanes 0x23, road sign 0x18 / 0x19; tx 0 after the start-up questions, as the HUD's (on tx 4 an F10's cluster ran behind its HUD) |
| 6WA-extended with `hud-6wa-05` | Buffers 0x05 / 0x06 swapped with fkt 20E: the 6WA-extended's picture scaled (0.63 about 86,72 onto 60,51) | Street 0x02, distance 0x03, unit 0x04 | Area 0x01; bar 0x16 from 320 m; the sign and alert at the HUD's 18,49 and 102,49 |
| 6WB HUD (found by its answer, or `hud.on`) | The HUD terminal 82/02 (instance 02) with the cluster's instance numbers: BMW's HUD views (3201, 3401, 3204, 3206) at the HUD's own size, drawn while the plane is hidden, as the HUD shows each polygon as it comes (PCichowczyc, discussion 47) | As the 6WB, the same street (a road's number in front of it, as the HUD gets no road sign); BMW's guiding step (C07 0x17 0x17 2 / 3) with the frames, never 1 (BMW's before 700 m: the unit then sits under the small arrow) | Everything on tx 0 (on tx 4 the answers came in batches up to 3.3 s late; PCichowczyc, discussion 47); road sign areas 0x18 / 0x19 hidden at each show and shown only with bitmaps 1, as they hold the iDrive navigation's last street and arrow, a "ghost arrow" (PCichowczyc); the phone map's speed limit on the plane left of the arrow (`decoder.speedlimit`, below) (superfun2k26's mirror; the owner's F10, 2026-12-14) |

The 6WA-full row is from owners' reports and tests (#10; discussions 102 and 341), not from a release.

Street names over road numbers (always since 2026-12-21, an option until then; Rainer Tok's, discussion 56): the Android
Auto session appends a step's cue to its road in `nav.state` ("Road 45 / Pärnu mnt") and the street lines show the first
part that is more than a road number (`ctext::preferStreet` in `cluster_text.hpp`).

With `decoder.speedlimit` ("Show speed limit" in the menu: the file's word `both`; `cluster` / `hud` by hand, an empty
file is both; Rainer Tok's, discussion 56) nbt_decoder writes the speed
limit sign and alert badge it reads off Waze's map to `/fs/ram3/nbt-aa-speedlimit`, and while the Waze reader guides
(`src=screen`) they show where the word says. The alert: Waze's amber badge in the top left, its report card (a pothole,
police, a hazard: the vivid blue of its "Still there" button, a fifth of the picture wide, 20 rows or more, in the left
half below the turn card; the owner's screenshot, 2026-12-19), and Waze's pulse of a new limit, held 4 s after the last
read of it (so the driver notices the new limit). The sign and the pulse are looked for only in the top half of the
picture, all its width (Waze's sign: top right on the map, elsewhere on CarPlay's home screen): the whole picture was
searched, and red with white digits low on the map read as a limit (car log 2026-12-19: 90 read as 50 and 5 right
after recalculations). Waze's only, never for Apple Maps or Google Maps. In the cluster: on a 6WB in the road sign
picture 0x18 / 0x19 after the shield; on a 6WA as filled polygons after the picture in its buffers. In the HUD: on a
6WB's as filled polygons after the arrow on its plane, the sign left of the arrow's box and the alert under it (x 9..45,
y 34..98 of 176 x 116); with `hud-6wa-05` at 18,49 and 102,49; on the colour HUD at the bottom left (ring and triangle
colour 0x02, digits 0x04). A 6WA drawing into 0x09 / 0x0A has the sign at 168,96 (radius 28, 64 sides: a
white disc, a red ring 0x0B, black digits 0x0A) and the alert above it at 168,49 (radius 28), the picture moved 13 right
and drawn at 80 % (the owner's values from the Cluster page, 2026-12-21; until then the sign at 175,34 r 25, the alert
at 175,88 r 16, the picture as it comes).

Test options of `nbt_cluster` (stop the running one first: both would use the same link; each logs every answer):
`--fill X,Y,W,H [--inst HEX] [--colour HEX]` a rectangle into an area (without `--inst` a 6WA's arrow pair);
`--palette` the colours 0x00..0x1F as squares; `--text STRING --inst HEX` a text into an area; `--hide 02-08,0A-30`
areas switched off first; `--sizes` every area's ImageGetSize (a 6WA answers 05 to each); `--boxes` how big BMW's
pictures get, and their colours, from the head unit's files alone; `--gvprog VIEW,PROGRAM,OUTDIR` one of BMW's
programs drawn into 0x09. All with `--6wa` on a 6WA and `--seconds N`.
