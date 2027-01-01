# The instrument cluster's lists (CarPlay call list, track, overlay menu)

Texts: emoji and symbols the cluster shows as "?" (hearts, stars, arrows, bullets; a contact "Iubi ♥" showed as
"Iubi ?", car 2026-12-19) are left out of every row, the gaps they leave closed; then the cluster's 25 characters
(`kombi::putText`, `ctext::symbol`). The web page's Live view shows the list as sent (docs/REMOTE.md).

nbt_knob (2026-12-03, not car-tested as a whole) sends the instrument cluster lists of its own in the format
iDrive's HMI uses for the steering wheel's lists: the phone list, the call screens, the radio's station list, the
Bluetooth audio track skip list. A test list sent this way showed exactly like the HMI's (car 2026-12-03).

## What it does

**Phone.** Only with "Maintain Bluetooth" unticked (the CarPlay-only call mode) and CarPlay connected: with Bluetooth
on, iDrive's own lists stay.

| When | The cluster shows | Keys |
|---|---|---|
| PHONE without a call | the iPhone's recent calls, names where the iPhone has them | roller: move; push or PHONE: call the one in focus; long push: the favourites and back |
| A call rings | name or number, Accept, Reject (as long as it rings) | push: Accept (the hook key) or Reject (iAP2 EndCall) |
| A call dials | name or number, "Dialling number…", Hang up | push: hang up |
| In a call | name, number, Hang up: for 5 s after the call starts, again after a push or a turn | push on Hang up: hang up |
| A call ended | name or number, "Call ended", for 3 s | |

The phone's signal bars come from the iPhone's signal strength. With CarPlay in front, iDrive's jump to its
Telephone menu on PHONE is taken off again (BACK, as for the TEL option). "CALL to CarPlay when BT off" is gone, and
so is "Favourites before Recent calls" (2026-12-31, used by nobody).

**Track.** CarPlay, with the audio source ours (changed after the first car test, 2026-12-03):

- a push shows the playing title between next (top) and previous (bottom), with the focus on the title;
- in the list, turns move the focus and a push acts on it: next, play / pause, previous;
- it closes by itself 5 s after the last action, and with the HMI's media list (3-4 s after it) where the HMI still
  opens one (2026-12-15:
  sent again after the HMI's close, it blinked back on F15 6WA clusters; SFGtoha and jacksonattwood, discussion 58);
- with no list open a turn shows the list with the focus on that direction's arrow (up: next, down: previous) and
  does not skip: a glance at the title; a push on the arrow skips (2026-12-04; until then the turn skipped at once);
- after a skip the title is "..." until the phone sends the new song's, at most 5 s (previous: 1.5 s, it often starts the
  same song again), so the old title is not taken for the new one (`title_wait.hpp`; car 2026-12-27, F36, Android Auto);
- with no list open the cluster still gets each new title (content and position, C02 / C03, without C01, which opens a
  list), also after any other list or close: the list opened with the song before for a moment (gone with this, car
  2026-12-27, F36, Android Auto). That the cluster kept the old content is an assumption.
  Not during a call on the car's own telephone, and not with CarPlay's play queue (below), whose list opens instead.

The title follows the phone's now playing, with "|| " before it while paused (nothing while playing): CarPlay's (nbt_carplay), or Android Auto's media metadata (the session
writes it to `/fs/ram3/nbt-aa-nowplaying`, patches/nbt-aad-aa_session-media-title.patch; 2026-12-04, not car-tested).
With CarPlay and a queue (below) the song's place in it stands beside the title, "Title 5/25"; a title too long for the
row is shortened with "…" so that the place is whole.
An Android Auto phone that has sent no title yet keeps the old keys: a turn skips, a push plays / pauses. The overlay
menu (a long push) works with both.

