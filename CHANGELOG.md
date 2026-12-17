# Changelog

Versions are named after the build date of the installer payload. Since 2026-12-07 the package version is the
GitHub build's name (`2026.12.07.17-b345a1ff`: UTC date, run number, commit) with `+CLEAN` or `+DIRTY`; iDrive's
Settings > About shows it for each slot.

## Unreleased (fork valinet/nbt-android-auto)

- **Wireless CarPlay over the head unit's own Wi-Fi module, no stick:** with no phone, board or stick on USB, the
  module makes the access point (`nbt_wifi --onboard`, BMW's `uaputl`); everything after it is as with the stick. Works in
  the car. Off with `wifi-onboard.off` ([docs](docs/WIRELESS-LOCAL-WIFI.md)). The commands that bring the module's access
  point up are from Nunovaz9117.
- **The car's own Wi-Fi name (local wireless mode):** `BMW-NBT-` and the last 7 characters of the VIN instead of
  `NBT-CarPlay`, so two cars next to each other no longer have the same network. The iPhone gets the new name over
  Bluetooth by itself. `ssid` in `wifi.conf` still sets another one. Host-tested.
- **Automatic Realtek Wi-Fi firmware download in the build (`scripts/local_setup.py`, build-tested):** `build_all.py`
  and `make_payload.py` now download and SHA-256-verify both `rtl8821aufw.bin` (from pinned FreeBSD `rtwn`, decoded
  from `.fw.uu`) and `rtw8822b_fw.bin` (from pinned `linux-firmware`), plus their licence texts, into `local/wifi/`
  automatically so they no longer need to be placed in `local/wifi/` or `local.7z` by hand.
- **Waze turn-card / speed-limit reader from the car's decoded surface (opt-in `decoder.snreadback`, car-tested 2026-12-16):**
  on the default hardware-decoder path (`nbt_decoder --hw`), creating `/var/opt/hmi/data/rw/NbtAndroidAutoRT/decoder.snreadback`
  lets the screen-nav reader thread read straight from the car's decoded NVVA surface at `sn_gap_ms()` cadence (250 ms
  confirming, 350 ms under 1 km, 500 ms with no card, 1000 ms otherwise; without it the rate stays as it was) instead of asking the iPhone for a key frame every second
  (`nbt_carplay`) and CPU-decoding it with FFmpeg. Turn-card-only samples copy only the top half of the luma fields
  via `nvvaMemfetch2D` (~300 KB, ~21 ms on car); speed-limit samples (`decoder.speedlimit`) run every 2.0 s (or
  immediately when confirming a new sign) via `NVVAVideoSurfaceGetBits` mode 0 (NV12, ~58 ms) + cached host
  de-interleave; an 8x8-px signature skips redundant `sn_read()` work when the card is unchanged. The GPU channel
  mutex (`g_nv_lock`) is gated strictly on active readback (zero overhead when off). Automatic fallback to the
  key-frame path (`/fs/ram3/nbt-aa-native/decoder.snreadfail`) if unavailable or failing; default off until fully
  car-validated. Host-tested (`src/android_auto/decoder/test_sn_readback_host.c`, `test_sn_gap_host.c`);
  [docs/DECODER.md](docs/DECODER.md).
