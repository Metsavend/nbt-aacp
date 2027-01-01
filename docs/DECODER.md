# Decoder mode

The default picture path: `nbt_decoder` decodes the phone's H.264 on the CPU with FFmpeg and hands every picture to
the car's NVIDIA video library, which shows it in iDrive's EARLYVIDEO window. It replaces `fifo_http` + Cinemo
(`decode_runner`) + `nbt_hwvideo` for the session. Source: `src/android_auto/decoder/nbt_decoder.c` (its header
has the details below in short form).

Why: Cinemo's software decoder needs about 45 % CPU for about 28 pictures/s on this head unit. With the USB sound
running as well it fell behind, its queue grew and the picture lagged several seconds. FFmpeg with its SIMD assembly
decodes an 800x480 picture in about 7 ms on the car.

## Settings

Used whenever `nbt_decoder` is installed, at 60 fps; no file is needed. Optional files in
`/var/opt/hmi/data/rw/NbtAndroidAutoRT`, read at boot:

| File | Effect |
|---|---|
| `decoder.off` | Do not use the decoder mode: the old picture path (Cinemo). Without it the decoder mode is used whenever `nbt_decoder` is installed (the installer ships it when the build has it) |
| `decoder.30fps` | Ask the phone for 30 pictures/s instead of 60. Default: 60 (`NBT_VID_FPS`, core patch `nbt-aad-sdr_builder-video-fps.patch`). The car's stream is set to 60 either way |
| `split800` | The 800x480 picture 1:1 at the left edge (`--size 800x480`), iDrive's split screen stays visible; otherwise stretched to 1280x480 |
| `decoder.stale` | Milliseconds without a new picture before the window is hidden (default 5000, `0` = never) |
| `decoder.800` | Full screen: the old 800x480 picture stretched to 1280x480. Default (without it): sharp, the phone draws 1280x720 with its interface in the top 480 rows, shown 1:1 (`--rows 480`); 2.4x the pixels to decode on the CPU |
| `decoder.sw` | Software decoding (FFmpeg on the CPU) instead of the car's own H.264 decoder (`--hw`, see below; the default since 2026-11-27). "Decode picture in software *" in Settings > System > Developer Options; applies after a reboot. (`decoder.hw` is no longer read) |
| `decoder.snreadback-off` | Present: readback off (on by default since 2026-12-19, owner: it works; until then opt-in with `decoder.snreadback`, now ignored). Readback (read every second): on the hardware decoder, read Waze's turn card (`decoder.screennav`) and speed-limit sign (`decoder.speedlimit`) directly from the car's decoded NVVA surface (`NVVAVideoSurfaceGetBits`, mode 0 NV12) instead of requesting key frames every second and CPU-decoding them. Automatic fallback to key frames (`/fs/ram3/nbt-aa-native/decoder.snreadfail`) if the symbol is missing or readback fails 3 times in a row |
| `decoder.panelx`, `decoder.panely` | The box's position in Android Auto's window (default: right edge at 1259, y 96; see [Overlay placement](#overlay-placement)) |
| `decoder.altoverlay` | "Show overlay on the left side" in Display: the trip computer box next to the phone's navigation bar, lower (the volume popup and the frame rate box stay) (read every second, see [Overlay placement](#overlay-placement)) |
| `decoder.cpbar`, `decoder.aabar` | Pixels: the width of CarPlay's dock / Android Auto's rail, in place of the provisional 140 / 110 while they are measured ([CAR_INPUTS.md](CAR_INPUTS.md#cp-navbar-width)) |
| `decoder.fuelscale` | Microlitres of fuel per count of CDS `engine.consumption`, x1000 (default 1000), for the box's instantaneous consumption |
| `decoder.panelbg` | The box's background as hex RRGGBBAA (default 000000B4, translucent black; FF = opaque). Text and icons are white on a dark background and black on a light one; the 1 px outline is derived from it (lighter on dark, darker on light). Grey is exact; with a coloured one red and blue may come out swapped (not traced) |
| `decoder.panelflip` | The box's bitmap: 1 rows reversed, 2 columns reversed, 3 both (default 0) |
| `decoder.showfps` | Frame rate overlay in the top left corner: pictures shown in the last second, updated every second, white on opaque black ("Show frame rate" in System > Developer Options; read every second; nothing drawn or uploaded while off; full width only, like the box) |
| `decoder.panelsize` | The box's size, set by "Widget size" in iDrive's Android Auto page: `full` = full width (384 px); none (the default) or `small` = 256 px (same right edge, x 1003) with two pages, page 2 with `/fs/ram3/nbt-aa-panel-page2`; `trip` / `car` = 256 px with only that page. "Use large info overlay" in iDrive's Advanced settings writes `full` or removes it; read every second, the box changes size at once |
| `decoder.args` | One line of extra arguments for `nbt_decoder` |
| `decoder.bgvideo` | Keep decoding while the Android Auto / CarPlay page is not on screen. Default (since 2026-11-25): nothing is decoded then; Android Auto gets video focus NATIVE and pauses its video, `nbt_carplay` drops the iPhone's frames; back on the page both send a fresh key frame |
| `decoder.delay` | Seconds after iDrive's `MARKER HMIReady` before the first session at boot (default 2) |
| `decoder.showdelay` | Seconds of uptime before Android Auto is brought to the front (start at boot, long BACK, AUX; default 40) |
| `decoder.timeout` | `NV_NMSDK_TASK_TIMEOUT_MS` for the video calls (default 3000) |
| `decoder.repeat` | Milliseconds without a new picture before the last one is handed to the car again (default 50, `0` = never) |

Reboot after changing them.

## How it runs

`native_service` starts `nbt_decoder --input annexb.fifo --ready http.ready [--size 800x480]` once and
keeps it for all following sessions: each session opens the FIFO as writer and closes it at the end. Starting and
killing the program per session froze the whole iDrive display when the phone was plugged in again (car
2026-11-18/19, once "NO SIGNAL" and an iDrive restart).

It also outlives service restarts (2026-11-24): a second `nbt_decoder` in the same boot gets no picture (the window
server keeps the first stream's window: "window 1024 ... already allocated", "buffer increment mismatch", and the car's
decoder runs out of surfaces), and before the stream was closed on exit the head unit went down. `native_service`
leaves it running when it stops and writes `decoder.pid` and `decoder.argv` into the runtime directory; the next run
takes it over when the arguments are the same (or only `--hw` is missing, after `decoder.hwfail`; checked with
`pidin -p <pid> arg`), otherwise it ends it and starts a new one (picture mode or Software/Hardware changed on iDrive's
page). A new one after a car stream already existed in this boot (`decoder.streamed`, written by `nbt_decoder`) gets no
picture: `native_service` writes `reboot.required` (RAM, until the next boot) and `reboot=1` into the state file, and
iDrive's Android Auto page shows "Please restart the system" ("Restart system" is on the same page). `annexb.fifo` stays while it waits on it, and `boot.sh` does not replace its program file: a new `nbt_decoder`
in the package runs after a reboot.

Inside `nbt_decoder`:

- **Main thread** (inside libKD's `NvKdLaunch`, which the video calls need): reads the FIFO, cuts the Annex B stream
  into access units (a new one starts with AUD, SPS, PPS, SEI or types 14-18 after a slice, or with a slice whose
  `first_mb_in_slice` is 0), decodes them with FFmpeg (one thread, low delay), converts I420 to NV12 and puts the
  picture into a three-picture mailbox; a picture not yet taken is replaced by the newer one. It also runs the window
  policy at least every 20 ms.
- **Display thread:** takes the newest picture and, while the window is shown, uploads it (`VideoFrame`) and presents
  it (`VideoRenderFrame`). With nothing new for 50 ms (`decoder.repeat`) it hands the car the last picture again: the car
  fades the window out when no picture comes for a short while. On still screens the phone sends few pictures
  (YouTube Music ~6/s against ~30/s in Waze), and the picture and iDrive's page alternated about twice a second
  (car 2026-11-19).
- **Window policy:** shown while the Android Auto page is in front (no `/fs/ram3/nbt-aa-hidden`), the session runs
  (`/fs/ram3/nbt-aa-state` says `state=running` and is at most 5 s old; a stop counts after 1.5 s), the session has
  sent its first picture and pictures keep coming (`decoder.stale`), or, with CarPlay on a still screen, the iPhone's
  keep-alive does (`CP_ALIVE`: nbt_carplay writes one into the FIFO at each of its empty screen messages, one a second;
  with Android Auto aa_video_capture.cpp writes it once a second while the phone's data keeps coming and its last picture is the one shown).
  Hiding waits 400 ms so short page changes do not blink, except for BMW's camera: with reverse just engaged (`/fs/ram3/nbt-aa-gear` turns 2, for 1 s) or the parking
  assistant on (`/fs/ram3/nbt-aa-pdc` is 1) the picture goes at once (see below). The plugin takes the hidden flag away
  first thing when its page is back. Position, size, z-order and visibility are set again every 2 s.
- **Under iDrive's popups:** in front of iDrive's window (z 64; iDrive's is 256, the lower one is in front) the picture
  would cover them, so until 2026-12-22 it was hidden for their time, and a Comfort / Sport popup stood on an empty page for
  8 s. BMW's own video (1052, TV and camera) is always behind iDrive's window: the page has a see-through layer
  (`layerrectangle2d`, painted with alpha 0) and iDrive draws its popups over the video. iDrive's page type for a phone's
  screen (`<terminalUI>`, our page 13) has that layer too, over the whole page. Its property 49
  (`TERMINALUI_VIDEMODEVISIBLE`) switches it on, and the plugin does so while a session shows its picture
  (`holdLines()`). BMW's video service would also have to unblock it, for BMW's own video only, so our page has a rule of
  its own in the plugin's copy of the car's rules (`rules_patch.hpp`, `phonePage`): the layer unblocked from the start, from
  the left edge on, without BMW's blue pictures of the page's sides ("press MENU to exit"), which it draws over the layer,
  and with the title and the lines where iDrive's list pages have them. While
  the page is on the screen without the focus (a popup, the option panel, or iDrive changing pages) the plugin sets
  `/fs/ram3/nbt-aa-behind` (`behind()`) and the picture goes to z 300: behind iDrive's window, before its map and camera
  windows (511 on). The phone keeps sending, the controller belongs to iDrive. The drive mode screen and the option panel
  cover the whole page themselves, so the picture shows only up to their first frame and again from the page's next one.
  The window server composes a frame at each picture we hand over and waits for the display, so behind iDrive's window
  they go out on an even beat of 17 ms, a new picture or the last one again (`BEHIND_BEAT_MS`): above 60 a second its
  queue fills up, a hand-over blocks up to 77 ms, decoding with it, and the popup jerks (car 2026-12-23).
  Its focus back: behind for 1 s more, while iDrive moves its popup out. The page gone: hidden at once; an iDrive key
  (MENU, MEDIA ...): 1 s later. Never behind with reverse or the parking assistant (the camera is further back). On a
  head unit whose rules file has that page type in another form the picture is hidden for a popup as before.
- `SIGTERM` hides the window, closes the car stream (`VideoStreamDestroy`, `VideoBufferDestroy`, `VideoClose`; also
  when hardware decoding is given up) and ends the program with `_exit()`; returning through `NvKdLaunch` crashed in
  the libraries' cleanup. Without the close the stream stayed in the window server after the process ended, as it
  looks: the next `nbt_decoder` (service restart) showed garbage and the head unit went down (car 2026-11-24).

**Reverse and the head unit reset.** The window server composes the screen at the pace of our stream. When the
stream goes silent it draws nothing for about 0.25 s and then says "missed frame mode on". If the camera's stream
starts before that, the server can stop at `WalServerInterface_NVIDIA.cpp(1526)` "buffer[curr].m_bufLock" (window 1024)
when the camera closes, and the head unit resets. With the 0.4 s wait above this happened when the camera came
quickly, usually from the second reverse of a boot on (the first is slower: BMW's video app registers with the server
first). So the picture goes as soon as reverse is engaged, which leaves about half a second of silence before the
camera's stream. In the system log, "missed frame mode on" should come before the camera's "NEW STREAM" at every
reverse.
A car coded without a camera, without the rear view and without the parking display shows nothing in reverse, so there
the picture stays: the plugin reads BMW's own coding table (`coding_row.hpp`) and sets
`/fs/ram3/nbt-aa-no-reverse-view`. The parking assistant's flag still hides it.

The same stop comes on the way back when a picture of ours is handed over before the camera's stream is closed (the
window server's code run as a model, 2026-12-22: a stop in 4 to 10 of 10 tries with the first picture 1 to 60 ms before
the close, none after it; the car's one recorded exit had it after). So the decoder listens to the window server
(`wal::WalListener`, its "window created / destroyed" events go to every client) and shows our window again only once the
stream of window 1052 is closed, at most 3 s after our page is back. Its log says "BMW's video: stream closed" before
"window: shown". The events come in the car (F10, 23 to 25 December 2026).

**The front side cameras.** Their picture carries a number that changes about every 80 ms. The window server looks at it each
time it draws: the same number as before counts 1, a new one takes 2 off, above 14 it gives the camera up and the picture is
grey till it is opened again. It draws at the pace of the only video stream there is, 30 a second for the camera alone, and
with a second stream open at 60, whether that one is shown or not. At 60 it looks 4 to 7 times at the same number and the
count is above 14 after about half a second; the rear camera never got there in our logs.

So our stream is closed while the side cameras are open (`side_camera`). The plugin writes 100 into `/fs/ram3/nbt-aa-pdc`
when iDrive opens them. The stream goes only while the window server's events say that BMW's is closed (it comes 0.5 to
1.1 s after the button; from one camera to another there is a gap of about 0.6 s), because closing ours beside it resets the
head unit. On the way back nothing is read from the phone until BMW's stream is closed, then the next key frame sets up a
new stream: 140 to 180 ms in the F10, the first picture 0.7 to 1.1 s after the phone was asked for one. Closed again
within half a second, the phone's side has not seen the page go, so `nbt_decoder` leaves `decoder.key` in its RAM folder and a
key frame is asked for all the same (18 s of black in the F10 without it, 26 December 2026). A phone that connects while they
are open gets no stream until they are closed, and is asked for a new key frame then. Kept as before with
`decoder.bgvideo`, and where the window server's events don't come. Log: "side cameras: our stream handed back in .. ms".
Closing a stream and opening another in one process needs BMW's own order (method 18 first, then the buffers, the stream,
the close) and the field at `CVideo+0x5c` cleared after the second VideoOpen; both from PCichowczyc's F11 (discussion 120).
Four times in the F10, 26 December 2026: not grey.

`nbt_decoder --bench FILE` decodes a recorded stream as fast as possible and prints the rate, without the display.

## The car's video interface

From `/lib/libnmsdk.so`, `/lib/libKD.so` and `/opt/sys/lib/libwal_nvidia.so` (2014). libnmsdk exports
`CNvVideoBase` with full C++ signatures, so the virtual method table and the argument types are readable directly:

| Slot | Method |
|---|---|
| 0 | `Init()` |
| 2 | `VideoOpen(void** handle, ICallback*, INvAvSync*, CConfDecoder*)` |
| 4 | `VideoConfigure(handle, const CConfVideo&)` |
| 5 | `VideoFrame(handle, EVideoFormat, const uint8_t** planes, uint32_t* pitches, int64_t pts, EPictureFormat, void*)` |
| 12, 13 | `SetVideoSource`, `SetVideoDestination(handle, const CRect&)` |
| 14 | `VideoBufferCreate(void** buffer, width, height, float, bool)` |
| 16 | `VideoRenderFrame(buffer, handle, CVideoRenderFrameParams*)` |
| 17 | `VideoStreamCreate(handle, void** buffers, count)` |
| 3, 15, 20 | `VideoClose(handle)`, `VideoBufferDestroy(buffer)`, `VideoStreamDestroy(handle)` |

Every call is queued to the library's worker thread and waits for it, at most `NV_NMSDK_TASK_TIMEOUT_MS`.

- **`CConfVideo`** (13 words, `OnVideoConfigure`): width, height, two floats, the second being the frame rate,
  the decoder type in word 5 (0 = none, pictures come with `VideoFrame`; 1-2 MPEG-2, 3 H.264, 4-6 VC-1, 7 capture), a
  64-bit value in words 9-10, the surface count (1-20) in word 11 and the stream id in word 12, which becomes stream
  property `0x1789` of `kdCreateStreamNV`. The library allocates that many NV24 surfaces.
- **Frame rate:** `OnVideoRenderFrame` holds each picture for two display refreshes when the configured rate is below
  32, for one otherwise. Configured with 30, the stream can show at most 30 pictures/s whatever the phone sends (car
  2026-11-19 with 60 fps from the phone: every upload took ~31 ms and pictures were dropped); with 60 it shows them all. Since 2026-12-28 always 60: with 30 the
  picture stopped for good at the start on three cars (discussion 418), and a phone that sends 30 runs on 60.
- **`VideoFrame`:** `EVideoFormat` 1 = NV12 (2/3 = YV12 with U/V in either order, 4/5 = packed 4:2:2). The library
  takes a free surface and converts the picture into it on the CPU (`NVVAVideoSurfacePutBits`, NV12 to NV24): this is
  the ~13-15 ms "upload". It waits for a free surface, and surfaces come back only once the stream is composited on
  screen, so the program does not upload while its window is hidden.
- **`VideoRenderFrame`:** parameter word 0 = picture structure (3 = frame); surface 0 = the one `VideoFrame` just
  filled. Byte 0x14 is set to 1 (its meaning is not traced).
- **Windows** (`wal::LayerId` in libwal_nvidia): 1024 `EARLYVIDEO`, 1052 `VIDEO`. The stream with id -28 lands in
  EARLYVIDEO (1052 - 28), which iDrive leaves alone while Android Auto is in front. libwal_nvidia's
  `WalHmiInterface` (`setWindowPositionAndSize`, `setZOrder`, `setVisible`) places, raises and shows it.

## Hardware decoding (`decoder.hw`, test)

`libnmsdk.so` contains NVIDIA's H.264 decoder for the GPU's video engine (NVVA, microcode for G82, G98 and GT212):
`INvVideo::VideoDecode` (method 6) takes one picture as its slices plus a picture description
(`nvh264bspPictureDecode`) and decodes into one of the stream's surfaces; `VideoRenderFrame` shows a surface given in
its parameters (offset 0x0c) without any copy on the CPU. With `--hw`:

- FFmpeg only parses: its VDPAU interface (hwaccel `h264_vdpau`, no libvdpau) keeps the reference pictures and hands
  each picture over as `VdpPictureInfoH264` and its slices (each after `00 00 01`). `nbt_hwdec.h` rewrites that into
  the library's layout: the offsets are those `h264BSP2NVVA` (libnmsdk 0x34d90) reads, checked by running that
  function in an emulator on what `hw_bsp_fill()` writes (every field and reference came out as VDPAU's).
- The stream is configured for decoder type 3 (H.264, `NVVADecoderCreate` with 16 references) at the coded size with
  as many surfaces as its reference count asks for, 12 to 20 (`hw_surfaces()`; always 20 until 2026-12-31, 28 MB of video memory at
  1280x720). FFmpeg's frames carry a handle for each; the first picture decoded into a handle takes a surface from the
  library (surface `-1`: taken and kept), later ones reuse it. References are rows of a table (8 bytes per row, the
  surface first) indexed by handle. The three pictures between decoder and display hold their frames, so FFmpeg does
  not decode into a surface that may still be shown.
- `--rows 480` (the sharp full-screen default): the source rectangle is the top 480 rows, copied 1:1 into stream
  buffers of 1280x480, which the window shows 1:1. If the car refuses buffers smaller than the coded 1280x720, the
  destination is the whole 1280x720 buffer instead (the rows scaled up 1.5x, then down again by the window); `--hw-scale`
  (in `decoder.args`) asks for that from the start, to compare. Car 2026-11-23: the 1280x480 buffers are accepted
  (`video: stream 1280x720 (buffers 1280x480)`), 1,471 pictures in 45 s, 0 errors.
- **In-place resolution switching (CarPlay 1280x480 <-> Android Auto 1280x720):** when a new session's coded size differs
  from the already-open hardware stream, `nbt_decoder` pauses the display thread, releases held frame references, aborts
  the subpicture, saves `CVideo + 0x15c` (the 8-bit KD frame sequence counter), calls `VideoConfigure` again on the
  existing `g_car.stream` (`CNvVideoKDWM::OnVideoConfigure` runs `CVideo::Destroy()` to replace the `NVVADecoder`,
  NV24 surfaces, mixer and subpicture without touching the `kdCreateStreamNV` stream or the 1280x480 output buffers),
  restores `CVideo + 0x15c`, replaces the 1-layer mixer, re-applies `SetVideoSource`/`SetVideoDestination`, and reopens
  the subpicture overlay. No head-unit reboot is needed.
- If the car refuses the decoder at the start, the CPU path takes over in the same run. If decoding never works
  (10 pictures) or keeps failing (100 in a row), `nbt_decoder` writes `decoder.hwfail` (in `/fs/ram3/nbt-aa-native`)
  and ends; the session ends with it, and `native_service` starts it again without `--hw`: the CPU decodes until
  the next boot.
- Not covered: streams with their own scaling matrices (High profile; the phone's encoders do not send them so far):
  `nbt_decoder` gives up as above.
- **Screen-nav surface readback (on by default since 2026-12-19, off with `decoder.snreadback-off`; opt-in with
  `decoder.snreadback` until then; car-tested 2026-12-16):**
  with `decoder.screennav` (and optionally `decoder.speedlimit`) on the hardware decoder, the reader normally asks
  `nbt_carplay` for an iPhone key frame every second and decodes it on the CPU with FFmpeg. Unless
  `/var/opt/hmi/data/rw/NbtAndroidAutoRT/decoder.snreadback-off` is present, `nbt_decoder` resolves
  `NVVAVideoSurfaceGetBits`, `_NVVAVideoSurfaceGetLayout`, and the NVVA memfetch primitives (`nvvaMemfetch2D`,
  `nvvaSemaphoreAcquire`, `nvvaSemaphoreRelease`, `dmaKickoff`) from `libnmsdk.so`, pins the newest hardware-decoded
  `AVFrame` in a single snapshot slot at the reader's cadence (`sn_gap_ms()`: 250 ms confirming, 350 ms under 1 km,
  500 ms with no card, 1000 ms otherwise; the key-frame path keeps 500 / 2500 ms), and copies the surface on the priority-8 reader thread before releasing the frame immediately:
  - turn-card-only samples use `nvvaMemfetch2D` directly on the top half of the luma fields (300 KB at 1280x480 vs
    900 KB full-frame; car-proven ~21 ms each vs ~59 ms full-frame);
  - speed-limit samples (`decoder.speedlimit`) run every 500 ms (150 ms while confirming a new sign) using
    `NVVAVideoSurfaceGetBits` mode 0 (NV12 via `memcpy`, ~58 ms) + cached-RAM de-interleave into `g_sn.uv` (< 0.5 ms;
    car 2026-12-16 showed mode 1 YV12 took 129 ms because `libnmsdk` `0x6e440` does byte-by-byte reads from the
    uncached GPU staging buffer);
  - an 8x8-px signature over the two turn-card regions skips redundant `sn_read()` OCR when the card pixels have not
    changed (never skipped while confirming a new reading, with a forced full `sn_read()` at least every 4 s).
  While readback is active (no `decoder.snreadback-off` and no `/fs/ram3/nbt-aa-native/decoder.snreadfail`),
  `nbt_carplay` suppresses its 1 s reader key-frame requests (keeping the separate 3 s still-screen and page-return key
  frames unchanged). All `INvVideo` calls (`QueueTaskAndWait` on `CNvVideoKDWM`'s worker thread) and surface readback
  are serialized under one leaf mutex (`g_nv_lock`) **only while readback is active** (CarPlay + `--hw` +
  readback on + `decoder.screennav`/`decoder.speedlimit`; zero mutex calls otherwise, with a display-thread
  barrier on enable and drain on disable). Car 2026-12-16: unlocked concurrent `GetBits` wedged `VideoRenderFrame`
  with `0x80190053` after ~17 s; with `g_nv_lock`, 866 consecutive readbacks ran over 7.6 min at 30 fps with 0 decode
  or render errors and 0 dropped frames (full 900 KB `GetBits` ~59 ms each). If `NVVAVideoSurfaceGetBits` is missing,
  readback fails 3 times in a row, or `VideoRenderFrame` fails twice in a row during readback, `nbt_decoder` writes
  `decoder.snreadfail` and falls back to the key-frame path (and `nbt_carplay` resumes the 1 s key frame within a
  second); creating `decoder.snreadback-off` stops readback and clears `decoder.snreadfail`. On `car_reconfigure_hw()`,
  session reset and exit, `nbt_decoder` disables readback and drains any queued/in-flight readback before touching
  surfaces.

Log lines start with `hw:` (stream set-up, first picture, the surface of each handle, failures, a count every 5 s).

Car results: 800x480 at 30 fps, 0 errors, about 0.6 ms per picture on the CPU (parsing and hand-over only); 1280x720
(Baseline, level 3.2) at 60 fps with the top 480 rows shown, 0 errors.

Which decoder a session used: `video: stream` says `decoded by the car` (hardware) or `pictures from the CPU`;
`decoder.hwfail` in `/fs/ram3/nbt-aa-native` means the hardware decoder gave up until the next boot.

```
%CAR% "grep -h -e 'video: stream' -e 'hw:' /fs/ram3/nbt-aa-native/nbt_decoder-*.log | tail -20"
```

## Boot

Shown at boot before about 34-40 s, the picture stalls for good: every `VideoFrame` waits the full timeout
(`0x800f0053`), because the window is not composited yet and no surface comes back. Hence:

- with the phone plugged in at boot, the session waits for iDrive's `MARKER HMIReady` in the system log (+`decoder.delay`);
- "start at boot" brings Android Auto to the front only from 40 s of uptime (`decoder.showdelay`); the session itself
  starts as early as before. Since 2026-11-20 every show request (NAV, AUX, after parking) waits for that too; the HMI
  plugin keeps the request and takes it at 40 s.

Plugged in later, nothing waits.

What is known about leaving the wait out (BainHAMMER, F34 with NBT_G14024I,
[#408](https://github.com/valinet/nbt-aacp/issues/408#issuecomment-8216561285), three cold starts on 2026-12-30):

- `nbt_decoder` started at 27.9, 31.1 and 35.7 s, before `HMIReady` (38 to 41 s), and nothing stalled. That was with `--hw`,
  which has no `VideoFrame`; the stall of 2026-11-18 was with the CPU decoding and a start at 19 s.
- A fourth start began at 23.0 s, 14 s before `HMIReady`: picture from 26.3 s, one hitch in the first 5 s (up to 0.8 s for one picture),
  then even, 0 errors. One start in one car.
- An Android phone that is on the cable from the start does not switch, with the wait or without it, and is then left alone until it is
  plugged in again: BMW's `aoap-switch` and `io-fs-media -dpfs` hold it (`AOA_ATTACH_FAILED code=16`, busy, in `switch.log`). With those
  two ended for that bus and device it switched at the second try, both ways
  ([their test](https://github.com/valinet/nbt-aacp/issues/408#issuecomment-8219195984)). `native_service` does that now
  (`end_android_usb_handlers`, PR 508).

## FFmpeg build

FFmpeg 2.8.22 with only the H.264 decoder, LGPL 2.1 (no GPL or non-free parts). The QNX toolchain has no bash, perl or yasm,
so FFmpeg's `configure` and assembler cannot run with it (details in `scripts/ffmpeg_qnx.py`):

- `configure` ran once on Linux for a 32-bit x86 QNX target; its `config.h` / `config.asm` were adjusted for QNX 6.5
  and GCC 4.4.2 and are kept in `src/android_auto/decoder/ffmpeg/` with the list of needed files and their SHA-256.
- `build_all.py` clones FFmpeg `n2.8.22` once into `local/`, checks every file, assembles the 22 assembly files with
  yasm 1.3.0 (on Windows always the official `yasm-1.3.0-win64.exe`, downloaded once into `local/`, SHA-256 checked) and
  puts sources and objects into the work folder.
- `scripts/build_qnx.py` probes the QNX C library for the values configure would have checked, compiles the C files
  with qcc and puts everything into `libavcodec.a` / `libavutil.a`. The libraries are kept in
  `local/ffmpeg-lib-<key>` and reused until an input changes (the first build takes a few minutes).

Without the assembly the car decoded a picture in ~10 ms, with it ~7 ms.

## Car results (2026-11-19, 800x480)

| | 30 fps | 60 fps |
|---|---|---|
| Decode | ~7 ms (~10 ms while driving with the map moving) | ~7 ms |
| Upload (`VideoFrame`) | ~13 ms | ~14-15 ms |
| Replaced before upload | 43 of 133,410 pictures in 75 min | 18 of 1,920 in a minute of scrolling |
| CPU (`aps show -v`, 10 s) | | total ~58 %, partition `interaction` ~39 % (budget 33 %) |

## Log

`/fs/ram3/nbt-aa-native/nbt_decoder-<session>.log` (RAM, the session it was started in). Every 5 s, for that interval:

```
stats 5.0 s: received 150 (30.0/s), decoded 150 (30.0/s), shown 149 (29.8/s) + 0 repeats, 1 replaced, 0 while hidden, 0 decode / 0 show errors; decode 6.8 ms per call (max 14.1), show 12.9 ms (max 21.0)
```

- received: pictures from the phone (access units read from the FIFO)
- decoded: pictures the decoder gave back, counted when the call returned (with `decoder.hw` the car's `VideoDecode`
  included), not when handed in
- shown: new pictures the car took (`VideoFrame` / `VideoRenderFrame` succeeded); repeats: the last one again
- replaced: decoded but never shown (a newer one came first)
- decode: time per decode call; show: per `VideoFrame` (CPU path) or `VideoRenderFrame` (`decoder.hw`)

Shown far below received: the extra pictures only cost. Decoded below received: pictures are lost or held in the
decoder. A decode time that jumps with 60 fps: the decoder is the limit.

```
%CAR% "grep stats /fs/ram3/nbt-aa-native/nbt_decoder-*.log"
```

```
%CAR% "grep -e video: -e window: -e input: -e decoder: /fs/ram3/nbt-aa-native/nbt_decoder-*.log"
```

## Trip computer box

A box at x 875, y 96, 384x167 with a "Trip computer" title line (20 px from the right edge, our own icons before the values) (rounded corners, radius 16, 12 / 8 px inner padding, DejaVu Sans 22 px, 31 px between lines) over the full-width picture, instead of iDrive's split screen:

```
12:04        44 min        30 km      trip start, duration, distance
7.4 L/100km           42.1 km/h      trip averages
833 km        52 L        0.7 L/h       range, tank, instantaneous consumption: L/h stationary, L/100km from 5 km/h (counter unit a guess, `decoder.fuelscale`)
11.5°C    E 80°    O 73°    B 85%   outside, coolant, oil, starter battery charge (CDS sensors.battery)
```

- Data: `nbt_knob` reads iDrive's trip computer from the cluster over MOST (FBlock E0/00 at 0101: 509 averages,
  510 trip start, 511 duration and distance; Get every 30 s, plus the cluster's updates to iDrive) into
  `/fs/ram3/nbt-aa-tripkombi`; the HMI plugin subscribes to CDS (`sensors.fuel`, `sensors.temperatureExterior`,
  `engine.temperature`, `engine.consumption`, averages as fallback) into `/fs/ram3/nbt-aa-trip`. Both RAM only.
- Drawing: libnmsdk's subpicture (since 2026-11-26). Our own stream's video mixer blends it over every picture in
  `VideoRenderFrame`, in our process's GPU channel, with software and hardware decoding alike; the window server only
  gets the finished buffers. Methods 21 `SubPictureConfigure` (an NVVA output surface the size of the stream's
  buffers, 1280x480), 22 `SubPicturePalette` (16 entries Y, Cr, Cb), 23 `SubPictureFrame` (the whole surface, one byte
  per pixel: alpha in the high 4 bits, palette index in the low 4), 24 `SubPictureAbort` (hides it). The box is drawn
  into that bitmap, the rest is transparent; uploaded (600 KB) only when the box's picture changed, at most once a
  second. It shows and hides with Android Auto's window by itself. If the stream's buffers are not the window's size
  (they would be scaled), there is no box.
- The stream's mixer as libnmsdk creates it takes no layer over the video (`NVVAVideoMixerCreate(..., 0)`;
  car 2026-11-26: every picture failed with the subpicture on). Right after `VideoConfigure` the decoder creates the
  same mixer with 1 layer and puts it in the stream's place (`CVideo` + 0x60), the old one destroyed. If a
  `VideoRenderFrame` still fails with the box in the picture, the box is switched off for the rest of the program.
- Before (2026-11-23 to 11-26) the box was a WAL sprite in a process of its own (`nbt_decoder --panel`). It crashed the
  head unit on 2026-11-26: `NVRM: PUSHER RESERVED CMD ERROR`, Fifo Parse Error on WalServer's GPU channel; in its
  command ring (`NVshm_44`) a later command batch had been written into the middle of our sprite's pixel upload.
  A video stream of its own for the box did not work either (car 2026-11-23): in the decoder's process it took over
  Android Auto's window, in a process of its own its window never showed.
- CDS notes (car 2026-11-23): `engine.consumption` is a 16-bit counter (CPxyVehicle InjectionVolume) that wraps at
  65536; the box uses the difference per second, its unit (µl per count) is a guess (`decoder.fuelscale`).
  `sensors.battery` is the IBS state of charge and often reads 255 (shown as `--%`), sometimes a real value.
  The 12 V battery voltage is not available to iDrive: not in CDS, not in the MOST proxies, not in the Jacinto
  system registers (GPIO only).
- In split screen (window 800 wide): no box.
- Short-term average speed: on / off from the cluster's overlay menu (a long roller push, `nbt_knob`, 2026-12-03;
  until then the long push itself). On, it averages the current speed (CDS `driving.speedActual`) from that moment and
  shows it at the end of the title line; `/fs/ram3/nbt-aa-avgspeed-now` holds it for the menu.
- At the start of each session the box is hidden unless "Show info overlay" is ticked in iDrive's Settings
  (flag file `panel-at-start` in the package; default off; ticking or unticking it also shows / hides the box at
  once). There is no other switch: in full width the box's process always runs; while
  the box is hidden it only draws (the short-term average speed keeps counting) and sends nothing to the window
  server.
- `/fs/ram3/nbt-aa-panel-off`: box hidden while it exists ("Show info overlay"; until 2026-11-28 long NAV toggled it).
- Small box ("Widget size" in iDrive's Android Auto page, full width only, `decoder.panelsize`; user 2026-11-23):
  Full width / Small / Trip only / Car only, each press takes the next; Small is the default. The full box is 384 px wide and its lines need it (up to 365 px
  of text at 22 px), which brings it close to Waze's controls in full width. The paged one is 256 px wide with at most
  two values per line: page "Trip" = start and duration, distance, average consumption, average speed; page "Vehicle" ("Car" until 2026-12-03) =
  range and tank, instantaneous consumption, outside temperature and battery, coolant and oil. The short-term average
  speed is at the end of the title on both pages while it runs; otherwise two dots there show the page, as Android
  Auto shows pages (same size, the current one white, the other grey). As tall as the full box. Small: page 2 while
  `/fs/ram3/nbt-aa-panel-page2` exists (the cluster's overlay menu: Trip / Vehicle / Hidden / Large, see
  [CLUSTER-LISTS.md](CLUSTER-LISTS.md); a double push until 2026-12-03, long NAV until 2026-11-28); each session starts
  on page 1, on page 2 while `decoder.panelpage2` exists in the package (the menu's "Vehicle" keeps it); a page change
  is drawn and uploaded at once (not waiting for the once-a-second update).
  Trip only / Car only: one page, no dots.

## Overlay placement

Everything nbt_decoder draws over the picture (the trip computer box, the volume popup, the frame rate box) stays clear
of the phone's navigation bar: CarPlay's dock and Android Auto's rail, which run down the driver's side
(`/fs/ram3/nbt-aa-drive-side`, written by native_service; see [CAR_INPUTS.md](CAR_INPUTS.md#drive-side-source)).
2026-12-03, not car-tested.

| | Default | "Alternative overlay position" (`decoder.altoverlay`, off by default) |
|---|---|---|
| Volume popup | at the top, in the columns beside the bar | as by default |
| Trip computer box | the edge away from the bar (right edge as before; left edge, 21 px in, with the bar on the right) | next to the bar, 33 px into its assumed width (x 107 with CarPlay's 140 and a left bar), at y 224 |
| Frame rate box | the top corner, past the bar's width when the bar is on that side (x 12 + the bar's width with a left bar) | as by default |

"Next to the bar" is the left edge of the usable picture with the bar on the left (left-hand drive) and its right edge
with the bar on the right. The bar's width differs: CarPlay 140 px, Android Auto 110 px, both provisional (a little
wider than they look, so the overlays rather keep away too far; `CAR-INPUT(cp-navbar-width)` /
`CAR-INPUT(aa-navbar-width)`), with `decoder.cpbar` / `decoder.aabar` as overrides while they are measured. The phone
comes from `kind=` in `/fs/ram3/nbt-aa-state` (CarPlay's width until one is known). The trip box's alternative place is
the one the user chose in the car (2026-12-03, final: 128 px below its default height, 33 px into the bar).
All of it is read once a second and applies at once: what is in the picture moves (log line `overlays:`).
`decoder.panelx` / `decoder.panely` still place the box exactly.

## Volume popup

iDrive's own volume popup is behind Android Auto's / CarPlay's picture, so the decoder draws one into the picture, in
the same subpicture as the trip box: a small bar at the top in the phone's own style (`nbt_volume_aa.h`). There is no
setting for it. Until 2026-12-28 there were three (page 64, `decoder.volpill`, `decoder.novolume`): an imitation of BMW's
540x84 popup, a compact pill (PR 148 by RobertStaceyCodes) whose place CarPlay's look has taken, and none.

- Level: `nbt_knob` takes the audio master's volume status from MOST (car trace 2026-11-27: 100F to the HMI, FBlock
  20/00 fkt C08, `01 00 LL KK 64` = level, kind (`00` entertainment, `19` during a call: the telephone volume, car
  2026-12-01), maximum 100, one per step, level 0 on mute) and writes
  `/fs/ram3/nbt-aa-volume`: `<number> <level> <maximum> <muted 0/1> <type>` (the number counts up). Muted = level 0
  within 1 s after the mute key (15/0C C04). The decoder reads the file every 50 ms; the first line it reads is only
  the starting point.
- By hand: `echo "1 12 100 0 1" > /fs/ram3/nbt-aa-volume`, then the same with 2, 3, ...
- It slides down and fades in over 180 ms, holds for 1.8 s after the last change and leaves in 220 ms (a step while it
  leaves brings it back); only while the phone's window is shown (on iDrive's own pages iDrive's popup is visible).
- Both looks: a pill 344x56 with fully rounded ends at y 14, in the columns beside the phone's navigation bar (left /
  right-hand drive aware), narrower down to 300 px where there is less room, nowhere below that. In it the speaker
  (crossed out when muted, a handset during a call) and the level, eased to its new value. Clear of the frame
  rate box at full width; in a split screen it may cover it (the box is whole again when it leaves).
- CarPlay (and while no phone is known yet), after iOS's volume bar: centred, the pill itself is the bar. White up to the
  level, the rest near-black (28,28,30) and a third see-through; the speaker with up to three waves, by the level, on the
  left and the level in percent on the right (none when muted), each dark on the white and white on the dark. The same by
  day and night: one of the two parts shows on any map (mecombat's photos of a light and a dark one, discussion 386).
- Android Auto, after Material 3 Expressive's slider: 11 px (`VAA_SHIFT`) from the centre toward the bar (not past the
  bar), so that it stays clear of the turn banner on the bar's side and the media card on the other side of Android
  Auto's wide layout at the top of the map; a 16 px track with a filled part, a thin handle and an empty part with a stop
  dot at its end. Night: light blue (168,199,250), blue-grey (62,71,89), a white handle and icon on near-black. Day
  (Material's light scheme): blue (11,87,208), pale blue (211,227,253), a near-black icon and handle on white.
- Android Auto's day is what the session tells the phone (`day_night.h`, the same rule as `aa_video_capture.cpp` `car_night`: "Suggested
  Appearance" Always Light / Always Dark, else the headlights in Automatic), read from `color-scheme` and
  `/fs/ram3/nbt-aa-night` each time the popup comes in; night, no answer or no file is the dark look. It follows what the
  car tells the phone, not what the phone shows (its own setting may keep it dark or light).
- Palette (16 entries for all): 0 the stability notice's text colour (transparent pixels are byte 0, alpha 0, so
  their colour does not matter), 1..9 the box (its background to its text colour), 10..15 the notice's and the frame rate
  box's. None is free, so the popup has 10..15 only while it is in the picture (`vol_palette_sync`, once a round before
  the picture's upload) and gives them back as soon as it is gone: during those two seconds a stability notice and the
  frame rate box take its colours too (in the day a white notice with its red or green text, and near-black digits in the
  frame rate box). The unit shows entries 10..15 with red and blue swapped (see `sub_ycrcb`), so the popup's are fed
  B, G, R (`sub_palette_make`), as the notice's text is, and reach the screen as meant.
- The subpicture is taken out of the picture (`SubPictureAbort`) when nothing is shown.

## Stability notice

User 2026-12-11. While a newly installed version proves itself (its first 2 minutes, the slots' `unproven` mark,
docs/FORK-CHANGES.md "Slots and the loader"), the driver is asked not to cut the check short:

```
Checking new version for stability (1:59)...
Please do not turn off or reboot the system, lock the
vehicle, or turn off the engine, if running!
```

in red, counting down; once the check passed, for 10 s in green:

```
Successfully validated. This message will not
display again for this version.
The message will auto dismiss in 0:10.
```

- The plugin writes `/fs/ram3/nbt-aa-notice`: `checking <end>` for its 2 minutes, then `validated <end>`, end in
  `CLOCK_MONOTONIC` seconds; it removes the file when it is done, when `destroy()` comes first, or when an install
  into the running slot keeps the mark. A slot proven before writes nothing. A check 15 s past its end is taken as
  left over and not shown.
- DejaVu Sans Bold 32 px, the lines centred in a box centred 20 px above the bottom edge (about 900x150). Text and
  drawing: `src/android_auto/decoder/nbt_notice.h`. The font is not in the program (user 2026-12-11: the decoder grew
  by about 75 KB with it): `nbt_notice.font` lies next to `nbt_decoder` in the slot (`scripts/gen_notice_font.py`
  makes it) and is read from there (`NbtAndroidAutoRT/$NBT_AA_SLOT/`) only when a check runs; no font, no notice.
- The drawing is quick (car 2026-12-11: CarPlay / Android Auto stuttered while the notice was up: each second the
  rounded panel was sampled 32 times per pixel, about 4 million samples, while the main thread waited on the lock).
  The panel's coverage is worked out once per box width and only near its corners; each second only the text is
  drawn again (the same pixels as before, about 13 times quicker on a PC), and the box is drawn again only when its
  text, colour or look changes or the volume popup comes or goes.
- Over the phone's picture: in the subpicture, translucent with the volume popup's panel and outline (opacity 13 of
  15, the volume popup's 12; rounded corners); the text in palette entry 0, set to red or green with `SubPicturePalette` when it changes.
  `OnSubPicturePalette` writes `[R, G, B, 0xff]` from `(Y, Cr, Cb)` without clamping, while `NVVAOutputSurfacePutBitsIndexed`
  reads little-endian `0xAARRGGBB` (`[B, G, R, A]`), so colours show with red and blue swapped (car 2026-12-11: red came
  out blue; swapping Cr/Cb after `sub_ycrcb` wrapped B past 255 and turned it dark green). The notice's entry swaps R
  and B going into `sub_ycrcb` so all converted channels stay in `0..255`. The other entries are left as they were (the
  near-greys alike; the volume bar's cream fill as a pale blue).
- Alone over iDrive (every screen, ours included, while the phone's picture is not shown): as the NBT project's
  main-menu badge (2026-12-07, car-tested after a phone connection), our window is placed at the box and its viewport
  set to the same rectangle of the stream's picture (`WalHmiInterface::setViewport`), so it shows just the box, 1:1.
  Our window covers iDrive, so this look is opaque and square. The last picture is presented again 30 times a second
  (user 2026-12-11: at 4 a second iDrive drew over the box), and at once when the box changes.
- That needs the car stream, which otherwise comes with the first phone picture: during a check native_service
  starts `nbt_decoder` right after its "MARKER HMIReady" wait (it writes `hmi.ready` into its RAM folder), and
  `nbt_decoder` decodes one black 1280x480 H.264 picture (`nbt_boot_picture.h`, from the badge) the way the phones'
  are: the stream is set up as CarPlay's 1280x480 pictures set it up, and Android Auto's 1280x720 ones reconfigure it
  in place, as when the phone changes. Only for the full 1280x480 window and when no stream existed in this boot
  (`decoder.streamed`). Without a check nothing of this runs: the decoder starts with the first session as before.
- Reverse and the parking assistant (`camera_coming`): the box goes at once and nothing more is presented for it, so
  the camera's stream finds ours silent (see "Reverse and the head unit reset").
- Its own thread (every 20 ms while there is a notice); the window and the subpicture are changed by it and by the
  main thread under one lock.
- Only when a check is running as `nbt_decoder` starts (`/fs/ram3/nbt-aa-notice` exists): then the thread, the lock
  and the boot picture; the thread ends with the check. A proven version starts none of them (the lock calls do
  nothing), native_service writes no `hmi.ready`, and the decoder runs as it did before the notice.
- Emulator: `scripts/emulator/notice_emu.c` draws the same picture with the same code into the GL bridge's overlay
  (`scripts/emulator.py`).
- Car 2026-12-11 (the first version of it): shown over CarPlay / Android Auto, but in blue and with the phone's picture
  stuttering (both fixed above); not seen over iDrive, why is not known yet (its `notice:` and `boot picture:` log
  lines tell: docs/CAR_INPUTS.md `stability-notice`). Not car-tested: the box over iDrive, the 30 presents a second
  there (the badge made iDrive lag at 20).

## Graphics driver crash (2026-12-07)

Car 2026-12-07 09:35 (version of 2026-12-04, wireless CarPlay, our page on screen, hardware decoding): the head unit
restarted. From the head unit's own crash files in `/var/dump` (`sloginfo_devg-NVRmlite.txt`, `devg-NVRmlite.core`,
`ch_dump-<HmiMain3D's pid>-0`, `wd_err_x86_<pid>.log`):
- 09:34:07 CarPlay's first session ended (its audio stream closed; why is not known: its log was in RAM), 09:34:11 a
  second one started, its picture back at 09:34:17. nbt_decoder ran on (it stays across sessions): its window was
  hidden while no picture came and shown again with the first new one; nothing goes to the car's stream while the window
  is hidden (no repeats), so the stream sat idle for about 22 s.
- Until the crash the window manager counted 41-72 frames a second; nothing unusual in the log.
- 09:35:06 `NVRM: FBIRD_TIMEOUT pending!` and `NVRM: bp @ ../kernel/fifo/nv50/fifonv50.c:3531`, then
  `devg-NVRmlite` (the NVIDIA resource manager) ended with SIGSEGV at address 0; every graphics call failed after it
  (`NVRMAPI: QNX devctl() failed: 6`) and the watchdog restarted the unit (its report names Connectivity, which only
  stalled with the rest).
- The core (QNX `ntox86-gdb` / `objdump`, the car's `/opt/sys/bin/zipped/devg-NVRmlite`): the PFIFO interrupt handler
  (`fifoServiceHal_NV50`) found bit `0x200000` in the interrupt status (`0x2100`), logged it as FBIRD_TIMEOUT (the
  command reader's read from memory timed out) and called the driver's breakpoint (`nvDbgBreakPoint`, `nvapi.c`).
  Without the driver setting `RMContinueOnBreakpoints` that calls a "break into the debugger" method whose pointer is
  empty in this build: the jump to 0. So the crash is the driver stopping on purpose; the event is the timeout.
- Not shown by anything kept: which client's work timed out. The core holds only a few pages (`dumper -m`); the channel
  dump was taken after the driver had gone (all zero).
- The head unit's file archive (`/var/dump/fileArchive.log`) dates its first `devg-NVRmlite.core` to 2023-11-27, before
  this project.
- Persistent logging (System > Developer Options > Logging, docs/FORK-CHANGES.md "Logs") keeps nbt_carplay's and nbt_decoder's logs next
  time.
