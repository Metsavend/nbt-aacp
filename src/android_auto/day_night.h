/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu. GNU GPL version 3 with the additional permission in NOTICE.md (GPLv3 parts). */
/* day_night.h - the car's day or night as the Android Auto session tells the phone (aa_video_capture.cpp car_night,
 * Android Auto's night mode), as one rule for every reader of the two files: nbt_decoder.c takes it for the colours of
 * Android Auto's volume look. Pure: the readers read the files themselves, NBT_DAY_NIGHT_TEXT bytes at most (the
 * text a NUL-terminated string of the first NBT_DAY_NIGHT_TEXT - 1 bytes), and pass the text, or 0 for no file, an
 * unreadable or an empty one. C and C++03.
 *
 *   NBT_DAY_NIGHT_SCHEME (Display > "Suggested Appearance"): "night..." night, "day..." day, anything else or none: Automatic
 *   NBT_DAY_NIGHT_HEADLIGHTS (the HMI plugin's nightPoll, from CDS controls.headlights; it stays at night when the
 *   ignition takes the lights with it): '{"headlights":N}', 0 day, any other N night
 */
#ifndef NBT_DAY_NIGHT_H
#define NBT_DAY_NIGHT_H

#include <stdlib.h>
#include <string.h>

#define NBT_DAY_NIGHT_SCHEME "/var/opt/hmi/data/rw/NbtAndroidAutoRT/color-scheme"
#define NBT_DAY_NIGHT_HEADLIGHTS "/fs/ram3/nbt-aa-night"
enum { NBT_DAY_NIGHT_TEXT = 96 };

/* 1 night, 0 day, -1 unknown (Automatic without the headlights' value, or a value that is no number). The scheme
 * decides when it says one of the two, so with headlights 0 the answer is the scheme's alone (-1: the headlights
 * decide, a reader need not open their file before) */
static inline int nbt_day_night(const char* scheme, const char* headlights)
{
    const char* p;
    if (scheme && !strncmp(scheme, "night", 5))
        return 1;
    if (scheme && !strncmp(scheme, "day", 3))
        return 0;
    if (!headlights)
        return -1;
    p = strstr(headlights, "\"headlights\":");
    if (!p)
        return -1;
    p += 13;
    if (*p < '0' || *p > '9')
        return -1;
    return atoi(p) != 0 ? 1 : 0;
}

#endif