- **Local wireless CarPlay recovery (car-tested 2026-12-16):**
  - `nbt_wifi` (`wifi_usb.c`, `wifi_health.h`, `nbt_wifi.c`): mark the stick wedged if a bulk-out abort times out instead
    of leaving `p->pending = 1` dropping outgoing frames; reset on initial beacon failure or 5 consecutive beacon
    failures (`rtwn_r21au_beacon` error 260); exit cleanly after unplug/wedge/leaked URBs so QNX `io-usb` releases all
    handles and `native_service` spawns a fresh process.
  - `nbt_carplay` (`cp_mdns.c`, `cp_wifi.c`, `cp_iap2.c`): actually re-announce `_airplay._tcp` over mDNS when the
    iPhone joins Wi-Fi or receives a DHCP lease; on Bluetooth iAP2, re-send `CarPlayStartSession` 3 s after a post-start
    DHCP lease (and every 10 s up to 3 retries), timing out cleanly at 45 s instead of hanging indefinitely in
    `"Wireless: iPhone joining the Wi-Fi"`.
  - `nbt_carplay` + `nbt_knob` (`cp_bt.c`, `nbt_carplay.c`, `bt_start.hpp`, `nbt_knob.cpp`): if `/dev/IAP1` returns
    `EBUSY` (held by BMW's `io-fs-media` when Bluetooth connected before `nbt_iapgate` started, e.g. replugging the
    stick after Bluetooth reconnected or plugging the stick in after boot), write `"busy"` to `/fs/ram3/nbt-cp-bt-wait`
    so `nbt_knob` cycles Bluetooth audio (`BTDDisconnectAs` / `BTDConnectAs` profile 3) and `nbt_iapgate` blocks
    `io-fs-media` on reconnect.
  - `nbt_knob` (`bt_start.hpp`, `nbt_knob.cpp`): `Open when connected` and `Resume playback` now wait until
    `/fs/ram3/nbt-aa-step` reports `"ready"` (first picture arrived) instead of firing as soon as `state=running`
    appears while wireless CarPlay is still waiting for a phone.