**Source.** With the MODE key back to CarPlay or Android Auto from another source, where iDrive sends no list of its own
(JoelOnTheNet's F07, discussion 495; the head-up display stayed empty): one line, "CarPlay" or "Android Auto", for 3 s. Not
on the basic cluster, not during a call, and not where iDrive does not answer the notification request. Not car-tested.

**Overlay menu.** A long push (700 ms), any session, the audio source ours:

- "Start average", or while it runs "Average 87 km/h" (a push stops it; nbt_decoder computes it, as before with
  the long push);
- Trip, Vehicle, Hidden, Large: the overlay's mode, marked like the radio's station; a push switches it and keeps it
  for the next session (`panel-at-start`, `decoder.panelsize`, `decoder.panelpage2`);
- "Alt. position: on / off": the Advanced setting `decoder.altoverlay`.

A long push again closes it. The overlay's second page is called "Vehicle" now (was "Car").

**Every list but the song list** closes 5 s after the last action (the track list and the call screens: see above);
the song list stays 10 s (the play queue below).

**One list.** While the audio source is ours, iDrive opens no list of its own over it: the plugin clears the cluster's
Online Entertainment entry in HmiMain3D's table of lists in memory, and writes it back at its end. The place is found
at run time by names and code patterns; where it isn't found (other software versions) nothing is written, iDrive still
opens its list and ours is sent again over it, as under "Known limits". Host test: `src/idrive/test_one_list_host.cpp`.

**From the web page** (Live view's steering wheel: PHONE, the roller up / down, its push): the same keys, which the HMI
does not see. So while the last key was the page's, the HMI's close (the timer of the car's last key) does not close
the track or phone list; it is sent again, and closes 5 s after the page's last key (owner 2026-12-19: scrolled from
the page, the phone list closed ~5 s after PHONE). PHONE from the page opens our phone list (the CarPlay-only call
mode), or answers / ends the iPhone's call; it does not go to iDrive.

Without a list from the iPhone the phone list holds "Redial" (iAP2 InitiateCall, redial; car-tested 2026-12-03) and
"Phone app" (CarPlay's Phone app, as the TEL option) and says the list is not available; with a list they are not
shown. Car 2026-12-03: the iPhone answered nothing to the request numbered as remembered from Apple's specification.
It is numbered now as two Audi CarPlay projects send it and got the lists with, Bluetooth off (luka-dev's
mib2q-carplay-rgi and ProManiFest2122's mhi2-k3346-carplay-vc, GPL-3.0; the numbers only): request 1 / 3 / 4 / 6 / 8,
reply 0-2 recent calls (available, entry, count), 5-7 favourites, entries by index over several updates, call type
1 received / 2 dialled / 3 missed. Those projects report empty lists from iOS 26.6-26.7 and full ones from 27.2.
nbt_carplay asks again 10 s after the start unless a list came.

The phone list opens on PHONE's release, as the HMI's own does: opened on the press (first car test) it came before
the HMI's "Connect telephone" and lost. It is sent again 250 ms later, and 3.4 s later as long as the HMI's
notifications have not come (nbt_knob asks for them every 10 s until the HMI answers).

Favourites are shown as "★ name", so the list in front is clear at a glance.

## The iPhone's play queue (CarPlay)

A turn of the roller opens the songs around the one playing, that one marked and in focus; turns move, a push plays
the song in focus (on the one playing: play / pause). A push with no list open opens it too, the song playing in
focus, so the next push there plays / pauses. Two pushes within 0.7 s on the song playing start it over (the first
pauses it for that moment). Without a queue the roller and the push show the track list (next / title / previous); when
the queue comes while that is open, the songs take its place at once. On a car with the M view in the head-up display off the list shows in the HUD, with it on in the
cluster (seen on an F32 with a 6WA).

- The iPhone reads a new queue song by song, about 0.2 s each (car 2026-12-29: 5 songs 0.9 s, 35 songs 6.5 s; once it has
  read them, 60 in 0.2 to 0.7 s), and a new request ends the list it is at. So 5 songs around the one playing are asked for
  first, then 20, 60, 128, 256, 384 and 500, each once the one before is in the cluster, and nothing is asked again while a
  list can still be on its way. 30 songs at a time are on screen; songs further away than those 500 cannot be reached. Near
  an end of the part the iPhone is asked for the part around the song playing (5003 with the window's start alone, at most
  every 5 s; it leaves the playing alone).
- **The first song of a new playlist or album.** The Music app then names a queue of 0 songs, for the whole song, and there is
  no list (iOS 27.2.1, car 2026-12-28). Its queue is named right once repeat or shuffle changes. So nbt_carplay presses
  repeat three times at once over the media HID: off, all, the song and back to where it was, whatever that was. The
  phone's repeat sign may flicker. Only in Apple's Music app, only while it names 0 songs, at most twice a song; a press
  that gets lost is made up for, and an app that does not answer is left alone. When the iPhone then names the length and
  says nothing of a list for 0.3 s it makes none, and is asked at once.
- A song is chosen from it only while the list has the song that plays at the place where it plays, the queue is as
  long as it was when the list came, and the iPhone has neither announced a newer list nor said that it has none.
  While that is not so (shuffle changed, a song put in or added, another queue) the open list stays, chooses nothing
  and opens no other (`/fs/ram3/nbt-cp-queue-wait`) until a new list takes its place. None on its way after 2 s: the
  request is made once more; after 10 s the list goes. No list in the cluster though the iPhone says there is one
  (another playlist, back from an audiobook): asked for again after 3, 12 and 24 s, three times for a song. Songs added at
  the end count as any change: the iPhone names the new length, not where the songs went in. An app without a queue, a list without titles, an iPhone that refuses
  5003 or does not answer: the track list. A song put into the queue in the moment before the iPhone says so can still
  be off by one.
- It stays for 10 s after the last key. iDrive's own list for that key is its empty one ("No entries exist") and
  closes 3 to 4 s after it, which takes ours off the cluster too: ours comes back once then, with one short flash. A
  second close without a key ends it.

Over iAP2 the request for the now playing (5000) asks for the queue too, which comes as a file on the file transfer
session our link has always declared; SetNowPlayingInformation (5003) plays a song of it. The queue is asked for with
attribute 17 and without 15, the number of its transfer: with 15 the songs' ids alone came, without it the songs with
their titles. The numbers and the sources (open code and notes, none of Apple's papers): `src/carplay/cp_queue.h`.

Seen in a car, parked (F32, 6WA, wireless CarPlay, iOS 27.2.1, 2026-12-28 and 29): new music started eight times, queues of
1 to 709 songs, the first songs of the list 1.1 to 3.0 s after the presses of repeat each time, repeat where it was;
playlists, albums and shuffle; the songs in the track list's place; the list growing while it is open; songs chosen there
playing as named (an earlier build). Music started with Siri four times: the list came three times; once the iPhone did not
answer the presses of repeat, and next and previous stayed. Not seen in a car: other apps than Music and Audible, repeat on
"all" or "the song", an iDrive that does not answer, and a 6WB.

## Known limits

- The HMI still sends its own list for the same keys, about 100 ms after them: "Connect telephone / before using" on
  PHONE, its media list ("CD/DVD not available" with CarPlay's source) on the roller, and closes it 3–4 s later.
  The cluster shows the last list it got, so nbt_knob sends its own again 40 ms after each of the HMI's (it
  subscribes to the HMI's FBlock CA for that). The HMI's list may flash for a moment. The track and phone lists are not
  sent again after the HMI's close: they close with it. The songs come back once (above). While the HMI has never
  answered the subscription, ours is sent again 250 ms after every key of the roller instead.
- The roller still reaches the HMI too. With the radio as the source the roller and the overlay menu are iDrive's
  (as the media keys always were); the phone lists and call screens work with any source. Our track list, songs or overlay
  menu still open when the source changes ends then, and iDrive's own list for the new source stays (2026-12-31).
- The text is cut at 25 characters, as the HMI does.
- The cluster's font (car 2026-12-04, one symbol per list): ASCII, very likely Latin-1, and of the symbols tried
  only › ★ ☆ • ·; arrows, media signs, notes, blocks, check marks and hearts show as `?`.
- Recent calls, favourites, dialling and rejecting use iAP2 messages nobody here had used before (InitiateCall,
  EndCall, StartListUpdates / ListUpdate). Their parameters are Apple's as known. Should the iPhone reject the
  identification with them, nbt_carplay sends it again without them (the CarPlay log says so). CarPlay then works as
  before, the phone lists say "not available", and Reject does nothing.

## Protocol

FBlock CA (KombiMiscFkts) instance 00, Status messages from our device to the cluster (0101). Three per list, a new
list id (80..FE here; the HMI counts from 01) for every new content. The exact layout is in
`src/android_auto/knob/kombi_list.hpp`, and its host test compares it byte for byte with the HMI's messages.

| fkt | Name | Content |
|---|---|---|
| C02 | KIListContent | transmission type 1; `00 00 00`, rows `[tag u16][id][content type][format 1][format 2][00 text UTF-16BE 00 00][symbol]`, end row `ff ff [id] ff ff ff 00 00 00 ff` |
| C03 | KIListPosition | `[id][rows u16][marked row u16][focus u16]`, rows 1-based, 0 = none |
| C01 | KIListInfo | `[id][format][phone][signal u16][00 ×6][e3][e4][e5]` |

The formats seen in the traces (2026-12-03):

| List | format | phone / signal | e3 e4 e5 | Rows (content type, format 1/2) |
|---|---|---|---|---|
| Phone list | 08 | 01 / level | 03 01 02 | 02, 00/01 |
| Dialling | 09 | 01 / level | 04 03 02 | 02, 01/01 info lines; 00/01 Hang up |
| Incoming | 09 | 01 / level | 04 02 02 | as above, Accept / Reject selectable |
| Call ended | 09 | 01 / level | 04 01 02 | 02, 01/01 |
| Station list | 01 | 00 / 0 | 03 01 03 | 01, 00/01; the station playing marked in C03 |
| Track skip | 03 | 00 / 0 | 04 04 03 | 03 00/02 symbol 01 (drawn as next), 02 00/01 title, 03 00/01 symbol 02 (previous) |
| Closed | 00 | 00 / level | 00 00 00 | none |

e5 02 / 03 picks the symbol top left (telephone / entertainment). The steering wheel: FBlock 15 instance 02, C30
roller (`80` up, `7e` down, further from `7f` more steps in one, `7f` none), C31 push (`01` / `00`), 400 PHONE.

## Base cluster (KOMBI low)

The base instrument cluster (BKOMBI: K-CAN only, no 6WA/6WB) has no device at MOST `0101`, so the FBlock CA lists
above go "not delivered" and the cluster shows "Not available" when the roller turns (F30 316d 2014, original NBT).
iDrive's HMI has a second path for it: FBlock `E0` (KombiInterface) instance `02` at the ZGW (`3002`), which passes it
on over K-CAN. The cluster shows one line: the list's focused row.

nbt_knob picks the path itself at each MOST link up. It sends one FktIDs Get each to `0101 E0/00`, `0102 E0/00` and `3002 E0/02`,
and all again after 1.5 s while the cluster has not answered. Any FBlock `E0` message from `0101`, or an `E0/00` Status from `0102` (the cluster's address in some F25 / F26, discussion 287, where `0101` refuses with an error), means CA lists to the address that answered, also a late one (the trip poll's answers count too). `3002` alone after 3 s means the base cluster, and knob.log
says `[Cluster] base cluster (KOMBI low): lists as one line to 3002 E0/02`. With no answer, the lists go to `0101` as
before. Code: `kombi_basic.hpp`, host test `test_kombi_basic_host.cpp`.

| `C04`, a Set (op 0) to `3002 E0/02` (write only) | Bytes |
|---|---|
| The line | `[list id][flags] 01 00 ff ff`, then the text: `00`, UTF-16BE, `00 00`; the list id is the icon (below) |
| Flags | `10` when the row is selectable, plus `2` first row, `1` last row, `3` a row in between (more than one row) |
| Clear | `00 00 00 00 ff ff 00 00 00` |
| `C05` | one byte of state (Get: `00`) |

Car 2026-12-23: `02 13 01 00 ff ff` + "NBT TEST" from our own MOST device showed on the cluster; list ids `01` and
`03` did nothing.

The list id is the icon left of the line. Car 2026-12-26, MINI F56 with the base cluster (kaiserdj, #251), with flags `00`:

| List id | Icon | nbt_knob uses it for |
|---|---|---|
| `01`, `02`, `05` | Radio, red-orange | `02`: the overlay menu (BMW's own) |
| `03`, `04`, `06`, `07` | Media player, red-orange | `04`: the track list |
| `08`, `09` | Speech bubble and handset, blue | `08`: recent calls, favourites |
| `0A` | Speaking person, blue, in a blue frame | an incoming call |
| `0B` | Contact, blue, in a blue frame | dialling, a call, call ended |
| `0C`..`0F` | Nothing, the trip computer stays | - |

The F30 (2026-12-28) shows the same icons for `01`..`0B`, also `01` and `03`, which showed nothing on 2026-12-23.
`0C`..`0F` show nothing in the F30 either.

F30, 2026-12-28, more: the row flags `12` / `13` / `11` (first, middle, last row) show the text as it is, with no
mark of their own; flags `00` give no check mark. The arrows `↑ ↓ ← → ↗ ↖ ↻ ↺` show as `?` in the F30 (sent as
they are, past our filter, so it is the cluster's font), while the MINI F56 draws them: a navigation line with these
arrows does not work in every base cluster. `›` and `‹` (the track list's rows) show in both.

Probed in the same MINI: the base cluster answers only at `3002 E0/02`. Its function list (FktIDs `00 1c 04 c0 60`) is
`000`, `001` and `C04`..`C06`; `C05` reads `00`, `C06` refuses a Get (`op F`, `03 00`). `3002 E0/00`, `E0/03` and `82/00`
do not answer, and `3002 E0/01` carries only the car's data (date and time, consumption, Check Control). So `C04` is
the only text this cluster shows, and it has no image channel. Unicode arrows (`↑ ↓ ← → ↗ ↖ ↻ ↺`) in `C04` show as they
are, and with flags `00` the line has no check mark: the check mark is the cluster's sign for "selectable" (`10`).

Limits:

- One line, at most 25 characters (the cluster shows no more: F30 and MINI F56), through the same symbol filter. The track list's arrow rows read "Next track ›"
  and "‹ Previous track". The arrows are written past the filter; if they show as `?`, they become `>` and `<`
  (`kbasic::kArrowNext` / `kArrowPrev`).
- The HMI writes its own line at every roller turn, and the last line sent stays. nbt_knob sends its line once more
  250 ms after each turn, push, long push or PHONE.
- The songs coming up (CarPlay's queue) go the same way, one song a step of the roller. Not car-tested on this cluster.
- After a push on next or previous the line goes back to the title: when the new one comes, or 2 s after the push if it
  stays the same. Until then another push skips again; a turn keeps the row it moved to. Car-tested in the F30
  (2026-12-30, Android Auto). The pause mark ("|| ") going away after a skip while paused is no new title: not
  car-tested yet.
- The HMI's close is never heard, so only nbt_knob's timeouts close a list (5 s, the track list 10 s).
- Navigation, the HUD and the trip computer: not on this cluster. It has no image channel, only this text line.
- Car-tested in the MINI F56: the flags as drawn (a selectable row has a check mark), "›" / "‹", the icons. In the F30
  (2026-12-28) and the MINI: 25 characters, and the icons `01`..`0B`. In the F30 also the check mark on a
  selectable row and non-ASCII text (`Grüße – Café ñ` shows as it is); not the arrows `↑ ↓ ← →` (`?`), see above.

## The data (nbt_carplay, `cp_iap2.c`)

| RAM file | Content |
|---|---|
| `/fs/ram3/nbt-cp-call` | `status direction` (CallStateUpdate), number, name |
| `/fs/ram3/nbt-cp-signal` | signal strength 0..5 (CommunicationsUpdate) |
| `/fs/ram3/nbt-cp-recents` | per call, newest first: `i`/`o`/`m`/`?` (received / dialled / missed) TAB number TAB name |
| `/fs/ram3/nbt-cp-favourites` | per favourite: `f` TAB number TAB name |
| `/fs/ram3/nbt-cp-nowplaying` | title, artist, `queue index queue count` (index -1: not known, or no queue) |
| `/fs/ram3/nbt-cp-queue` | `list number, index of the first song here, songs in the queue, songs here`, then a title per line |
| `/fs/ram3/nbt-cp-queue-wait` | the list above may not be the queue's: nbt_knob keeps it and chooses nothing |
| `/fs/ram3/nbt-cp-song` | from nbt_knob: `index list number`, the song chosen (SetNowPlayingInformation); a number that is no longer the list's is left |
| `/fs/ram3/nbt-cp-cmd` | from nbt_knob: `dial <number>` (InitiateCall), `end` (EndCall) |
| `/fs/ram3/nbt-aa-avgspeed-now` | from nbt_decoder: the running short-term average speed |

What to look for in the logs: in knob.log, `[Cluster]` lines (each list shown, closed, re-sent over the HMI's, every
push); in the CarPlay log, `identification REJECTED` / `identification again without`, `recent calls:` /
`favourites:` with the first entry's parameters, `signal strength`, `InitiateCall`, `EndCall`, the lines with `queue:`.
