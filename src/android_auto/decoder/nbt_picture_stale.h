/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu. GNU GPL version 3 with the additional permission in NOTICE.md (GPLv3 parts). */
/* nbt_picture_stale.h: when nbt_decoder takes the phone's picture off the screen because none has come for a while.
 *
 * No picture for stale_ms, counted from the later of the last picture and the last moment our page was away. While the
 * page is away the phone's pictures are not passed on at all (NBT_AA_BG_FOCUS: CarPlay drops them and asks for a key
 * frame after the return, Android Auto pauses its video), so that time says nothing about the phone. Counted from the
 * last picture alone (until 2026-12-14), every return after more than 5 s showed the page underneath until the key
 * frame came (0.07 to 1 s in the logs of 11 cars), and a return after a little less showed the picture, took it away
 * and showed it again.
 * stale_ms 0 = never. All times in ms on one clock; away_at 0 = the page has not been away.
 */
#pragma once

/* cp_screen -> nbt_decoder's FIFO, at each of the iPhone's empty screen messages (one a second; a still screen sends no
 * frames, car 2026-11-23): the phone is there, its last picture stands (nbt_decoder keeps its window for it, the stale
 * rule counts from it as from a picture). A filler NAL unit (type 12) with nothing after its header: an encoder's fillers
 * carry their 0xff bytes, and FFmpeg skips fillers in any case (owner 2026-12-19: on a still screen the picture blinked
 * off whenever the key frame asked for to keep it took over 5 s, 6 times in 7 minutes) */
#define CP_ALIVE "\0\0\0\1\x0c"

/* Android Auto has no such message: on a still screen (its phone list, car 2026-12-26) the window went by the 5 s rule
 * below, as no frames come (car log: "no picture for 5000 ms, hidden"). The phone pings once a second
 * though, so aa_video_capture writes the keep-alive itself: every ALIVE_EVERY_MS while something came from the phone
 * within ALIVE_PHONE_MS. ms counters that may wrap. A phone that is gone still loses its window, ALIVE_PHONE_MS later. */
#define ALIVE_EVERY_MS 1000u
#define ALIVE_PHONE_MS 3000u
static inline int alive_due(unsigned now, unsigned last_written, unsigned last_from_phone)
{
    return now - last_written >= ALIVE_EVERY_MS && now - last_from_phone < ALIVE_PHONE_MS;
}

/* nbt_decoder -> the phone's side (cp_screen, aa_video_capture), a file: its decoder is gone with the stream it gave back
 * for the side cameras, so it needs a key frame. Closed again at once, the page was away too short for them to see it: no
 * picture for 18 s (owner's F10, 2026-12-26: 0.14 s) */
#define DECODER_KEY "/fs/ram3/nbt-aa-native/decoder.key"

/* What aa_video_capture tells Android Auto next: 1 on screen, 0 away, -1 nothing. visible: our page is on screen, shown:
 * told so last, phone_on: the phone takes itself to be on screen (it may ask for that on its own), key: DECODER_KEY was
 * there. "Away and back" is what brings a key frame. The phone can be on while our page is not: NAV with the side cameras
 * open, its key frame was dropped and none came with the page (harryberlin, discussion 230: 100 s without a picture) */
static inline int focus_next(int visible, int shown, int phone_on, int key)
{
    if (key && (shown || phone_on))
        return 0;
    return visible != shown ? visible : -1;
}

static inline int picture_stale(long long now, long long last_picture, long long away_at, long stale_ms)
{
    return stale_ms && now - (last_picture > away_at ? last_picture : away_at) >= stale_ms;
}