- **make_payload with a GitHub build (host-tested):** a build's output with `nbt_wifi` on a clone without
  `local\wifi\` gives a package without local wireless instead of stopping; a firmware that is there but wrong still
  stops it.
- **Bluetooth after wireless CarPlay (PR #86, car-tested 2026-12-16 with local wireless, the bridge board not):** with
  "Maintain Bluetooth" off, the 00 that iDrive sends back for the iPhone during a session is no longer kept as the
  driver's own choice, so the iPhone is connected again after the session. A selection counts as the plug-in's own only
  while `bt-audio-restore` names that phone, so an untick in iDrive right after a start stays the driver's. While local
  wireless CarPlay waits for the iPhone, its selection is given back at once instead of after a minute; the bridge board
  and the cable keep the minute.
- **The car's GPS in CarPlay, review fixes (PR #87, host-tested):** a refused identification drops the position only
  when the iPhone refuses the position itself; an unknown heading or speed is left empty in the RMC, and 359.995 and up
  goes out as 0.00; dead reckoning's positions are marked as estimated (GGA quality 6, RMC mode E; whether iOS uses them
  is not known yet); a wheel calibration more than 2 % off is saved after 10 stretches instead of 20; the test switch
  `/fs/ram3/nbt-aa-location-nogps` ignores the car's GPS for 5 minutes, to try dead reckoning without a tunnel.
- **Waze reader (PR #88, host-tested):** a card whose distance does not count down while the car drives on is dropped
  (Waze hung on the iPhone and the cluster showed 480 m for 5 minutes); a street number with "Str." or "Rd." is no longer
  read as feet; iOS's "not guiding" updates no longer clear the guidance the reader wrote.
- **Online Entertainment row on the older HmiMain3D B13322A (PR #91, host-tested on both binaries, needs a car):** the
  plug-in finds its page through `CHmiDescription`, and the remote application ids' offset and the park display's
  macro ids (10-12, or 12-14 on B13322A) are read from `HmiMain3D` itself (`oe_probe.hpp`), with the old values as the
  fallback.
- **The car's GPS in CarPlay (car-tested 2026-12-15, cable and wireless; a real tunnel not yet):** Features > "Use the car's GPS in CarPlay / Android Auto" (was "... for
  Android Auto", the same flag `car-gps-on`, still off by default, after a reboot) now also offers the iPhone the car's
  position over iAP2, wired and wireless (on one link of a session only, as iOS binds it to the first that offers it,
  DiPlay PR #157): GGA and RMC once a second, the car's speed (`$PASCD`), and, where the car's
  MOST bus has wheel counters and a yaw rate, `$PAGCD` and dead reckoning while the GPS is lost. Whatever the car does not
  give is left out; `/fs/ram3/nbt-aa-location-status` says what was found. Advanced > Dead reckoning shows the learning, its
  dates and how far off it is, and resets it. Off: CarPlay's bytes as before. Android Auto's
  part is unchanged. Host-tested (`src/carplay/test_location_host.c`, `src/carplay/test_iap2_location_host.c`,
  `src/idrive/test_vehicle_feed_host.cpp`, `src/android_auto/knob/test_motion_feed_host.cpp`);
  [docs/CARPLAY.md](docs/CARPLAY.md#the-cars-gps).
- **Wireless CarPlay with a USB Wi-Fi stick, no board (car-tested 2026-12-15):** with a TP-Link Archer T2U AC600
  (USB ID 2357:011e, RTL8821AU; the only stick supported so far, others need their driver ported) on the NBT's USB
  port, `nbt_wifi` makes the access point (5 GHz, channel 36, WPA2) and the iPhone, paired with the car's own
  Bluetooth, gets CarPlay over it: `nbt_carplay --wireless-local` runs iAP2 over the car's Bluetooth (`/dev/IAP1`),
  mDNS and the connect request itself. **Needs the head unit coded `BTAS_IAP` = `aktiv`** (iAP over Bluetooth; not
  coded: iDrive shows no cover art for an iPhone's music over Bluetooth), then the iPhone's Bluetooth connection
  redone from iDrive; `scripts/nbt_read_coding.py` reads the coding over ENET. The stick works when plugged in at boot
  or later; unplugging it ends the session, the bridge board and a phone on the cable come first (these mode changes
  are not car-tested yet). Settings in `wifi.conf` (`wifi.conf.default`), off with `wifi.off`. The firmware
  (Realtek's, not in the repository) comes from `local\wifi\` into the package. Host-tested
  (`src/wifi/test_wifi_host.c`, `src/carplay/test_mdns_host.c`, `src/carplay/test_wifi_link_host.c`);
  [docs/WIRELESS-LOCAL-WIFI.md](docs/WIRELESS-LOCAL-WIFI.md).
- **Local wireless: CarPlay back when the iPhone returns after going out of range (car-tested 2026-12-15).** Before,
  the car connected the iPhone once after the session, while it was still away, and the screen stayed at "Wireless:
  waiting for the iPhone over Bluetooth". Now nbt_knob asks the car to connect it while nbt_carplay waits (15 s after a
  session, then every 15 s). The connect asks for the right thing: BTDConnectAs takes one profile value (3 audio, as
  iDrive's own reconnect sends; 1 telephone; 2 telephone 2), not the selection's bits, so audio only (selection 02)
  had connected the iPhone as "telephone 2" without audio and the car opened no iAP for it. A connected telephone no
  longer stops the audio request while nbt_carplay waits, and when the telephone comes back first the audio is asked
  for 5 s later. When the audio comes back first and the iPhone does not start CarPlay, its telephone is connected
  30 s later (not car-tested). Car 2026-12-15: back about 5 s after the iPhone returned.
- **Audio source F6 — Online Entertainment row, MEDIA button and PDC return:** F6 is BMW's Online Entertainment 2
  (`OE_2`), which `HmiMain3D` already classifies as an Online Entertainment multimedia source (`cmdId 4`), only omitting
  it from `CHmiBestStateService` on the front head unit (zone 1 registers only `OE_1` / F3). The plugin now keeps the
  Online Entertainment row takeover and PDC return hook active when `Audio source: F6` is selected, dynamically decodes
  `OE_2` from `HmiMain3D` (`src/idrive/oe_audio_probe.hpp`), and registers it with `CHmiBestStateService` via
  `CBestStateProviderAbstract::registerForAudioSource` (slot 9), so leaving PDC, pressing `MEDIA`, and the Multimedia
  checkmark behave identically to F3 without switching MOST to F3. Host-tested (`src/idrive/test_oe_audio_probe_host.cpp`
  against both newer `HmiMain3D` and `HmiMain3D_B13322A`); needs car verification.
- **Log:** the iPhone's power update (`ae01`) is logged when it changes, for the sessions where the iPhone leaves USB
  right after authentication (JayJay #157). No change in behaviour.
- **Coming back to the phone's picture after more than 5 s** (from a menu, the radio, the camera): the picture is there
  at once. Before, iDrive's page underneath showed for up to a second until the phone's next picture came, and a
  return after a little under 5 s could show the picture, take it away and show it again. nbt_decoder counted the time
  the page was away as "the phone sends no picture" (`nbt_picture_stale.h`). Seen 29 times in the logs of 11 cars.
  Host-tested (`src/android_auto/decoder/test_picture_stale_host.c`, with two timelines from a car's log); not driven yet.
- **6WA: a larger, clearer speed limit sign, and quicker.** Radius 26 on the 6WA (11 before), 16 on its HUD, 18 on the
  colour HUD; the cluster program looks for a new turn or limit every 100 ms (250 before) and sends to the 6WA with
  tx 0, as to the HUD. [docs/CLUSTER-GUIDANCE.md](docs/CLUSTER-GUIDANCE.md).
- **Distance bar in the 6WB is a countdown now:** it appears full 300 m before the maneuver and is empty at it. Further
  out there is no bar, only the number. Before, it ran over the last kilometre: a fifth full at 200 m and all but empty
  for the whole approach, which told the driver nothing. Host-tested (`test_cluster_arrows_host.cpp`); not driven yet.
- **Cluster and HUD arrows redrawn (6WB, 6WA, 6WA HUD):** every maneuver arrow is now laid out in one design
  (`src/android_auto/knob/cluster_arrows.hpp`) and fitted into its display's box, so none leaves it. Seen in an F10 6WB
  before: a roundabout exit straight ahead lost its arrow head at the top edge and looked like a fork; an exit back
  towards the car lay on the way in; sharp turns ran out at the bottom; a right turn ended on the distance bar. The
  6WB's plane turned out to be drawn nearly flat (measured on photos), so the roundabout ring is a circle now, not an
  egg, and arrows are centred in the navigation area. On the 6WA the sharp turns no longer fold into a blob and the
  roundabout ring has the arrows' weight. A new lane row no longer clears and redraws the arrow. Host-tested
  (`src/android_auto/knob/test_cluster_arrows_host.cpp`: every maneuver number and roundabout angle stays in its box)
  and drawn on a PC simulator of both clusters; not driven yet.
- **Log:** `acp: certificate 908 bytes, check xxxxxxxx` gives the car's CarPlay certificate a fingerprint. It is the
  same on every start of one car; a different value on a connect that failed once ("the iPhone is checking the car",
  then a second try) would show that the certificate was read wrongly. No change in behaviour.
- **Radio panel skip buttons:** |<< and >>| on the radio panel skip the phone's track while CarPlay or Android Auto
  plays on our source (not during a call; on iDrive's own sources they stay iDrive's). They send FBlock 15/0C fkt C07:
  02 next, 01 previous, 00 released, found in Shadow-Ulli's logs (discussions 40 / 48). Host-tested
  (`src/android_auto/knob/test_panel_keys_host.cpp`); car-tested in two cars (2026-12-13, discussions 40 and 48).
- **CarPlay calls without Bluetooth: the caller is heard on incoming calls.** After the ringtone, the car takes about
  0.6 s to take the ring's connection (093) down. The call's hands-free path was started inside that time, and the
  car's `natp` then timed out on the speaker output and kept the call silent until hang-up ("AUDIO IS NOT AUDIBLE until
  next audio close" in the system log); the driver was still heard. Now the call path waits until 093 has left the
  car's source table (+300 ms, at most 2 s). Outgoing calls are unchanged. Seen on an F30 with NBT_B13322A
  (discussion 45); host-tested (`src/android_auto/knob/test_call_after_ring_host.cpp`); car-tested (2026-12-13, discussion 48).
- **6WA detection:** a 6WA that answers the start-up question (C04 on area 0x17) with an ErrorAck (op 9) is now taken
  for a 6WA, like the ones that answer with an Error (op F). An F10 6WA + HUD answered op 9 and was detected as a 6WB
  (discussion 38).
- **Service restart after a crash:** a `native_service` that was killed or crashed left its `service.lock`, and no
  service started again until the head unit rebooted. The lock now holds its pid; `nbt-aa-boot.sh` removes a lock
  whose pid is gone, after stopping the programs that service left running (not `nbt_decoder`). Tested in the NBT
  emulator, before and after.
- **Audio source (Advanced, after a reboot):** F3 (Online Entertainment, the default) or F6, the source used until
  2026-12-06 (io-amp `input_stereo_1`, 48 kHz stereo, as in 2026.12.04). For cars that play no sound on F3: try F6
  without another build. With F6, Multimedia's Online Entertainment row stays BMW's own (its source is F3), and
  choosing the source in iDrive does not open the phone's picture. Package file `audio-source` (`f6`), read by
  `native_service` at its start. By Snaggly; car-tested on their F30 with NBT_B13322A, which plays nothing on F3
  (discussion 14).
- **Sound quality:** a polyphase sample-rate converter (`src/carplay/hq_resample.h`, SSE on the NBT) replaces the
  straight line in CarPlay and Android Auto: flat to 20 kHz, aliasing about 100 dB down. CarPlay music is asked for at
  44.1 kHz on F3, so at 0 dB gain it reaches the amplifier bit for bit; the limiter's crossover no longer runs at
  0 dB. Less CPU than before for music at 0 dB. Car-tested on an F10 (2026-12-13): music, prompts, calls, all volumes.
- **Parking assistant:** the picture goes as soon as iDrive opens the park display, not only once the car reports R
  (the display can come first; with the picture still drawn the camera started under it, and once the car showed
  "park systems unavailable"). And after R, N, P without the car's "off", our page coming back ends it: before, the
  picture stayed frozen and the controller did nothing until the engine was switched off (F10, 2026-12-13).
  Host-tested (`src/idrive/test_pdc_state_host.cpp`).
- **Cluster street names:** the 6WB shows its one-byte text as Latin-1, not ISO-8859-15 (car 2026-12-13: "Lukšio"
  showed as "Luk¨io", "Žukausko" as "´ukausko"), so names with Š š Ž ž Œ œ € now go in UTF-16 like other non-Latin-1
  names.

- **Installer:** every command is checked before it is sent: nothing outside the two installed folders, no `.` / `..`,
  no wildcards; `--dry-run` prints what would change without changing it. The slot cleanup no longer takes `.` and `..`
  for files (it removed the slot it had just written). What the code can change on the car: docs/CAR-SAFETY.md.
- **Logging (Advanced):** "Enable persistent logging" (off by default, after a reboot) keeps the session logs on the
  head unit's storage, up to 20 MB, so they survive a crash or a restart; the page shows the sessions logged, the
  space they take and the storage's size. Every log now starts with the version that wrote it, and CarPlay's logs are
  copied to storage like Android Auto's. Advanced: Logging is the last row before the checkboxes. Not car-tested yet.
- **Reboot:** talks to the head unit's own diagnostic server; no gateway address to store or search for any more
  (the installer's Gateway field and Search button are gone). Not car-tested yet.
- **Decoder mode (default):** the picture decoded with FFmpeg and shown through the car's own video path; no more lag
  when the USB sound runs, up to 60 pictures/s. Used whenever `nbt_decoder` is installed (`decoder.off` = the old path); see
  [docs/DECODER.md](docs/DECODER.md).
- **Parking assistant:** while it is on, Android Auto stays out of the way; when it closes, Android Auto comes back
  (NAV), also right after boot before the controller has been touched.
- **Decoder:** each picture is shown as soon as it has arrived, not when the next one comes (the knob reacted late in
  apps that send few pictures, such as YouTube Music).
- **Car microphone:** Google Assistant and voice search hear the car's microphone (endpoint `/output_multich_0`,
  converted to 16 kHz mono); `NBT_MIC=0` turns it off. A long press of the steering-wheel voice button starts the
  Assistant while Android Auto is on screen; a short press stays with BMW's voice control. While the Assistant
  listens and answers, another playing source (radio, Bluetooth) is muted and the answer plays in its place; BMW's voice control pauses Android Auto music and
  plays it again afterwards.
- **Calls:** a call made or answered in iDrive pauses Android Auto music; it plays again when the call ends
  (`NBT_CALL_PAUSE=0` off). iDrive's call screen, which took the screen from Android Auto, is sent back.
- **Session:** 15 s without data from the phone before a session counts as dead (was 5 s), so a short stall freezes
  the picture instead of disconnecting; pauses are logged (`AA_USB_PAUSE`).
- **Video flow control:** the phone sends video only as fast as the decoder takes it.
- **USB sound:** three 4096-byte packages queued, writer threads at a higher priority.

## 2026.11.17 (fork valinet/nbt-android-auto)

Tested on a BMW F30 with NBT. Technical details: [docs/FORK-CHANGES.md](docs/FORK-CHANGES.md).

- **Bluetooth / AUX audio fixed:** after Android Auto had run, other sources no longer stay silent until an HMI reboot
  (the decoder switched off io-nme's audio for everyone).
- **Audio source:** the phone starting playback switches the car to Android Auto's source; leaving it pauses the
  phone, returning resumes it. (With the cable setup the source is AUX, and choosing AUX brings Android Auto to the
  front.)
- **Steering wheel:** roller = next / previous, push = play / pause, only on Android Auto's source; no song skip at boot; the roller stays
  with iDrive's contact list for 4 s after the phone button.
- **Controller:** BACK and tilt left / right stay in Android Auto, also with split screen on; NAV brings Android Auto to
  the front; NAV pressed again in Android Auto switches to the phone's audio (AUX) or play / pauses it. These act only
  while a session runs.
- **Start at boot** button (on / off); the service starts right away instead of after 15 s.
- **Parking assistant:** Android Auto comes back when it closes.
- **Night mode:** Android Auto (Google Maps, Waze) goes dark when the headlights are on.
- **Android Auto sound over USB:** music, prompts and system sounds play through the car as their own source (no
  cable); NAV in Android Auto switches to it. The cable setup stays available (`media-jack`).
- **Restart system** button and `scripts/nbt_reset.py` (reboot from a laptop).
- One hold screen instead of 8; USB reads wait 8 s instead of 2 s; Bluetooth audio keeps working while Android Auto
  runs.
- Docs: [docs/WORKFLOW.md](docs/WORKFLOW.md) (commands), [docs/SSH-ACCESS-SERIAL.md](docs/SSH-ACCESS-SERIAL.md) (free
  SSH unlock over the debug serial port).

## 2026.11.10.2

Tested on the car (BMW F07 2014, OnePlus 7 Pro), including install with the installer.

- **Fewer drop-outs:** picking the "exit" icon in the Android Auto rail no longer ends the session ("connected but
  nothing works"); the projection is handed back to the phone after half a second.
- **Clean session end:** before stopping, the service now says goodbye to the phone (ByeBye). After a service restart
  the phone no longer stays stuck until Android Auto is force-stopped.
- **No false "replug the phone":** a session that ran for at least a minute no longer counts as a failed attempt.
- **More reliable menu entry:** the plugin sends at most one hold command per second (two commands 50 ms apart in the
  middle of an iDrive page animation were ignored).
- **Cluster:** smoother road shields and digits (anti-aliased), distances like "5.4" show correctly (the cluster font
  has no comma), the distance bar appears only below 1 km.
- **Diagnostics:** the restart snapshot now includes the session, decoder and video logs of the current boot.
- Fix: updating `nbt_cluster` while it was running failed ("Resource busy").
- Investigated and documented, not shipped: hardware decoding (`-wd 1`, more delay) and a map picture in the cluster
  (the 6WB cluster shows bitmaps only in the top line), see `docs/CLUSTER-HUDTERMINAL.md`.

## 2026.11.09

First release candidate: wired Android Auto with hardware video, iDrive controller, menu entry with autostart, cluster
turn-by-turn guidance, installer for Windows and Python.
